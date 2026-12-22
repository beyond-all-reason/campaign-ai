/*
 * PatrolTask.cpp
 *
 *  Created on: Dec 18, 2026
 *      Author: rlcevg
 */

#include "task/fighter/PatrolTask.h"
#include "map/InfluenceMap.h"
#include "map/ThreatMap.h"
#include "module/MilitaryManager.h"
#include "terrain/TerrainManager.h"
#include "terrain/path/PathFinder.h"
#include "terrain/path/QueryPathSingle.h"
#include "terrain/path/QueryPathMulti.h"
#include "unit/action/FightAction.h"
#include "unit/action/MoveAction.h"
#include "unit/action/SupportAction.h"
#include "unit/enemy/EnemyUnit.h"
#include "unit/CircuitUnit.h"
#include "CircuitAI.h"
#include "util/Utils.h"

#include "spring/SpringMap.h"

#include "OOAICallback.h"
#include "AISCommands.h"

#include <limits>

namespace circuit {

using namespace springai;
using namespace terrain;

constexpr int IMPATIENCE_TIME = 60 * FRAMES_PER_SEC;

CPatrolTask::CPatrolTask(ITaskModule* mgr, const AIFloat3& position)
		: ISquadTask(mgr, FightType::PATROL, 1.f)
		, foundPos(position)
		, routeImpatienceFrame(std::numeric_limits<int>::max())
{
	SetTargetPos(position);
	isRegroupAllowed = false;
	isScripted = true;
}

CPatrolTask::~CPatrolTask()
{
}

void CPatrolTask::AssignTo(CCircuitUnit* unit)
{
	ISquadTask::AssignTo(unit);

	CCircuitDef* cdef = unit->GetCircuitDef();
	highestRange = std::max(highestRange, cdef->GetLosRadius());

	if (cdef->IsRoleSupport() && (leader != unit)) {
		unit->PushBack(new CSupportAction(unit));
	}

	int squareSize = manager->GetCircuit()->GetPathfinder()->GetSquareSize();
	ITravelAction* travelAction;
	if (cdef->IsAttrSiege()) {
		travelAction = new CFightAction(unit, squareSize);
	} else {
		travelAction = new CMoveAction(unit, squareSize);
	}
	unit->PushTravelAct(travelAction);
	travelAction->StateWait();
	unit->SetAllowedToJump(cdef->IsAbleToJump() && cdef->IsAttrJump());
}

void CPatrolTask::RemoveAssignee(CCircuitUnit* unit)
{
	ISquadTask::RemoveAssignee(unit);
	if (leader == nullptr) {
		manager->AbortTask(this);
		return;
	}
	if (routeSignaled.erase(unit) > 0) {
		CheckRouteSignaled();
	}
}

void CPatrolTask::Update()
{
	if (leader == nullptr) {  // possible due to AS creation
		return;
	}

	++updCount;

	/*
	 * Regroup if required
	 */
	bool wasRegroup = IsInterruptedBy(ISquadInterruption::Kind::REGROUP);
	bool mustRegroup = IsMustRegroup();
	if (IsInterruptedBy(ISquadInterruption::Kind::REGROUP)) {
		if (mustRegroup) {
			CCircuitAI* circuit = manager->GetCircuit();
			int frame = circuit->GetLastFrame() + FRAMES_PER_SEC * 60;
			for (CCircuitUnit* unit : units) {
				unit->GetTravelAct()->StateWait();
				unit->Gather(GetInterruption()->GetGoalPos(), frame);
			}
		}
		return;
	}

	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();
	bool isExecute = (updCount % 16 == 2);
	if (!isExecute) {
		for (CCircuitUnit* unit : units) {
			isExecute |= unit->IsForceUpdate(frame);
		}
		if (!isExecute) {
			// NOTE: after REGROUP resume patrolling the active waypoint;
			// route travel actions are plain CMoveAction per waypoint
			if (wasRegroup && hasRoute) {
				IssueMove();
			}
			return;
		}
	} else {
		ISquadTask::Update();
		if (leader == nullptr) {  // task aborted
			return;
		}
	}

	/*
	 * Update target
	 */
	const bool isTargetsFound = FindTargetVIP();

	const AIFloat3& startPos = leader->GetPos(frame);
	state = State::ROAM;
	if ((GetTarget() != nullptr) || isTargetsFound) {
		const float slack = (circuit->GetInflMap()->GetAllyDefendInflAt(foundPos) > INFL_EPS) ? 500.f : 300.f;
		if (geom::is_in_range(foundPos, startPos, highestRange + slack)) {
			state = State::ENGAGE;
			Attack(frame);
			return;
		}
	}

	// route is the main default behaviour: keep patrolling it.
	// Re-issue move commands if the travel action was interrupted by combat
	// (or otherwise idled out) so the squad gets back on the route.
	if (hasRoute) {
		bool isWaited = false;
		for (CCircuitUnit* unit : units) {
			if (unit->GetTravelAct()->GetState() == IAction::State::WAIT) {
				isWaited = true;
				break;
			}
		}
		if (isWaited) {
			IssueMove();
		}
		return;
	}

	if (CheckRouteSignaled()) {  // impatience check
		return;
	}

	if (!IsQueryReady(leader)) {
		return;
	}

	if (!isTargetsFound) {  // enemyPositions.empty()
		FallbackBasePos();
		return;
	}

	CThreatMap* threatMap = circuit->GetThreatMap();
	const float eps = threatMap->GetSquareSize() * 2.f;
	const float pathRange = (goalRange < 0.f)
			? std::max(highestRange - eps, eps)
			: std::max<float>(goalRange, threatMap->GetSquareSize());

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathMultiQuery(
			leader, threatMap,
			startPos, pathRange, enemyPositions,
			nullptr, false, ignoreThreat, avoidThreat, isEndPosOnly);
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyTargetPath(static_cast<const CQueryPathMulti*>(query));
	});
}

void CPatrolTask::OnTravelEnd(CCircuitUnit* unit)
{
	if (!hasRoute || (leader == nullptr)) {
		return;
	}

	// NOTE: this unit reached the active waypoint; signal arrival for the
	// current route point. Signals are counted here; once the whole living
	// group has signalled, advance to the next point for everyone.
	if (routeSignaled.empty()) {
		routeImpatienceFrame = manager->GetCircuit()->GetLastFrame() + IMPATIENCE_TIME;
	}
	routeSignaled[unit] = routePoint;
	CheckRouteSignaled();
}

void CPatrolTask::SetTargetPos(const AIFloat3& pos)
{
	ISquadTask::SetTargetPos(pos);
	position = pos;
}

void CPatrolTask::SetRoute(const std::vector<AIFloat3>&& waypoints, bool isLoop)
{
	this->waypoints = waypoints;
	this->isLoop = isLoop;
	hasRoute = !waypoints.empty();
	if (!hasRoute) {
		return;
	}

	// (re)start the route from the first waypoint; moves are issued per-unit.
	routePoint = 0;
	routeSignaled.clear();
	SetTargetPos(waypoints.front());

	if (!units.empty()) {
		IssueMove();
	}
}

bool CPatrolTask::CheckRouteSignaled()
{
	if ((manager->GetCircuit()->GetLastFrame() < routeImpatienceFrame)
		&& (routeSignaled.size() < units.size()))
	{
		return false;  // wait for the rest of the group
	}
	routeImpatienceFrame = std::numeric_limits<int>::max();
	static_cast<CMilitaryManager*>(manager)->PointReached(this);

	routeSignaled.clear();
	GotoNextPoint();
	return true;
}

void CPatrolTask::GotoNextPoint()
{
	if (!hasRoute || isDead || (leader == nullptr) || units.empty()) {
		return;
	}
	if (isLoop || (routePoint + 1 < static_cast<int>(waypoints.size()))) {
		++routePoint;
		if (routePoint >= static_cast<int>(waypoints.size())) {
			routePoint = 0;  // loop back to the first waypoint
		}
		SetTargetPos(waypoints[routePoint]);
		IssueMove();
	} else {
		hasRoute = false;
	}
}

void CPatrolTask::IssueMove()
{
	if (leader == nullptr || units.empty()) {
		return;
	}
	CPathFinder* pathfinder = manager->GetCircuit()->GetPathfinder();
	const float speed = isSameSpeed ? lowestSpeed : NO_SPEED_LIMIT;

	// NOTE: one common path with the single active waypoint; the travel
	// actions issue the move commands themselves (as ActivePath does).
	// The group is synchronized via routeSignaled, not by a shared route action.
	pPath = std::make_shared<CPathInfo>();
	pPath->PushPos(position, pathfinder);

	for (CCircuitUnit* unit : units) {
		ITravelAction* travelAct = unit->GetTravelAct();
		travelAct->SetPath(pPath, speed);
		travelAct->InvalidateLastSector();  // force re-issue for the new leg
	}
}

void CPatrolTask::Start(CCircuitUnit* unit)
{
	// SetRoute is the main default behaviour: start patrolling immediately
	if (hasRoute) {
		IssueMove();
		return;
	}

	// fallback: move to the task position
	CCircuitAI* circuit = manager->GetCircuit();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	AIFloat3 pos = geom::get_radial_pos(position, SQUARE_SIZE * 32);
	CTerrainManager::CorrectPosition(pos);
	AIFloat3 freePos = terrainMgr->FindBuildSite(unit->GetCircuitDef(), pos, 300.0f, UNIT_NO_FACING, true);
	pos = geom::is_valid(freePos) ? freePos : pos;

	TRY_UNIT(circuit, unit,
		unit->CmdFightTo(pos, UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, circuit->GetLastFrame() + FRAMES_PER_SEC * 60);
		unit->CmdWantedSpeed(NO_SPEED_LIMIT);
	)
}

bool CPatrolTask::FindTargetScripted()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CMap* map = circuit->GetMap();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	SArea* area = leader->GetArea();
	CCircuitDef* cdef = leader->GetCircuitDef();

	const AIFloat3& pos = (targetAnchorRange < 0.f)
			? leader->GetPos(circuit->GetLastFrame())
			: targetAnchor;
	const float weaponRange = cdef->GetMaxRange() * 0.9f;
	const float range = (targetAnchorRange < 0.f)
			? ((attackRange < 0.f) ? weaponRange : attackRange)
			: targetAnchorRange;
	const float sqRange = SQUARE(range);
	const int canTargetCat = cdef->GetTargetCategory();
	const int noChaseCat = cdef->GetNoChaseCategory();

	CEnemyInfo* bestTarget = nullptr;
	float minSqDist = std::numeric_limits<float>::max();

	SetTarget(nullptr);  // make adequate enemy->GetTasks().size()
	enemyPositions.clear();
	circuit->GetThreatMap()->SetThreatType(leader);

	for (const auto& [id, enemy] : circuit->GetEnemyInfos()) {
		if (enemy->IsHidden() || enemy->GetTasks().size() > 2) {
			continue;
		}

		const AIFloat3& ePos = enemy->GetPos();
		if (!geom::is_in_sqrange(ePos, pos, sqRange)
			|| !terrainMgr->CanMoveToPos(area, ePos))
		{
			continue;
		}

		CCircuitDef* edef = enemy->GetCircuitDef();
		if (edef != nullptr) {
			if (((edef->GetCategory() & noChaseCat) != 0)
				|| circuit->GetCircuitDef(edef->GetId())->IsIgnore())
			{
				continue;
			}
		}

		if (!CanAttackTarget(cdef, enemy, map, weaponRange, canTargetCat)) {
			continue;
		}

		enemyPositions.push_back(ePos);

		const float sqDist = pos.SqDistance2D(ePos);
		if (sqDist < minSqDist) {
			minSqDist = sqDist;
			bestTarget = enemy;
		}
	}

	if (bestTarget != nullptr) {
		SetTarget(bestTarget);
		foundPos = bestTarget->GetPos();
		if (targetAnchorRange < 0.f) {
			targetAnchorRange = range * 1.1;  // +10% hysteresis
			targetAnchor = pos;
		}
	} else {
		targetAnchorRange = -1.f;
	}

	return !enemyPositions.empty();
	// Return: target, startPos=leader->pos, enemyPositions
}

bool CPatrolTask::FindTargetVIP()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CEnemyInfo* enemy = (vipTargetId >= 0) ? circuit->GetEnemyInfo(vipTargetId) : nullptr;

	if ((enemy == nullptr) || enemy->IsHidden()) {
		return FindTargetScripted();
	}

	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	SArea* area = leader->GetArea();
	const AIFloat3& ePos = enemy->GetPos();

	if (!terrainMgr->CanMoveToPos(area, ePos)) {
		return FindTargetScripted();
	}

	CMap* map = circuit->GetMap();
	CCircuitDef* cdef = leader->GetCircuitDef();
	const float weaponRange = cdef->GetMaxRange() * 0.9f;
	const int canTargetCat = cdef->GetTargetCategory();

	if (!CanAttackTarget(cdef, enemy, map, weaponRange, canTargetCat)) {
		return FindTargetScripted();
	}

	enemyPositions.clear();
	enemyPositions.push_back(ePos);

	SetTarget(enemy);
	foundPos = ePos;

	circuit->GetThreatMap()->SetThreatType(leader);
	return true;
	// Return: target, startPos=leader->pos, enemyPositions
}

void CPatrolTask::ApplyTargetPath(const CQueryPathMulti* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->posPath.empty()) {
		ActivePath(lowestSpeed);
	} else {
		Fallback();
	}
}

void CPatrolTask::FallbackBasePos()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CThreatMap* threatMap = circuit->GetThreatMap();

	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());
	const AIFloat3& endPos = position;
	const float pathRange = (goalRange < 0.f)
			? DEFAULT_SLACK * 4
			: std::max<float>(goalRange, threatMap->GetSquareSize());

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathSingleQuery(
			leader, threatMap,
			startPos, endPos, pathRange,
			nullptr, ignoreThreat, avoidThreat, isEndPosOnly);
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyBasePos(static_cast<const CQueryPathSingle*>(query));
	});
}

void CPatrolTask::ApplyBasePos(const CQueryPathSingle* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->path.empty()) {
		if (pPath->path.size() > 2) {
			ActivePath(lowestSpeed);
		}
	} else {
		Fallback();
	}
}

void CPatrolTask::Fallback()
{
	// should never happen
	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();
	for (CCircuitUnit* unit : units) {
		unit->GetTravelAct()->StateWait();
		TRY_UNIT(circuit, unit,
			unit->CmdFightTo(position, UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, frame + FRAMES_PER_SEC * 60);
			unit->CmdWantedSpeed(isSameSpeed ? lowestSpeed : NO_SPEED_LIMIT);
		)
	}
}

} // namespace circuit

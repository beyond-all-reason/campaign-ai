/*
 * DefendTask.cpp
 *
 *  Created on: Feb 12, 2016
 *      Author: rlcevg
 */

#include "task/fighter/DefendTask.h"
#include "map/InfluenceMap.h"
#include "map/ThreatMap.h"
#include "module/MilitaryManager.h"
#include "setup/SetupManager.h"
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

#include "OOAICallback.h"
#include "AISCommands.h"

namespace circuit {

using namespace springai;
using namespace terrain;

CDefendTask::CDefendTask(ITaskModule* mgr, const AIFloat3& position,
						 FightType check, FightType promote, float maxPower, float powerMod)
		: ISquadTask(mgr, FightType::DEFEND, powerMod)
		, check(check)
		, promote(promote)
		, maxPower(maxPower * powerMod)
		, foundPos(position)
{
	this->position = position;
	isRegroupAllowed = false;
}

CDefendTask::~CDefendTask()
{
}

bool CDefendTask::CanAssignTo(CCircuitUnit* unit) const
{
	return (attackPower < maxPower) && (static_cast<CDefendTask*>(unit->GetTask())->GetPromote() == promote);
}

void CDefendTask::AssignTo(CCircuitUnit* unit)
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

void CDefendTask::RemoveAssignee(CCircuitUnit* unit)
{
	ISquadTask::RemoveAssignee(unit);
	if (leader == nullptr) {
		manager->AbortTask(this);
	}
}

void CDefendTask::Start(CCircuitUnit* unit)
{
	CCircuitAI* circuit = manager->GetCircuit();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	AIFloat3 pos = geom::get_radial_pos(position, SQUARE_SIZE * 32);
	CTerrainManager::CorrectPosition(pos);
	AIFloat3 freePos = terrainMgr->FindBuildSite(unit->GetCircuitDef(), pos, 300.0f, UNIT_NO_FACING, true);
//	AIFloat3 freePos = terrainMgr->FindSpringBuildSite(unit->GetCircuitDef(), pos, 300.0f, UNIT_NO_FACING);
	pos = geom::is_valid(freePos) ? freePos : pos;

	TRY_UNIT(circuit, unit,
		unit->CmdFightTo(pos, UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, circuit->GetLastFrame() + FRAMES_PER_SEC * 60);
		unit->CmdWantedSpeed(NO_SPEED_LIMIT);
	)
}

void CDefendTask::Update()
{
	if (leader == nullptr) {  // possible due to AS creation
		return;
	}

	++updCount;

	/*
	 * Promote task if possible
	 */
	if (!isScripted && (updCount % 32 == 1)) {
		CMilitaryManager* militaryMgr = static_cast<CMilitaryManager*>(manager);
		if ((attackPower >= maxPower) || !militaryMgr->GetTasks(check).empty())
		{
			IFighterTask* task = militaryMgr->Enqueue(TaskF::Common(promote));
			manager->ReplaceTask(this, task);
//			manager->DoneTask(this);  // NOTE: CDefendTask::RemoveAssignee() will abort task
			return;
		}
	}

	/*
	 * Merge tasks if possible
	 */
	ISquadTask* task = GetMergeTask();
	if (task != nullptr) {
		task->Merge(this);
		units.clear();
		manager->AbortTask(this);
		return;
	}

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
			if (wasRegroup && !pPath->posPath.empty()) {
				ActivePath(lowestSpeed);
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
	CEnemyInfo* vipTarget = GetVipTarget();
	if ((vipTarget != nullptr) && IsInEngageRange(vipTarget->GetPos())) {
		EndInterruption();
	}
	const bool isTargetsFound = AcceptTarget(UpdateInterruption(frame))
		|| AcceptTarget(vipTarget)
		|| (isScripted ? FindTargetScripted() : FindTarget());

	const AIFloat3& startPos = leader->GetPos(frame);
	state = State::ROAM;
	if (((GetTarget() != nullptr) || isTargetsFound) && IsInEngageRange(foundPos)) {
		state = State::ENGAGE;
		Attack(frame);
		return;
	}

	if (!IsQueryReady(leader)) {
		return;
	}

	if (!isTargetsFound) {  // enemyPositions.empty()
		isScripted ? FallbackBasePos() : FallbackFrontPos();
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

void CDefendTask::OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker)
{
	CEnemyInfo* vipTarget = GetVipTarget();
	if (vipTarget == nullptr) {
		TriggerRetaliation(attacker, position, false);
	} else if (!IsInEngageRange(vipTarget->GetPos())) {
		TriggerRetaliation(attacker, GetLeaderPos(manager->GetCircuit()->GetLastFrame()), false);
	}
	ISquadTask::OnUnitDamaged(unit, attacker);
}

void CDefendTask::OnTravelEnd(CCircuitUnit* unit)
{
	if (unit == leader) {
		static_cast<CMilitaryManager*>(manager)->PointReached(this);
	}
}

void CDefendTask::SetTargetPos(const AIFloat3& pos)
{
	ISquadTask::SetTargetPos(pos);
	position = pos;
}

void CDefendTask::Merge(ISquadTask* task)
{
	CCircuitAI* circuit = manager->GetCircuit();
	int frame = circuit->GetLastFrame();
	const AIFloat3& leadPos = leader->GetPos(frame);
	frame += FRAMES_PER_SEC * 60;

	const std::set<CCircuitUnit*>& rookies = task->GetAssignees();
	for (CCircuitUnit* unit : rookies) {
		unit->SetTask(this);

		TRY_UNIT(circuit, unit,
			unit->CmdFightTo(leadPos, UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, frame);
		)
	}
	units.insert(rookies.begin(), rookies.end());
	maxPower = std::max(maxPower, static_cast<CDefendTask*>(task)->GetMaxPower());
	attackPower += task->GetAttackPower();
	const std::set<CCircuitUnit*>& sh = task->GetShields();
	shields.insert(sh.begin(), sh.end());

	const std::map<float, std::set<CCircuitUnit*>>& rangers = task->GetRangeUnits();
	for (const auto& kv : rangers) {
		rangeUnits[kv.first].insert(kv.second.begin(), kv.second.end());
	}
}

bool CDefendTask::FindTarget()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CMap* map = circuit->GetMap();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	CThreatMap* threatMap = circuit->GetThreatMap();
	CInfluenceMap* inflMap = circuit->GetInflMap();
	const AIFloat3& pos = leader->GetPos(circuit->GetLastFrame());
	SArea* area = leader->GetArea();
	CCircuitDef* cdef = leader->GetCircuitDef();
	const float maxPower = attackPower * powerMod;
	const float weaponRange = cdef->GetMaxRange() * 0.9f;
	const int canTargetCat = cdef->GetTargetCategory();
	const int noChaseCat = cdef->GetNoChaseCategory();

	const AIFloat3& basePos = circuit->GetSetupManager()->GetBasePos();
	const float baseRange = circuit->GetMilitaryManager()->GetBaseDefRange();
	const float sqBaseRange = SQUARE(baseRange);
	const float invSqBaseRange = 1.0f / sqBaseRange;

	CEnemyInfo* bestTarget = nullptr;
	float minSqDist = std::numeric_limits<float>::max();

	SetTarget(nullptr);  // make adequate enemy->GetTasks().size()
	enemyPositions.clear();
	threatMap->SetThreatType(leader);
	const CCircuitAI::EnemyInfos& enemies = circuit->GetEnemyInfos();
	for (const auto& kv : enemies) {
		CEnemyInfo* enemy = kv.second;
		if (enemy->IsHidden() || (enemy->GetTasks().size() > 2)) {
			continue;
		}

		const AIFloat3& ePos = enemy->GetPos();
		if ((inflMap->GetAllyDefendInflAt(ePos) < INFL_EPS)
			|| !terrainMgr->CanMoveToPos(area, ePos))
		{
			continue;
		}

		const float sqEBDist = basePos.SqDistance2D(ePos);
		float checkPower = maxPower;
		if (sqEBDist < sqBaseRange) {
			// Approximates the curve using sqEBDist/sqBaseRange. Non-linear.
			// At center (0): 4.0 - 0.0 = 4.0 (400%)
			// At edge (sqBaseRange): 4.0 - 3.0 = 1.0 (100%)
			checkPower *= 4.0f - 3.0f * (sqEBDist * invSqBaseRange);
		}
		if (checkPower <= threatMap->GetThreatAt(ePos)) {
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

		float sqDist = pos.SqDistance2D(ePos);
		if (minSqDist > sqDist) {
			minSqDist = sqDist;
			bestTarget = enemy;
		}
	}

	if (bestTarget != nullptr) {
		SetTarget(bestTarget);
		foundPos = GetTarget()->GetPos();
	}

	return !enemyPositions.empty();
	// Return: target, startPos=leader->pos, enemyPositions
}

bool CDefendTask::FindTargetScripted()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CMap* map = circuit->GetMap();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	SArea* area = leader->GetArea();
	CCircuitDef* cdef = leader->GetCircuitDef();

	const AIFloat3& pos = leader->GetPos(circuit->GetLastFrame());
	const float weaponRange = cdef->GetMaxRange() * 0.9f;
	const float range = (attackRange < 0.f) ? weaponRange : attackRange;
	const float sqRange = SQUARE(range);
	const int canTargetCat = cdef->GetTargetCategory();
	const int noChaseCat = cdef->GetNoChaseCategory();

	const AIFloat3& basePos = circuit->GetSetupManager()->GetBasePos();
	const float baseRange = (baseDefRange < 0.f)
			? circuit->GetMilitaryManager()->GetBaseDefRange()
			: baseDefRange;
	const float sqBaseRange = SQUARE(baseRange);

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
		if ((!geom::is_in_sqrange(ePos, basePos, sqBaseRange) && !geom::is_in_sqrange(ePos, pos, sqRange))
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
	}

	return !enemyPositions.empty();
	// Return: target, startPos=leader->pos, enemyPositions
}

CEnemyInfo* CDefendTask::GetVipTarget() const
{
	if (!isScripted || (vipTargetId < 0) || (leader == nullptr)) {
		return nullptr;
	}
	CEnemyInfo* enemy = manager->GetCircuit()->GetEnemyInfo(vipTargetId);
	return CanAcceptTarget(enemy) ? enemy : nullptr;
}

bool CDefendTask::CanAcceptTarget(CEnemyInfo* enemy) const
{
	if ((enemy == nullptr) || enemy->IsHidden()) {
		return false;
	}

	CCircuitAI* circuit = manager->GetCircuit();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	SArea* area = leader->GetArea();

	if (!terrainMgr->CanMoveToPos(area, enemy->GetPos())) {
		return false;
	}

	CMap* map = circuit->GetMap();
	CCircuitDef* cdef = leader->GetCircuitDef();
	const float weaponRange = cdef->GetMaxRange() * 0.9f;
	const int canTargetCat = cdef->GetTargetCategory();

	return CanAttackTarget(cdef, enemy, map, weaponRange, canTargetCat);
}

bool CDefendTask::IsInEngageRange(const AIFloat3& pos) const
{
	CCircuitAI* circuit = manager->GetCircuit();
	const float slack = (circuit->GetInflMap()->GetAllyDefendInflAt(pos) > INFL_EPS) ? 500.f : 300.f;
	return geom::is_in_range(pos, leader->GetPos(circuit->GetLastFrame()), highestRange + slack);
}

bool CDefendTask::AcceptTarget(CEnemyInfo* enemy)
{
	if (!CanAcceptTarget(enemy)) {
		return false;
	}

	const AIFloat3& ePos = enemy->GetPos();
	enemyPositions.clear();
	enemyPositions.push_back(ePos);

	SetTarget(enemy);
	foundPos = ePos;

	manager->GetCircuit()->GetThreatMap()->SetThreatType(leader);
	return true;
	// Return: target, startPos=leader->pos, enemyPositions
}

void CDefendTask::ApplyTargetPath(const CQueryPathMulti* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->posPath.empty()) {
		ActivePath(lowestSpeed);
	} else {
		Fallback();
	}
}

void CDefendTask::FallbackFrontPos()
{
	CCircuitAI* circuit = manager->GetCircuit();
	circuit->GetMilitaryManager()->FillFrontPos(leader, urgentPositions);
	if (urgentPositions.empty()) {
		FallbackBasePos();
		return;
	}

	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());
	const float pathRange = DEFAULT_SLACK * 4;

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathMultiQuery(
			leader, circuit->GetThreatMap(),
			startPos, pathRange, urgentPositions);
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyFrontPos(static_cast<const CQueryPathMulti*>(query));
	});
}

void CDefendTask::ApplyFrontPos(const CQueryPathMulti* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->path.empty()) {
		if (pPath->path.size() > 2) {
			ActivePath(lowestSpeed);
		}
	} else {
		FallbackBasePos();
	}
}

void CDefendTask::FallbackBasePos()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CSetupManager* setupMgr = circuit->GetSetupManager();
	CThreatMap* threatMap = circuit->GetThreatMap();

	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());
	const AIFloat3& endPos = isScripted ? position : setupMgr->GetBasePos();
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

void CDefendTask::ApplyBasePos(const CQueryPathSingle* query)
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

void CDefendTask::Fallback()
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

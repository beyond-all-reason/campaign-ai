/*
 * Regroup.cpp
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#include "task/fighter/Regroup.h"
#include "task/fighter/SquadTask.h"
#include "map/ThreatMap.h"
#include "module/TaskModule.h"
#include "terrain/TerrainManager.h"
#include "unit/CircuitUnit.h"
#include "CircuitAI.h"
#include "util/Utils.h"

namespace circuit {

using namespace springai;

CRegroup::CRegroup(const AIFloat3& groupPos, int frame)
		: ISquadInterruption(Kind::REGROUP)
		, groupPos(groupPos)
		, startFrame(frame)
{
}

CRegroup::~CRegroup()
{
}

bool CRegroup::Update(ISquadTask* task, int frame)
{
	CCircuitUnit* leader = task->GetLeader();
	if (leader == nullptr) {
		return false;
	}

	int gatherCount = 0;
	float maxSqDist = 0.f;
	for (CCircuitUnit* unit : task->GetAssignees()) {
		if (task->CanGather(unit, frame)) {
			++gatherCount;
			maxSqDist = std::max(maxSqDist, groupPos.SqDistance2D(unit->GetLastPos()));
		}
	}
	if (gatherCount == 0) {
		return false;
	}

	const float groupRange = task->GetGroupRange(gatherCount);
	if (frame >= startFrame + FRAMES_PER_SEC * 60) {
		RemoveStuckUnits(task, groupRange);
		return false;
	}

	CThreatMap* threatMap = task->GetManager()->GetCircuit()->GetThreatMap();
	threatMap->SetThreatType(leader);
	if (threatMap->GetThreatAt(groupPos) >= THREAT_MIN) {
		return false;
	}

	return maxSqDist > SQUARE(groupRange * 0.5f);  // hysteresis
}

void CRegroup::RemoveStuckUnits(ISquadTask* task, float groupRange) const
{
	CCircuitAI* circuit = task->GetManager()->GetCircuit();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	const float sqGroupRange = SQUARE(groupRange);
	for (CCircuitUnit* unit : task->GetAssignees()) {
		if (unit->GetCircuitDef()->IsPlane()) {
			continue;
		}
		const AIFloat3& pos = unit->GetLastPos();
		if (!geom::is_in_sqrange(groupPos, pos, sqGroupRange)
			&& ((unit->GetTaskFrame() < startFrame) || !terrainMgr->CanMoveToPos(unit->GetArea(), pos)))
		{
			TRY_UNIT(circuit, unit,
				unit->CmdStop();
				unit->CmdSetMoveState(CCircuitDef::MoveType::ROAM);
			)
			circuit->Garbage(unit, "stuck");
//			circuit->GetBuilderManager()->EnqueueTask(TaskB::Reclaim(IBuilderTask::Priority::HIGH, unit));
		}
	}
}

} // namespace circuit

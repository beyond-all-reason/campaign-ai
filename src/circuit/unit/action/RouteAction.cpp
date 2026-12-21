/*
 * RouteAction.cpp
 *
 *  Created on: Feb 16, 2026
 *      Author: rlcevg
 */

#include "unit/action/RouteAction.h"
#include "unit/CircuitUnit.h"
#include "task/UnitTask.h"
#include "CircuitAI.h"
#include "util/Utils.h"

#include "AISCommands.h"

namespace circuit {

using namespace springai;

CRouteAction::CRouteAction(CCircuitUnit* owner, bool isLoop, int squareSize, float speed)
		: ITravelAction(owner, Type::MOVE, squareSize, speed)
		, groupSync(nullptr)
		, isLoop(isLoop)
{
	minSqDist = SQUARE(squareSize);
}

CRouteAction::~CRouteAction()
{
}

void CRouteAction::SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed)
{
	assert(pPath != nullptr);
	int pathIndex = pathIterator;
	ITravelAction::SetPath(pPath, speed);
	pathIterator = pathIndex;  // restore pathIterator
	lastSector = -1;
}

int CRouteAction::InitPathIterator(int pathIndex)
{
	pathIterator = (pathIndex < 0) ? NearestPathIterator() : pathIndex;
	return pathIterator;
}

void CRouteAction::NotifyGroupArrived()
{
	if (groupSync == nullptr) {
		return;  // no group — proceed alone
	}
	// Signal arrival for the current point; once per owner per round.
	// NOTE: an owner may signal for round R only after it travelled for R
	// (released == R-1, or R == 0 at the start). This stops a straggler
	// lingering near an already-passed point from re-signalling and completing
	// the round prematurely — which would let only the fast member advance.
	// NOTE: per-owner round state lives in the task-owned groupSync.
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	const int round = groupSync->round;
	const bool travelled = (groupSync->GetReleased(unit) == round - 1) || (round == 0);
	if (travelled && (groupSync->GetSignaled(unit) < round)) {
		++groupSync->arrived;
		groupSync->SetSignaled(unit, round);
	}
	// NOTE: release check runs every call, not only on signal — a member may
	// die or leave the task after this unit signalled, shrinking the group
	if (groupSync->arrived >= (int)groupSync->group.size()) {
		// the whole living group has arrived — release everyone, next round
		groupSync->arrived = 0;
		++groupSync->round;
	}
}

bool CRouteAction::IsGroupGathered() const
{
	// released once the whole living group has signalled for this round
	// (arrived drained to 0 and round advanced past this owner's signal)
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	return (groupSync == nullptr) || ((groupSync->GetSignaled(unit) == groupSync->round - 1) &&
		(groupSync->arrived == 0));
}

void CRouteAction::ConsumeRelease()
{
	// called by the owner right after it advances past the released point;
	// records that this owner travelled for the current (next) round
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	if (groupSync != nullptr) {
		groupSync->SetReleased(unit, groupSync->round - 1);
	}

	unit->GetTask()->OnTravelPoint(unit);
}

void CRouteAction::Update(CCircuitAI* circuit)
{
	if (lastFrame + FRAMES_PER_SEC > circuit->GetLastFrame()) {
		return;
	}
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	lastFrame = circuit->GetLastFrame();
	const AIFloat3& pos = unit->GetPos(lastFrame);
	if (geom::is_in_sqrange(pos, pPath->posPath[pathIterator], minSqDist)) {
		if (pathIterator < (int)pPath->posPath.size() - 1) {
			// reached a control point — signal arrival; advance the path
			// only after the whole group has signalled
			NotifyGroupArrived();
			if (!IsGroupGathered()) {
				return;  // hold at the control point until all members signal
			}
			++pathIterator;
			// this owner passed the point; may signal next round
			ConsumeRelease();  // emits IUnitTask::OnTravelPoint
		} else {
			if (isLoop) {
				pathIterator = 0;
			} else {
				StateFinish();  // emits IUnitTask::OnTravelEnd
				return;
			}
		}
	}
	if (pathIterator == lastSector) {
		return;
	}
	lastSector = pathIterator;
	TRY_UNIT(circuit, unit,
		unit->CmdMoveTo(pPath->posPath[pathIterator], UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, lastFrame + FRAMES_PER_SEC * 300);
		unit->CmdWantedSpeed(speed);
	)
}

int CRouteAction::NearestPathIterator()
{
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	const AIFloat3& pos = unit->GetPos(lastFrame);
	unsigned int best = 0;
	float bestSq = std::numeric_limits<float>::max();
	for (unsigned int i = 0; i < pPath->posPath.size(); ++i) {
		const float sq = pos.SqDistance2D(pPath->posPath[i]);
		if (sq < bestSq) {
			bestSq = sq;
			best = i;
		}
	}
	if ((best + 1 < pPath->posPath.size()) && (bestSq < minSqDist)) {
		++best;
	}
	return best;
}

} // namespace circuit

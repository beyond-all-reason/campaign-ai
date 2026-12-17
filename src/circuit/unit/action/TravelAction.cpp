/*
 * TravelAction.cpp
 *
 *  Created on: Feb 16, 2016
 *      Author: rlcevg
 */

#include "unit/action/TravelAction.h"
#include "unit/CircuitUnit.h"
#include "unit/CircuitDef.h"
#include "task/UnitTask.h"
#include "CircuitAI.h"
#include "util/Utils.h"

#include "spring/SpringCallback.h"

namespace circuit {

using namespace springai;

ITravelAction::ITravelAction(CCircuitUnit* owner, Type type, int squareSize, float speed)
		: IUnitAction(owner, type)
		, speed(speed)
		, pathIterator(0)
		, lastSector(-1)
		, lastFrame(-1)
		, groupSync(nullptr)
{
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	CCircuitDef* cdef = unit->GetCircuitDef();
	int size = std::max(cdef->GetMoveXSize(), cdef->GetMoveZSize());
	int incMod = std::max(size / 4, 1);
	if (cdef->IsPlane()) {
		incMod *= 8;
	} else if (cdef->IsAbleToFly()) {
		incMod *= 3;
	} else if (cdef->IsTurnLarge()) {
		incMod *= 2;
	}
	increment = incMod * DEFAULT_SLACK / squareSize + 1;
	minSqDist = squareSize * increment;  // / 2;
	minSqDist *= minSqDist;
}

ITravelAction::ITravelAction(CCircuitUnit* owner, Type type, const std::shared_ptr<CPathInfo>& pPath,
		int squareSize, float speed)
		: ITravelAction(owner, type, squareSize, speed)
{
	this->pPath = pPath;
}

ITravelAction::~ITravelAction()
{
}

void ITravelAction::OnEnd()
{
	IAction::OnEnd();
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	unit->GetTask()->OnTravelEnd(unit);  // WARNING: do not clear/delete unit actions
}

void ITravelAction::SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed)
{
	// NOTE: pPath can be null. Caller uses StateWait() after this call in such cases
	pathIterator = 0;
	this->pPath = pPath;
	this->speed = speed;
//	lastSector = -1;
	lastFrame = -1;
	StateActivate();
}

int ITravelAction::GroupSync::GetLiveCount() const
{
	int count = 0;
	for (CCircuitUnit* unit : group) {
		if (!unit->IsDead()) {
			++count;
		}
	}
	return count;
}

void ITravelAction::NotifyGroupArrived()
{
	if (groupSync == nullptr) {
		return;  // no group — proceed alone
	}
	// Signal arrival for the current point; once per owner per round.
	// NOTE: an owner may signal for round R only after it travelled for R
	// (releasedRound == R-1, or R == 0 at the start). This stops a straggler
	// lingering near an already-passed point from re-signalling and completing
	// the round prematurely — which would let only the fast member advance.
	const int round = groupSync->round;
	const bool travelled = (releasedRound == round - 1) || (round == 0);
	if (travelled && (signaledRound < round)) {
		++groupSync->arrived;
		signaledRound = round;
	}
	// NOTE: release check runs every call, not only on signal — a member may
	// die or leave the task after this unit signalled, shrinking the group
	if (groupSync->arrived >= groupSync->GetLiveCount()) {
		// the whole living group has arrived — release everyone, next round
		groupSync->arrived = 0;
		++groupSync->round;
	}
}

bool ITravelAction::IsGroupGathered() const
{
	// released once the whole living group has signalled for this round
	// (arrived drained to 0 and round advanced past this owner's signal)
	return (groupSync == nullptr) || ((signaledRound == groupSync->round - 1) &&
		(groupSync->arrived == 0));
}

void ITravelAction::ConsumeRelease()
{
	// called by the owner right after it advances past the released point;
	// records that this owner travelled for the current (next) round
	if (groupSync != nullptr) {
		releasedRound = groupSync->round - 1;
	}
}

int ITravelAction::CalcSpeedStep(CCircuitAI* circuit, float& stepSpeed)
{
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	const AIFloat3& pos = unit->GetPos(lastFrame);
	int pathMaxIndex = pPath->posPath.size() - 1;

//	int lastStep = pathIterator;
	float sqDistToStep = pos.SqDistance2D(pPath->posPath[pathIterator]);
	int step = std::min(pathIterator + increment, pathMaxIndex);
	float sqNextDistToStep = pos.SqDistance2D(pPath->posPath[step]);
	while ((sqNextDistToStep < sqDistToStep) && (pathIterator < pathMaxIndex)) {
		pathIterator = step;
		sqDistToStep = sqNextDistToStep;
		step = std::min(pathIterator + increment, pathMaxIndex);
		sqNextDistToStep = pos.SqDistance2D(pPath->posPath[step]);
	}

	if (/*(pathIterator == lastStep) && */((int)sqDistToStep > minSqDist)
		&& (pPath->path[pathIterator + pPath->start] == lastSector))
	{
		return -1;
	} else {
		stepSpeed = speed;
	}
	lastSector = pPath->path[pathIterator + pPath->start];

	if ((int)sqDistToStep <= minSqDist) {
		pathIterator = step;
		if (pathIterator == pathMaxIndex) {
			StateFinish();
			return circuit->GetCallback()->Unit_HasCommands(unit->GetId()) ? -2 : -1;
		}
	}

	return pathMaxIndex;
}

#ifdef DEBUG_VIS
void ITravelAction::Log(CCircuitAI* circuit)
{
	circuit->LOG("travel: %p | state: %i", this, state);
}
#endif

} // namespace circuit

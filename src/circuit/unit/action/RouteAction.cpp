/*
 * RouteAction.cpp
 *
 *  Created on: Feb 16, 2026
 *      Author: rlcevg
 */

#include "unit/action/RouteAction.h"
#include "unit/CircuitUnit.h"
#include "CircuitAI.h"
#include "util/Utils.h"

#include "AISCommands.h"

namespace circuit {

using namespace springai;

CRouteAction::CRouteAction(CCircuitUnit* owner, int squareSize, float speed)
		: ITravelAction(owner, Type::MOVE, squareSize, speed)
{
	minSqDist = SQUARE(squareSize);
}

CRouteAction::~CRouteAction()
{
}

void CRouteAction::SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed)
{
	assert(pPath != nullptr);
	this->pPath = pPath;
	this->speed = speed;
	lastSector = -1;
	lastFrame = -1;
	StateActivate();
}

void CRouteAction::InitPathIterator()
{
	pathIterator = NearestPathIterator();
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
			ConsumeRelease();  // this owner passed the point; may signal next round
		} else {
			StateFinish();
			return;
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

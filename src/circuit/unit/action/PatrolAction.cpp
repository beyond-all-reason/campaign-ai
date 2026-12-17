/*
 * PatrolAction.cpp
 *
 *  Created on: Dec 14, 2026
 *      Author: rlcevg
 */

#include "unit/action/PatrolAction.h"
#include "unit/CircuitUnit.h"
#include "CircuitAI.h"
#include "util/Utils.h"

#include "AISCommands.h"

namespace circuit {

using namespace springai;

CPatrolAction::CPatrolAction(CCircuitUnit* owner, int squareSize, float speed)
		: ITravelAction(owner, Type::PATROL, squareSize, speed)
		, pointIndex(0)
		, patrolRadius(DUP_CMD_DIST)
{
}

CPatrolAction::CPatrolAction(CCircuitUnit* owner, const F3Vec& points, int squareSize, float speed)
		: ITravelAction(owner, Type::PATROL, squareSize, speed)
		, points(points)
		, pointIndex(0)
		, patrolRadius(DUP_CMD_DIST)
{
}

CPatrolAction::~CPatrolAction()
{
}

void CPatrolAction::SetPoints(const F3Vec& points)
{
	for (const AIFloat3& pos: points) {
		if (!geom::is_in_map(pos)) {
			return;  // invalid point — ignore the whole list
		}
	}
	if (points.empty()) {
		return;
	}
	this->points = points;
	pointIndex = 0;
}

void CPatrolAction::Update(CCircuitAI* circuit)
{
	if (lastFrame + FRAMES_PER_SEC > circuit->GetLastFrame()) {
		return;
	}
	CCircuitUnit* unit = static_cast<CCircuitUnit*>(ownerList);
	if (unit->IsJumping()) {
		return;
	}
	lastFrame = circuit->GetLastFrame();

	if (points.empty()) {
		StateWait();
		return;
	}

	const AIFloat3& startPos = unit->GetPos(lastFrame);
	const AIFloat3& targetPos = points[pointIndex];

	// reached the current patrol point — signal arrival; switch to the next
	// point (wrap around) only after the whole group has signalled
	if (geom::is_in_sqrange(startPos, targetPos, SQUARE(patrolRadius))) {
		NotifyGroupArrived();
		if (!IsGroupGathered()) {
			return;  // hold at the control point until all members signal
		}
		pointIndex = (pointIndex + 1) % (int)points.size();
		ConsumeRelease();  // this owner passed the point; may signal next round
		StateActivate();
	}

	TRY_UNIT(circuit, unit,
		unit->CmdMoveTo(points[pointIndex], UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, lastFrame + FRAMES_PER_SEC * 300);
		unit->CmdWantedSpeed(speed);
	)
}

} // namespace circuit

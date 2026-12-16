/*
 * PatrolAction.h
 *
 *  Created on: Dec 14, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UNIT_ACTION_PATROLACTION_H_
#define SRC_CIRCUIT_UNIT_ACTION_PATROLACTION_H_

#include "unit/action/TravelAction.h"
#include "util/Defines.h"

namespace circuit {

// Patrols a unit between an ordered list of points (engine patrol orders).
// Cycles through points: last -> first -> ... ; re-arms on reaching a point.
class CPatrolAction final: public ITravelAction {
public:
	CPatrolAction(CCircuitUnit* owner, int squareSize, float speed = NO_SPEED_LIMIT);
	CPatrolAction(CCircuitUnit* owner, const F3Vec& points, int squareSize, float speed = NO_SPEED_LIMIT);
	virtual ~CPatrolAction();

	virtual void Update(CCircuitAI* circuit) override;

	const F3Vec& GetPoints() const { return points; }
	void SetPoints(const F3Vec& points);  // invalid/empty list is ignored

private:
	F3Vec points;
	int pointIndex;  // current patrol target index (wraps around)
	float patrolRadius;
};

} // namespace circuit

#endif // SRC_CIRCUIT_UNIT_ACTION_PATROLACTION_H_

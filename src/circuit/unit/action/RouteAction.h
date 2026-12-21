/*
 * RouteAction.h
 *
 *  Created on: Feb 16, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_
#define SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

#include "unit/action/TravelAction.h"
#include "util/GroupSync.h"

namespace circuit {

class CRouteAction final: public ITravelAction {
public:
	// Group synchronization: an arrived unit signals arrival (NotifyGroupArrived)
	// instead of checking members itself. Signals are counted in a shared
	// CGroupSync owned by the task (e.g. CPatrolTask). When the whole group
	// has signalled the current control point, "round" advances and every
	// member is released.
	CRouteAction(CCircuitUnit* owner, bool isLoop, int squareSize, float speed = NO_SPEED_LIMIT);
	virtual ~CRouteAction();

	virtual void SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed = NO_SPEED_LIMIT) override;
	int InitPathIterator(int pathIndex = -1);

	void SetGroupSync(CGroupSync* sync) { groupSync = sync; }
	void NotifyGroupArrived();  // signal: this unit reached the control point
	bool IsGroupGathered() const;  // true when the whole group has signalled
	void ConsumeRelease();  // mark this owner released; allows next-round signal

	virtual void Update(CCircuitAI* circuit) override;

protected:
	int NearestPathIterator();

	CGroupSync* groupSync;  // task-owned; shared by all actions of the same route group
	bool isLoop;
};

} // namespace circuit

#endif // SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

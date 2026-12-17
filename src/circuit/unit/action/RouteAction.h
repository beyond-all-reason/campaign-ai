/*
 * RouteAction.h
 *
 *  Created on: Feb 16, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_
#define SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

#include "unit/action/TravelAction.h"

#include <set>

namespace circuit {

class CRouteAction final: public ITravelAction {
public:
	CRouteAction(CCircuitUnit* owner, bool isLoop, int squareSize, float speed = NO_SPEED_LIMIT);
	virtual ~CRouteAction();

	virtual void SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed = NO_SPEED_LIMIT) override;
	int InitPathIterator(int pathIndex = -1);

	// Group synchronization: an arrived unit signals arrival (NotifyGroupArrived)
	// instead of checking members itself. Signals are counted in a shared
	// GroupSync owned by the task. When the whole group has signalled the
	// current control point, "round" advances and every member is released.
	struct GroupSync {
		std::set<CCircuitUnit*> group;  // task assignees; owner included
		int arrived = 0;  // units that signalled at the current round
		int round = 0;  // current control point; advances when the group is complete

		int GetLiveCount() const;  // living members (dead ones never signal)
	};

	void SetGroupSync(GroupSync* sync) { groupSync = sync; }
	void NotifyGroupArrived();  // signal: this unit reached the control point
	bool IsGroupGathered() const;  // true when the whole group has signalled
	void ConsumeRelease();  // mark this owner released; allows next-round signal

	virtual void Update(CCircuitAI* circuit) override;

protected:
	int NearestPathIterator();

	GroupSync* groupSync;  // shared by all actions of the same route group; task-owned
	int signaledRound = -1;  // control-point round this owner last signalled at
	int releasedRound = -1;  // round this owner last passed (advanced past)
	bool isLoop;
};

} // namespace circuit

#endif // SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

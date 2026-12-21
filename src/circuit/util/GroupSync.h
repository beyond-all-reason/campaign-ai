/*
 * GroupSync.h
 *
 *  Created on: Dec 18, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UTIL_GROUPSYNC_H_
#define SRC_CIRCUIT_UTIL_GROUPSYNC_H_

#include "unit/CircuitUnit.h"

#include <map>
#include <set>

namespace circuit {

// Group waypoint synchronization state.
// NOTE: Owned by the task (e.g. CPatrolTask), not by the route actions.
// All actions of one route group share a single instance:
// an arrived unit signals arrival (NotifyArrived) instead of checking
// members itself. Signals are counted here. When the whole group has
// signalled the current control point, "round" advances and every
// member is released.
class CGroupSync {
public:
	std::set<CCircuitUnit*> group;  // task assignees; owner included
	int arrived = 0;  // units that signalled at the current round
	int round = 0;  // current control point; advances when the group is complete

	// Per-owner protocol state: the control-point round this owner last
	// signalled at / last passed (advanced past). Tracked here so the
	// synchronization data lives in the task, not in the actions.
	void SetSignaled(CCircuitUnit* unit, int round) { signaledRound[unit] = round; }
	int GetSignaled(CCircuitUnit* unit) const {
		auto it = signaledRound.find(unit);
		return (it != signaledRound.end()) ? it->second : -1;
	}
	void SetReleased(CCircuitUnit* unit, int round) { releasedRound[unit] = round; }
	int GetReleased(CCircuitUnit* unit) const {
		auto it = releasedRound.find(unit);
		return (it != releasedRound.end()) ? it->second : -1;
	}

	void Clear() {
		group.clear();
		arrived = 0;
		round = 0;
		signaledRound.clear();
		releasedRound.clear();
	}

private:
	std::map<CCircuitUnit*, int> signaledRound;  // unit: last signalled round
	std::map<CCircuitUnit*, int> releasedRound;  // unit: last travelled round
};

} // namespace circuit

#endif // SRC_CIRCUIT_UTIL_GROUPSYNC_H_
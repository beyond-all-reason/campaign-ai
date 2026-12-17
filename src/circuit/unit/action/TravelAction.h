/*
 * TravelAction.h
 *
 *  Created on: Feb 16, 2016
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UNIT_ACTION_TRAVELACTION_H_
#define SRC_CIRCUIT_UNIT_ACTION_TRAVELACTION_H_

#include "unit/action/UnitAction.h"
#include "terrain/path/PathInfo.h"
#include "AIFloat3.h"

#include <memory>
#include <set>

namespace circuit {

constexpr float DUP_CMD_DIST = 512.f;

class ITravelAction: public IUnitAction {
public:
	ITravelAction(CCircuitUnit* owner, Type type, int squareSize, float speed = NO_SPEED_LIMIT);
	ITravelAction(CCircuitUnit* owner, Type type, const std::shared_ptr<CPathInfo>& pPath,
			int squareSize, float speed = NO_SPEED_LIMIT);
	virtual ~ITravelAction();

	virtual void OnEnd() override;

	virtual void SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed = NO_SPEED_LIMIT);
	const std::shared_ptr<CPathInfo>& GetPath() const { return pPath; }

	// Force move-orders
	void InvalidateLastSector() { lastSector = -1; }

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

protected:
	int CalcSpeedStep(CCircuitAI* circuit, float& stepSpeed);

	std::shared_ptr<CPathInfo> pPath;
	float speed;
	int pathIterator;
	int increment;
	int minSqDist;
	int lastSector;  // last issued sector index
	int lastFrame;

	GroupSync* groupSync;  // shared by all actions of the same route group; task-owned
	int signaledRound = -1;  // control-point round this owner last signalled at
	int releasedRound = -1;  // round this owner last passed (advanced past)

#ifdef DEBUG_VIS
public:
	void Log(CCircuitAI* circuit);
#endif
};

} // namespace circuit

#endif // SRC_CIRCUIT_UNIT_ACTION_TRAVELACTION_H_

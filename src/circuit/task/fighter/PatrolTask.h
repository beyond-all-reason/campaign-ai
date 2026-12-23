/*
 * PatrolTask.h
 *
 *  Created on: Dec 18, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_

#include "task/fighter/SquadTask.h"

namespace circuit {

class CCircuitDef;
class CQueryPathMulti;
class CQueryPathSingle;

// Squad patrol task: mirrors CDefendTask (target selection, re-group),
// no merge, but its default behaviour is patrolling a route via SetRoute.
// Patrol is driven by plain CMoveAction per waypoint: the task holds the
// waypoint list and the current waypoint index, and on ITravelAction::OnEnd
// (arrival at the active waypoint) each unit signals its arrival here
// (routeSignaled). Once every member of the group has signalled, the task
// advances the index (wraps if isLoop) and issues the next CMoveAction
// for each unit. ENGAGE (combat) interrupts patrol; the task resumes
// moving to the active waypoint after the fight.
class CPatrolTask final: public ISquadTask {
public:
	friend class CInitScript;

	CPatrolTask(ITaskModule* mgr, const springai::AIFloat3& position);
	virtual ~CPatrolTask();

	virtual bool CanAssignTo(CCircuitUnit* unit) const override { return true; }
	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void Start(CCircuitUnit* unit) override;

	virtual void OnTravelEnd(CCircuitUnit* unit) override;

	// Script API
	virtual void SetTargetPos(const springai::AIFloat3& pos) override;
	void SetRoute(const std::vector<springai::AIFloat3>&& waypoints, bool isLoop);

private:
	virtual bool IsUpdateDue(int frame) const override;
	virtual void UpdateTask() override;
	virtual void ResumePath() override;
	bool FindTargetScripted();
	bool FindTargetVIP();
	void ApplyTargetPath(const CQueryPathMulti* query);
	void FallbackBasePos();
	void ApplyBasePos(const CQueryPathSingle* query);
	void Fallback();

	void IssueMove();  // move every unit to the active waypoint (position)
	bool CheckRouteSignaled();  // if everyone signaled - advance
	void GotoNextPoint();  // advance routePoint and issue the move to the new waypoint

	std::vector<springai::AIFloat3> waypoints;  // scripted patrol route
	int routePoint = 0;  // active waypoint index into waypoints
	bool isLoop = true;  // patrol is a loop by default
	bool hasRoute = false;

	springai::AIFloat3 foundPos;  // result of FindTarget
	springai::AIFloat3 targetAnchor;
	float targetAnchorRange = -1.f;

	std::map<CCircuitUnit*, int> routeSignaled;  // unit: last waypoint index it signalled arrival for
	int routeImpatienceFrame;  // impatience frame on a route point
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_
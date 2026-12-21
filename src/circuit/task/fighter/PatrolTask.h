/*
 * PatrolTask.h
 *
 *  Created on: Dec 18, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_

#include "task/fighter/SquadTask.h"
#include "util/GroupSync.h"

namespace circuit {

class CCircuitDef;
class CQueryPathMulti;
class CQueryPathSingle;

// Squad patrol task: mirrors CDefendTask (target selection, merge,
// re-group) but its default behaviour is patrolling a route via SetRoute.
// Group waypoint synchronization is task-owned: the task holds a CGroupSync
// that is handed to every CRouteAction of the squad (same protocol as
// CDefendTask::SetRoute — the action notifies arrival, the task releases
// the group once every member has signalled).
class CPatrolTask final: public ISquadTask {
public:
	friend class CInitScript;

	CPatrolTask(ITaskModule* mgr, const springai::AIFloat3& position, float maxPower, float powerMod);
	virtual ~CPatrolTask();

	virtual bool CanAssignTo(CCircuitUnit* unit) const override;
	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void Start(CCircuitUnit* unit) override;
	virtual void Update() override;

	virtual void OnTravelPoint(CCircuitUnit* unit) override;

	// Script API
	virtual void SetTargetPos(const springai::AIFloat3& pos) override;
	void SetRoute(const std::vector<springai::AIFloat3>&& waypoints, bool isLoop);

	void SetMaxPower(float power) { maxPower = power * powerMod; }

protected:
	float GetMaxPower() const { return maxPower; }

private:
	virtual void Merge(ISquadTask* task) override;
	bool CanAttackTarget(CCircuitDef* cdef, CEnemyInfo* enemy, CMap* map, float weaponRange, int canTargetCat) const;
	bool FindTarget();
	bool FindTargetScripted();
	bool FindTargetVIP();
	void ApplyTargetPath(const CQueryPathMulti* query);
	void FallbackFrontPos();
	void ApplyFrontPos(const CQueryPathMulti* query);
	void FallbackBasePos();
	void ApplyBasePos(const CQueryPathSingle* query);
	void Fallback();

	void ApplyRoute();  // (re)install patrol route travel actions for the whole group

	std::vector<springai::AIFloat3> waypoints;  // scripted patrol route
	bool isLoop = true;  // patrol is a loop by default
	bool hasRoute = false;

	FightType check;
	FightType promote;
	float maxPower;
	springai::AIFloat3 foundPos;  // result of FindTarget
	springai::AIFloat3 targetAnchor;
	float targetAnchorRange = -1.f;

	CGroupSync routeSync;  // task-owned arrival signals for the patrol route
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_PATROLTASK_H_
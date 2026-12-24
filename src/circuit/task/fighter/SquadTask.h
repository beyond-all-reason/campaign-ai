/*
 * SquadTask.h
 *
 *  Created on: Jan 23, 2016
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_

#include "task/fighter/FighterTask.h"
#include "terrain/path/MicroPather.h"

#include <memory>

namespace circuit {

class ISquadTask: public IFighterTask {
	friend class CInitScript;

protected:
	ISquadTask(ITaskModule* mgr, FightType type, float powerMod);
public:
	virtual ~ISquadTask();

	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker) override;

	virtual void Merge(ISquadTask* task);

	void StopRetaliate();

	// Script API
	virtual void SetTargetPos(const springai::AIFloat3& pos) override;

	bool IsScripted() const { return isScripted; }
	const std::map<float, std::set<CCircuitUnit*>>& GetRangeUnits() const { return rangeUnits; }

	virtual CCircuitUnit* GetLeader() const override { return leader; }
	const springai::AIFloat3& GetLeaderPos(int frame) const;

private:
	void FindLeader(decltype(units)::iterator itBegin, decltype(units)::iterator itEnd);

	bool IsMergeSafe() const;
	ISquadTask* CheckMergeTask();

	bool IsMustRegroup();
	void Gather(const springai::AIFloat3& pos);

	bool IsMustDisengage(CEnemyInfo* attacker) const;
	void Disengage();
	void ApplyDisengageSafePos(const CQueryPathMulti* query);
	void UpdateDisengage();
	void FallbackDisengage();
	void ApplyDisengagePath(const CQueryPathSingle* query);

	bool IsNearVipTarget() const;
	bool IsMustRetaliate(CEnemyInfo* attacker) const;
	void SetRetaliateTarget(CEnemyInfo* attacker);

protected:
	ISquadTask* GetMergeTask();
	bool IsInterrupted() const { return (State::ROAM != state) && (State::ENGAGE != state); }
	void UpdateInterrupt();
	bool UpdateRetaliate();
	void ActivePath(float speed = NO_SPEED_LIMIT);
	NSMicroPather::HitFunc GetHitTest() const;
	void Attack(const int frame);
	void Attack(const int frame, const bool isGround);

	float lowestRange;
	float highestRange;
	float lowestSpeed;
	float highestSpeed;
	// NOTE: Using unit instead of area directly may save from processing UpdateAreaUsers
	CCircuitUnit* leader;  // slowest, weakest unit, true leader
	springai::AIFloat3 groupPos;
	springai::AIFloat3 prevGroupPos;
	std::shared_ptr<CPathInfo> pPath;

	std::map<float, std::set<CCircuitUnit*>> rangeUnits;

	int groupFrame;
	int attackFrame;
	int retaliateFrame;
	ICoreUnit::Id retaliateTargetId = -1;

	bool isRetaliateRole = false;
	bool isDisengageAllowed = false;
	bool isFightGather = false;

#ifdef DEBUG_VIS
public:
	virtual void Log() override;
#endif
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_

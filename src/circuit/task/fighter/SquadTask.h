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

#include <limits>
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

	virtual void Update() override;

	virtual void OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker) override;

	virtual void Merge(ISquadTask* task);

	bool IsScripted() const { return isScripted; }
	const std::map<float, std::set<CCircuitUnit*>>& GetRangeUnits() const { return rangeUnits; }

	virtual CCircuitUnit* GetLeader() const override { return leader; }
	const springai::AIFloat3& GetLeaderPos(int frame) const;

	// Script API
	virtual void SetTargetPos(const springai::AIFloat3& pos) override;
	void EndInterruption();

private:
	void FindLeader(decltype(units)::iterator itBegin, decltype(units)::iterator itEnd);

	bool IsMergeSafe() const;
	ISquadTask* CheckMergeTask();

	bool CanRetaliate() const;
	float GetRetaliationRadius() const;
	void Retaliate(CEnemyInfo* attacker);
	CEnemyInfo* FindAttacker(int frame);
	bool UpdateRetaliation(int frame);

protected:
	virtual bool IsUpdateDue(int frame) const = 0;
	virtual void UpdateTask() = 0;
	virtual void ResumePath();
	virtual bool UpdateDisengagement() { return false; }

	virtual springai::AIFloat3 GetRetaliationOrigin() const { return -RgtVector; }  // invalid: does not retaliate
	// Attacks the enemy or moves to the position. Returns false if the task refuses the enemy.
	virtual bool PursueTarget(CEnemyInfo* enemy, const springai::AIFloat3& pos) { return false; }

	ISquadTask* GetMergeTask();
	bool IsMustRegroup();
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
	springai::AIFloat3 retaliationPos;  // invalid: not retaliating
	std::shared_ptr<CPathInfo> pPath;

	std::map<float, std::set<CCircuitUnit*>> rangeUnits;
	std::set<ICoreUnit::Id> nextAttackerIds;

	int groupFrame;
	int attackFrame;
	int damageFrame = -1;

	ICoreUnit::Id attackerId = -1;  // -1: returning to retaliationPos
	float retaliationRadius = 0.f;
	float returnRange = std::numeric_limits<float>::max();  // default: does not return to retaliationPos

	bool isFightRegroup = false;
	bool isShieldRetreat = false;

	// Script API
	bool canRetaliate = true;
	float retaliationRange = -1.f;  // -1: determined by a calculation

#ifdef DEBUG_VIS
public:
	virtual void Log() override;
#endif
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_

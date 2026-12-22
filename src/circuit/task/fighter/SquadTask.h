/*
 * SquadTask.h
 *
 *  Created on: Jan 23, 2016
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_

#include "task/fighter/FighterTask.h"
#include "task/fighter/SquadInterruption.h"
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

	virtual void Merge(ISquadTask* task);

	bool IsScripted() const { return isScripted; }
	const std::map<float, std::set<CCircuitUnit*>>& GetRangeUnits() const { return rangeUnits; }

	virtual CCircuitUnit* GetLeader() const override { return leader; }
	const springai::AIFloat3& GetLeaderPos(int frame) const;

	bool CanGather(CCircuitUnit* unit, int frame) const;
	float GetGroupRange(int gatherCount) const;

	ISquadInterruption* GetInterruption() const { return interruption.get(); }
	bool IsInterruptedBy(ISquadInterruption::Kind kind) const {
		return (interruption != nullptr) && (interruption->GetKind() == kind);
	}
	void EndInterruption();

private:
	void FindLeader(decltype(units)::iterator itBegin, decltype(units)::iterator itEnd);

	bool IsMergeSafe() const;
	ISquadTask* CheckMergeTask();
	bool StartRegroup(int frame);

	std::unique_ptr<ISquadInterruption> interruption;

protected:
	ISquadTask* GetMergeTask();
	bool IsMustRegroup();
	void ActivePath(float speed = NO_SPEED_LIMIT);
	NSMicroPather::HitFunc GetHitTest() const;
	void Attack(const int frame);
	void Attack(const int frame, const bool isGround);

	void StartInterruption(std::unique_ptr<ISquadInterruption> value);

	float lowestRange;
	float highestRange;
	float lowestSpeed;
	float highestSpeed;
	// NOTE: Using unit instead of area directly may save from processing UpdateAreaUsers
	CCircuitUnit* leader;  // slowest, weakest unit, true leader
	springai::AIFloat3 prevGroupPos;
	std::shared_ptr<CPathInfo> pPath;

	std::map<float, std::set<CCircuitUnit*>> rangeUnits;

	int attackFrame;

#ifdef DEBUG_VIS
public:
	virtual void Log() override;
#endif
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_SQUADTASK_H_

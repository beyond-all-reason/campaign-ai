/*
 * DefendTask.h
 *
 *  Created on: Feb 12, 2016
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_DEFENDTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_DEFENDTASK_H_

#include "task/fighter/SquadTask.h"

namespace circuit {

class CDefendTask final: public ISquadTask {
public:
	friend class CInitScript;

	CDefendTask(ITaskModule* mgr, const springai::AIFloat3& position,
				FightType check, FightType promote, float maxPower, float powerMod);
	virtual ~CDefendTask();

	virtual bool CanAssignTo(CCircuitUnit* unit) const override;
	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void Start(CCircuitUnit* unit) override;
	virtual void Update() override;

	virtual void OnTravelEnd(CCircuitUnit* unit) override;

	// Script API
	virtual void SetTargetPos(const springai::AIFloat3& pos) override;

	void SetMaxPower(float power) { maxPower = power * powerMod; }
//	void SetWantedTarget(CEnemyInfo* enemy) { SetTarget(enemy); }

	FightType GetPromote() const { return promote; }

protected:
	float GetMaxPower() const { return maxPower; }

private:
	virtual void Merge(ISquadTask* task) override;
	virtual bool IsUpdateDue(int frame) const override;
	virtual void UpdateTask() override;
	virtual void ResumePath() override;
	void PursueFoundTarget();
	bool FindTarget();
	bool FindTargetScripted();
	CEnemyInfo* GetVipTarget() const;
	bool CanAcceptTarget(CEnemyInfo* enemy) const;
	bool AcceptTarget(CEnemyInfo* enemy);
	bool IsInEngageRange(const springai::AIFloat3& pos) const;
	void ApplyTargetPath(const CQueryPathMulti* query);
	virtual springai::AIFloat3 GetRetaliationOrigin() const override;
	virtual bool PursueTarget(CEnemyInfo* enemy, const springai::AIFloat3& pos) override;
	void FallbackFrontPos();
	void ApplyFrontPos(const CQueryPathMulti* query);
	void FallbackBasePos();
	void ApplyBasePos(const CQueryPathSingle* query);
	void Fallback();

	FightType check;
	FightType promote;
	float maxPower;
	springai::AIFloat3 foundPos;  // result of FindTarget
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_DEFENDTASK_H_

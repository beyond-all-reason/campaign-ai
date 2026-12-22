/*
 * Regroup.h
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_REGROUP_H_
#define SRC_CIRCUIT_TASK_FIGHTER_REGROUP_H_

#include "task/fighter/SquadInterruption.h"

namespace circuit {

// Gathers the squad's units at one position. After 60 seconds, units still out of range are removed as stuck.
class CRegroup final: public ISquadInterruption {
public:
	CRegroup(const springai::AIFloat3& groupPos, int frame);
	virtual ~CRegroup();

	virtual bool Update(ISquadTask* task, int frame) override;
	virtual CEnemyInfo* GetTarget(CCircuitAI* circuit) const override { return nullptr; }
	virtual const springai::AIFloat3& GetGoalPos() const override { return groupPos; }

private:
	void RemoveStuckUnits(ISquadTask* task, float groupRange) const;

	springai::AIFloat3 groupPos;
	int startFrame;
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_REGROUP_H_

/*
 * Disengagement.h
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_DISENGAGEMENT_H_
#define SRC_CIRCUIT_TASK_FIGHTER_DISENGAGEMENT_H_

#include "task/fighter/SquadInterruption.h"

namespace circuit {

// Moves the squad to a safe position without attacking.
class CDisengagement final: public ISquadInterruption {
public:
	CDisengagement(const springai::AIFloat3& safePos, float arriveRange);
	virtual ~CDisengagement();

	virtual bool Update(ISquadTask* task, int frame) override;
	virtual CEnemyInfo* GetTarget(CCircuitAI* circuit) const override { return nullptr; }
	virtual const springai::AIFloat3& GetGoalPos() const override { return safePos; }

private:
	springai::AIFloat3 safePos;
	float arriveRange;
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_DISENGAGEMENT_H_

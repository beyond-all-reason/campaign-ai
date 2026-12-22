/*
 * Retaliation.h
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_RETALIATION_H_
#define SRC_CIRCUIT_TASK_FIGHTER_RETALIATION_H_

#include "task/fighter/SquadInterruption.h"
#include "unit/CoreUnit.h"

#include <set>

namespace circuit {

// Attacks an enemy that damaged the squad, within a radius of the first hit, always one attacker at a time.
class CRetaliation final: public ISquadInterruption {
public:
	CRetaliation(const springai::AIFloat3& origin, float radius, bool isReturnAfter,
				 ICoreUnit::Id attackerId, int frame);
	virtual ~CRetaliation();

	virtual bool Update(ISquadTask* task, int frame) override;
	virtual CEnemyInfo* GetTarget(CCircuitAI* circuit) const override;
	virtual const springai::AIFloat3& GetGoalPos() const override { return origin; }

	// A squad member was hit by a known attacker.
	void OnHit(CEnemyInfo* attacker, int frame);

private:
	bool IsAttackerInRadius(CEnemyInfo* enemy) const;
	bool UpdateAttacker(CCircuitAI* circuit, const springai::AIFloat3& leaderPos);

	springai::AIFloat3 origin;
	float radius;
	bool isReturning;
	bool isReturnAfter;  // continues the interrupt so the task's fallback does not take over
	ICoreUnit::Id attackerId;
	std::set<ICoreUnit::Id> recordedAttackerIds;
	int lastHitFrame;
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_RETALIATION_H_

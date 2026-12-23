/*
 * SquadInterruption.h
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_SQUADINTERRUPTION_H_
#define SRC_CIRCUIT_TASK_FIGHTER_SQUADINTERRUPTION_H_

#include "AIFloat3.h"

namespace circuit {

class CCircuitAI;
class CEnemyInfo;
class ISquadTask;

// Takes over a squad's goal for a while without changing its task.
// Interruptions never interrupt one another.
class ISquadInterruption {
public:
	enum class Kind: char {REGROUP, RETALIATION, DISENGAGEMENT};

protected:
	ISquadInterruption(Kind kind);
public:
	virtual ~ISquadInterruption();

	Kind GetKind() const { return kind; }

	// Checks the goal and limits on the squad's target updates.
	// Returns false once the interruption completes or expires.
	virtual bool Update(ISquadTask* task, int frame) = 0;
	// An enemy e.g. to attack, or nullptr when the goal is a position.
	virtual CEnemyInfo* GetTarget(CCircuitAI* circuit) const = 0;
	// The goal position or return position e.g. with no enemy to attack.
	virtual const springai::AIFloat3& GetGoalPos() const = 0;

private:
	Kind kind;
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_SQUADINTERRUPTION_H_

/*
 * ExternalTask.h
 *
 *  Created on: Feb 3, 2015
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_EXTERNALTASK_H_
#define SRC_CIRCUIT_TASK_EXTERNALTASK_H_

#include "task/UnitTask.h"

namespace circuit {

class CExternalTask final: public IUnitTask {
public:
	CExternalTask(ITaskModule* mgr);
	virtual ~CExternalTask();

	virtual void Start(CCircuitUnit* unit) override;
	virtual void Update() override;

	virtual void OnUnitIdle(CCircuitUnit* unit) override;
	virtual void OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker) override;
	virtual void OnUnitDestroyed(CCircuitUnit* unit, CEnemyInfo* attacker) override;
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_EXTERNALTASK_H_

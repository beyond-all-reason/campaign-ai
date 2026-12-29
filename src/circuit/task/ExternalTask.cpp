/*
 * ExternalTask.cpp
 *
 *  Created on: Feb 3, 2015
 *      Author: rlcevg
 */

#include "task/ExternalTask.h"
#include "unit/CircuitUnit.h"
#include "util/Utils.h"

namespace circuit {

CExternalTask::CExternalTask(ITaskModule* mgr)
		: IUnitTask(mgr, Priority::HIGH, Type::EXTERNAL, -1)
{
}

CExternalTask::~CExternalTask()
{
}

void CExternalTask::Start(CCircuitUnit* unit)
{
}

void CExternalTask::Update()
{
}

void CExternalTask::OnUnitIdle(CCircuitUnit* unit)
{
}

void CExternalTask::OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker)
{
}

void CExternalTask::OnUnitDestroyed(CCircuitUnit* unit, CEnemyInfo* attacker)
{
	RemoveAssignee(unit);
}

} // namespace circuit

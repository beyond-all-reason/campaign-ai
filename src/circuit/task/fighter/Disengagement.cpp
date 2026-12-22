/*
 * Disengagement.cpp
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#include "task/fighter/Disengagement.h"
#include "task/fighter/SquadTask.h"
#include "unit/CircuitUnit.h"
#include "util/Utils.h"

namespace circuit {

using namespace springai;

CDisengagement::CDisengagement(const AIFloat3& safePos, float arriveRange)
		: ISquadInterruption(Kind::DISENGAGEMENT)
		, safePos(safePos)
		, arriveRange(arriveRange)
{
}

CDisengagement::~CDisengagement()
{
}

bool CDisengagement::Update(ISquadTask* task, int frame)
{
	CCircuitUnit* leader = task->GetLeader();
	return (leader != nullptr) && !geom::is_in_range(safePos, leader->GetPos(frame), arriveRange);
}

} // namespace circuit

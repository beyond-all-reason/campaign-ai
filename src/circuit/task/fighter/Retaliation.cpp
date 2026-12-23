/*
 * Retaliation.cpp
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#include "task/fighter/Retaliation.h"
#include "task/fighter/SquadTask.h"
#include "module/MilitaryManager.h"
#include "unit/enemy/EnemyUnit.h"
#include "unit/CircuitUnit.h"
#include "CircuitAI.h"
#include "util/Utils.h"

namespace circuit {

using namespace springai;

CRetaliation::CRetaliation(const AIFloat3& origin, float radius, bool isReturnAfter,
						   ICoreUnit::Id attackerId, int frame)
		: ISquadInterruption(Kind::RETALIATION)
		, origin(origin)
		, radius(radius)
		, isReturning(false)
		, isReturnAfter(isReturnAfter)
		, attackerId(attackerId)
		, lastHitFrame(frame)
{
}

CRetaliation::~CRetaliation()
{
}

bool CRetaliation::Update(ISquadTask* task, int frame)
{
	CCircuitUnit* leader = task->GetLeader();
	if (leader == nullptr) {
		return false;
	}

	CCircuitAI* circuit = task->GetManager()->GetCircuit();
	CMilitaryManager* militaryMgr = circuit->GetMilitaryManager();
	const AIFloat3& leaderPos = leader->GetPos(frame);
	if (isReturning) {
		return !geom::is_in_range(leaderPos, origin, militaryMgr->GetRetaliationReturnRange());
	}

	const bool endRetaliation = (frame - lastHitFrame > militaryMgr->GetRetaliationChaseFrames())
		|| !geom::is_in_range(leaderPos, origin, radius)
		|| !UpdateAttacker(circuit, leaderPos);
	if (!endRetaliation) {
		return true;
	}

	isReturning = isReturnAfter;
	return isReturning;
}

CEnemyInfo* CRetaliation::GetTarget(CCircuitAI* circuit) const
{
	return isReturning ? nullptr : circuit->GetEnemyInfo(attackerId);
}

void CRetaliation::OnHit(CEnemyInfo* attacker, int frame)
{
	if (!IsAttackerInRadius(attacker)) {
		return;
	}

	lastHitFrame = frame;
	const ICoreUnit::Id id = attacker->GetId();
	if (isReturning) {
		isReturning = false;
		attackerId = id;
	} else if (id != attackerId) {
		recordedAttackerIds.insert(id);
	}
}

bool CRetaliation::IsAttackerInRadius(CEnemyInfo* enemy) const
{
	// provides leashing, check using a radius around the interrupt origin:
	return !enemy->IsHidden() && geom::is_in_range(enemy->GetPos(), origin, radius);
}

bool CRetaliation::UpdateAttacker(CCircuitAI* circuit, const AIFloat3& leaderPos)
{
	CEnemyInfo* attacker = circuit->GetEnemyInfo(attackerId);
	if ((attacker != nullptr) && IsAttackerInRadius(attacker)) {
		return true;
	}

	CEnemyInfo* nearest = nullptr;
	float bestSqDist = std::numeric_limits<float>::max();
	for (auto it = recordedAttackerIds.begin(); it != recordedAttackerIds.end();) {
		CEnemyInfo* enemy = circuit->GetEnemyInfo(*it);
		if (enemy == nullptr) {  // dead
			it = recordedAttackerIds.erase(it);
			continue;
		}
		const float sqDist = leaderPos.SqDistance2D(enemy->GetPos());
		if (IsAttackerInRadius(enemy) && (sqDist < bestSqDist)) {
			bestSqDist = sqDist;
			nearest = enemy;
		}
		++it;
	}
	if (nearest == nullptr) {
		return false;
	}

	attackerId = nearest->GetId();
	recordedAttackerIds.erase(attackerId);
	return true;
}

} // namespace circuit

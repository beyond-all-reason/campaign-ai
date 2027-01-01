/*
 * FighterTask.h
 *
 *  Created on: Aug 31, 2015
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_FIGHTERTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_FIGHTERTASK_H_

#include "task/UnitTask.h"
#include "unit/CoreUnit.h"
#include "util/Defines.h"

namespace circuit {

#define RANGE_MOD	0.8f

class CEnemyInfo;
class CCircuitDef;
class CMap;

class IFighterTask: public IUnitTask {
public:
	friend class CInitScript;

	enum class FightType: char {RALLY = 0, GUARD, PATROL, DEFEND, SCOUT, RAID, ATTACK, BOMB, MELEE, ARTY, AA, AH, SUPPORT, SUPER, _SIZE_};
	using FT = std::underlying_type<FightType>::type;

protected:
	IFighterTask(ITaskModule* mgr, FightType type, float powerMod, int timeout = 0);
public:
	virtual ~IFighterTask();

	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void Update() override;

	virtual void OnUnitIdle(CCircuitUnit* unit) override;
	virtual void OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker) override;
	virtual void OnUnitDestroyed(CCircuitUnit* unit, CEnemyInfo* attacker) override;

	FightType GetFightType() const { return fightType; }
	bool IsScripted() const { return isScripted; }
	const springai::AIFloat3& GetPosition() const { return position; }

	// Script API
	const springai::AIFloat3& GetTargetPos() const { return targetPos; }
	virtual void SetTargetPos(const springai::AIFloat3& pos) { targetPos = pos; }

	float GetAttackPower() const { return attackPower; }
	CEnemyInfo* GetTarget() const { return target; }
	void ClearTarget() { target = nullptr; }  // Only for ~CEnemyUnit

	const std::set<CCircuitUnit*>& GetShields() const { return shields; }

	virtual CCircuitUnit* GetLeader() const {
		return units.empty() ? nullptr : *units.begin();
	}

	int GetZoneId() const { return zoneId; }
	void SetZoneId(int regionId) { zoneId = regionId; }

protected:
	void SetTarget(CEnemyInfo* enemy);
	void Attack(CCircuitUnit* unit, const int frame);
	bool CanAttackTarget(CCircuitDef* cdef, CEnemyInfo* enemy, CMap* map, float weaponRange, int canTargetCat) const;

	FightType fightType;
	springai::AIFloat3 position;  // attack/scout position

	float attackPower;
	float powerMod;

	std::set<CCircuitUnit*> cowards;
	std::set<CCircuitUnit*> shields;

	static F3Vec urgentPositions;  // NOTE: micro-opt
	static F3Vec enemyPositions;  // NOTE: micro-opt

	int attackFrame;

	int zoneId = 0;  // trigger region

	// Script API
	float attackRange = -1.f;  // direct attack range; -1: default calculation
	float retreat = -1.f;  // -1: default; 0: disabled; >0.f: unit's HP percent
	float groupRange = -1.f;  // re-group stretch limit; -1: default calculated range
	float leashRange = -1.f;  // retaliation limit from the position when first hit; -1: default calculation
	float baseDefRange = -1.f;  // defended range around base; -1: default CMilitaryManager's range
	bool isScripted = false;
	bool isMergeAllowed = true;
	bool isRegroupAllowed = true;
	bool isRetaliateAllowed = true;
	bool isSameSpeed = false;
	springai::AIFloat3 targetPos;
	ICoreUnit::Id vipTargetId = -1;
	float goalRange = -1.f; // Pathing: acceptable end distance to goal position
	float ignoreThreat = 0.f;  // Pathing: ignore threat up to this level ~ minThreat
	float avoidThreat = std::numeric_limits<float>::max();  // Pathing: avoid threat starting from this level ~ maxThreat
	bool isEndPosOnly = false;  // Pathing: use only end position

private:  // NOTE: Never assign directly, use SetTarget() to avoid access to a dead target
	CEnemyInfo* target;

#ifdef DEBUG_VIS
public:
	virtual void Log() override;
#endif
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_FIGHTERTASK_H_

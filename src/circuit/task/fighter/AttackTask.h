/*
 * AttackTask.h
 *
 *  Created on: Jan 28, 2015
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_TASK_FIGHTER_ATTACKTASK_H_
#define SRC_CIRCUIT_TASK_FIGHTER_ATTACKTASK_H_

#include "task/fighter/SquadTask.h"

namespace circuit {

// Attacks the way its fight type's role does: ATTACK, BOMB, AA, or ARTY.
class CAttackTask final: public ISquadTask {
public:
	CAttackTask(ITaskModule* mgr, FightType type, float minPower, float powerMod);
	virtual ~CAttackTask();

	virtual bool CanAssignTo(CCircuitUnit* unit) const override;
	virtual void AssignTo(CCircuitUnit* unit) override;
	virtual void RemoveAssignee(CCircuitUnit* unit) override;

	virtual void Start(CCircuitUnit* unit) override;
	virtual void Update() override;

	virtual void OnUnitIdle(CCircuitUnit* unit) override;
	virtual void OnUnitDamaged(CCircuitUnit* unit, CEnemyInfo* attacker) override;

	virtual CCircuitUnit* GetLeader() const override;

private:
	// Attack role and the squad steps the roles share, in AttackTask.cpp:
	bool CanAssignToAttack(CCircuitUnit* unit) const;
	bool IsNearLeader(CCircuitUnit* unit) const;
	virtual bool IsUpdateDue(int frame) const override;
	virtual void UpdateTask() override;
	virtual void ResumePath() override;
	void UpdateAttack();
	virtual springai::AIFloat3 GetRetaliationOrigin() const override;
	virtual bool PursueTarget(CEnemyInfo* enemy, const springai::AIFloat3& pos) override;
	void OnSquadIdle(CCircuitUnit* unit);
	void OnAttackAssigned(CCircuitUnit* unit);
	void OnAttackRemoved();
	void FindAttackTarget();
	void FindAttackTargetScripted();
	void ApplyAttackTargetPath(const CQueryPathSingle* query);
	void FallbackFrontPos();
	void ApplyFrontPos(const CQueryPathMulti* query);
	void FallbackBasePos();
	void ApplyBasePos(const CQueryPathSingle* query);
	void FallbackAttack();

	// Bomber role, in BombTask.inl:
	bool CanAssignToBomber(CCircuitUnit* unit) const;
	void UpdateBomber();
	void OnBomberDamaged(CCircuitUnit* unit, CEnemyInfo* attacker);
	void FindBomberTarget();
	void ApplyBomberTargetPath(const CQueryPathSingle* query);
	void FallbackBomber();

	// Anti-air role, in AntiAirTask.inl:
	bool CanAssignToAntiAir(CCircuitUnit* unit) const;
	virtual bool UpdateDisengagement() override;
	void UpdateAntiAir();
	void OnAntiAirIdle(CCircuitUnit* unit);
	void OnAntiAirDamaged(CCircuitUnit* unit, CEnemyInfo* attacker);
	NSMicroPather::HitFunc GetAntiAirHitTest() const;
	void FindAntiAirTarget();
	void FallbackAntiAirDisengage();
	void ApplyAntiAirDisengagePath(const CQueryPathSingle* query);
	void ApplyAntiAirTargetPath(const CQueryPathSingle* query);
	void FallbackAntiAirSafePos();
	void ApplyAntiAirSafePos(const CQueryPathMulti* query);
	void FallbackAntiAirCommPos();
	void FallbackAntiAir();
	void ApplyAntiAirDamagedPath(const CQueryPathMulti* query);

	// Artillery role, in ArtilleryTask.inl; each unit acts alone:
	bool CanAssignToArtillery(CCircuitUnit* unit) const;
	void OnArtilleryAssigned(CCircuitUnit* unit);
	void OnArtilleryRemoved(CCircuitUnit* unit);
	void UpdateArtillery();
	void ExecuteArtillery(CCircuitUnit* unit);
	void OnArtilleryIdle(CCircuitUnit* unit);
	CEnemyInfo* FindArtilleryTarget(CCircuitUnit* unit, const springai::AIFloat3& pos);
	void ApplyArtilleryTargetPath(const CQueryPathMulti* query);
	void FallbackArtillerySafePos(CCircuitUnit* unit);
	void ApplyArtillerySafePos(const CQueryPathMulti* query);
	void FallbackArtillery(CCircuitUnit* unit, bool proceed);

	float minPower;
	springai::AIFloat3 safePos;  // goal of the anti-air disengagement
};

} // namespace circuit

#endif // SRC_CIRCUIT_TASK_FIGHTER_ATTACKTASK_H_

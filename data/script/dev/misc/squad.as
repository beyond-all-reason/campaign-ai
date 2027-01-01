#include "../../task.as"
#include "../../unit.as"
#include "../../lua_msg.as"
#include "lua_msg_manager.as"


namespace Squad {

// Must match the Lua definitions
enum ESquadParam {
	POSITION     = 1,
	GATHER_RANGE = 2,
	ATTACK_RANGE = 3,
	REBUILD      = 4,
	RETREAT      = 5,
	PRIO_TARGET  = 6,
	REPEAT_DELAY = 7,
	GROUP_RANGE  = 8,
	SAME_SPEED   = 9,
	RETALIATE    = 10,
	LEASH_RANGE  = 11,
}

enum ESquadTask {
	DEFEND    = 1,
	SCOUT     = 2,
	RAID      = 3,
	ATTACK    = 4,
}

enum ESquadPath {
	GOAL_RANGE    = 1,
	IGNORE_THREAT = 2,
	AVOID_THREAT  = 3,
	USE_END_POS   = 4,
}

// Local enums
enum ESquadState {
	CREATED,    // no composition or units yet
	GATHERING,
	FINISHED,
	DELAYED,    // waits to regather
}

enum ERecruitState {
	NEEDED,
	RECRUITING,  // has a CRecruitTask, maybe no factory yet
	BUILT,       // not assigned yet
	ASSIGNED,
	REMOVED,     // doesn't count toward the squad
}

const int TASK_NO_TAG = 0;
const int TASK_SQUAD_TAG = 42;

// NOTE: CDefendTask stops its leader within SQUARE_SIZE * 32 of the task position, or up to two path squares short
const float RETREAT_ARRIVE_RANGE = SQUARE_SIZE * 64.f;


class Squad {
	Squad(Request@ p_req) {
		id = p_req.squadId;
		@req = p_req;
	}

	private void ChangeTask(SFightTask& in data) {
		mgr.EndRetreat(this);
		mgr.ClearTaskToSquad(task.id);
		IUnitTask@ newTask = aiMilitaryMgr.Enqueue(data);
		newTask.tag = TASK_SQUAD_TAG;
		task.ReplaceBy(newTask);
		task.Abort();
		@task = newTask;

		IFighterTask@ fighterTask = cast<IFighterTask>(newTask);
		fighterTask.isScripted = true;
		fighterTask.isMergeAllowed = false;
		fighterTask.isRegroupAllowed = true;
		fighterTask.SetTargetPos(req.pos);
		fighterTask.attackRange = req.attackRange;
		fighterTask.retreat = req.retreat;
		fighterTask.groupRange = req.groupRange;
		fighterTask.isSameSpeed = req.isSameSpeed;
		fighterTask.isRetaliateAllowed = req.isRetaliateAllowed;
		fighterTask.leashRange = req.leashRange;
		mgr.SetTaskToSquad(task.id, this);
	}

	// A squad whose units all have the bomber, anti-air, artillery, or support role attacks as that role does.
	private Task::FightType GetAttackFightType() {
		array<CCircuitUnit@>@ units = task.GetUnits();
		if (units.length() == 0)
			return Task::FightType::ATTACK;

		Type role = ai.GetBindedRole(units[0].circuitDef.GetMainRole());
		for (uint i = 1; i < units.length(); ++i) {
			if (ai.GetBindedRole(units[i].circuitDef.GetMainRole()) != role)
				return Task::FightType::ATTACK;
		}

		if (role == RT::BOMBER)
			return Task::FightType::BOMB;
		if (role == RT::AA)
			return Task::FightType::AA;
		if (role == RT::ARTY)
			return Task::FightType::ARTY;
		if (role == RT::SUPPORT)
			return Task::FightType::SUPPORT;
		return Task::FightType::ATTACK;
	}

	void SetTask(int type) {
		switch (type) {
		case ESquadTask::DEFEND: {
			ChangeTask(TaskF::Defend(Task::FightType::ATTACK, MAX_POWER));
		} break;
		case ESquadTask::SCOUT: {
			ChangeTask(TaskF::Common(Task::FightType::SCOUT));
		} break;
		case ESquadTask::RAID: {
			ChangeTask(TaskF::Common(Task::FightType::RAID));
		} break;
		case ESquadTask::ATTACK: {
			ChangeTask(TaskF::Common(GetAttackFightType()));
		} break;
		default: break;
		}
	}

	void SetInitialTask() {
		mgr.ClearTaskToSquad(task.id);
		IUnitTask@ newTask = req.InitialTask();
		task.ReplaceBy(newTask);
		task.Abort();
		@task = newTask;
		mgr.SetTaskToSquad(task.id, this);
	}

	void SetEscort(Id vipId) {
		ChangeTask(TaskF::Guard(vipId));
	}

	void SetRoute(const array<AIFloat3>& in waypoints) {
		if (task.GetType() != Task::Type::FIGHTER)
			return;
		if (cast<IFighterTask>(task).GetFightType() != Task::FightType::PATROL)
			ChangeTask(TaskF::Common(Task::FightType::PATROL));
		cast<CPatrolTask>(task).SetRoute(waypoints);
	}

	void SetPatrol(const array<AIFloat3>& in waypoints) {
		if (task.GetType() != Task::Type::FIGHTER)
			return;
		if (cast<IFighterTask>(task).GetFightType() != Task::FightType::PATROL)
			ChangeTask(TaskF::Common(Task::FightType::PATROL));
		cast<CPatrolTask>(task).SetPatrol(waypoints);
	}

	// The whole squad pulls back to the base: no targets on the way, no unit leaves it on low health.
	void Retreat() {
		ChangeTask(TaskF::Defend(Task::FightType::ATTACK, MAX_POWER));
		IFighterTask@ fighterTask = cast<IFighterTask>(task);
		fighterTask.SetTargetPos(aiSetupMgr.basePos);
		fighterTask.attackRange = 0.f;
		fighterTask.baseDefRange = 0.f;
		fighterTask.retreat = 0.f;
		fighterTask.isRetaliateAllowed = false;
	}

	void SetPosition(const AIFloat3& in pos) {
		if (task.GetType() == Task::Type::FIGHTER && !mgr.IsRetreating(this))
			cast<IFighterTask>(task).SetTargetPos(pos);
	}

	void SetAttackRange(float range) {
		if (task.GetType() == Task::Type::FIGHTER && !mgr.IsRetreating(this))
			cast<IFighterTask>(task).attackRange = range;
	}

	void SetRetreat(float value) {
		if (task.GetType() == Task::Type::FIGHTER && !mgr.IsRetreating(this))
			cast<IFighterTask>(task).retreat = value;
	}

	void SetPriorityTarget(Id enemyId) {
		if (task.GetType() == Task::Type::FIGHTER && state == ESquadState::FINISHED && !mgr.IsRetreating(this))
			cast<IFighterTask>(task).vipTargetId = enemyId;
	}

	void SetGroupRange(float range) {
		if (task.GetType() == Task::Type::FIGHTER)
			cast<IFighterTask>(task).groupRange = range;
	}

	void SetIsSameSpeed(bool value) {
		if (task.GetType() == Task::Type::FIGHTER)
			cast<IFighterTask>(task).isSameSpeed = value;
	}

	void SetIsRetaliateAllowed(bool value) {
		req.isRetaliateAllowed = value;
		if (task.GetType() == Task::Type::FIGHTER && !mgr.IsRetreating(this))
			cast<IFighterTask>(task).isRetaliateAllowed = value;
	}

	void SetLeashRange(float range) {
		req.leashRange = range;
		if (task.GetType() == Task::Type::FIGHTER)
			cast<IFighterTask>(task).leashRange = range;
	}

	void ApplyPathingParams() {
		if (task.GetType() != Task::Type::FIGHTER)
			return;
		IFighterTask@ taskF = cast<IFighterTask>(task);
		taskF.goalRange = pathParams.goalRange;
		taskF.ignoreThreat = pathParams.ignoreThreat;
		taskF.avoidThreat = pathParams.avoidThreat;
		taskF.isEndPosOnly = pathParams.useEndPos;
	}

	Id id;
	Request@ req;
	IUnitTask@ task = null;  // military IFighterTask
	ESquadState state = ESquadState::CREATED;
	Pathing pathParams;

	// Received while the squad has no task; applied when one is created
	array<string> deferredParams;  // "<ESquadParam>=<values>" pairs
	bool isPathingDeferred = false;
	Id deferredEscortId = -1;
	array<string> deferredRoute;  // patrol waypoints
	bool deferredIsLoop = true;

	int repeatFrame = -1;  // when a DELAYED squad regathers
}


class Request {
	Request(Id p_id) {
		squadId = p_id;
		pos = AiTerrainCenter();
	}

	void ClearForRepeat() {
		for (uint i = 0; i < recruits.length(); ++i) {
			recruits[i].state = ERecruitState::NEEDED;
			recruits[i].AbortRecruitTask();
		}
	}

	// A unit in production is built to the end, but does not join the squad
	void ClearForFinish() {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state == ERecruitState::ASSIGNED)
				continue;
			recruits[i].state = ERecruitState::REMOVED;
			recruits[i].AbortUnstartedRecruitTask();
		}
	}

	void ClearForCompose() {
		ClearForRepeat();
		recruits.resize(0);
	}

	void ClearForNewTask() {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state == ERecruitState::ASSIGNED)
				recruits[i].state = ERecruitState::BUILT;
		}
	}

	bool IsGathering() const {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state != ERecruitState::ASSIGNED && recruits[i].state != ERecruitState::REMOVED)
				return true;
		}
		return false;
	}

	Recruit@ GetNextRecruit(ERecruitState state, Id defId) {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state == state && recruits[i].defId == defId)
				return recruits[i];
		}
		return null;
	}

	Recruit@ GetRecruitByUnitId(ERecruitState state, Id unitId) {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state == state && recruits[i].unitId == unitId)
				return recruits[i];
		}
		return null;
	}

	Recruit@ GetRecruitByTaskId(Id recruitTaskId) {
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].recruitTaskId == recruitTaskId)
				return recruits[i];
		}
		return null;
	}

	IUnitTask@ InitialTask() {
		IUnitTask@ task = aiMilitaryMgr.Enqueue(TaskF::Defend(Task::FightType::ATTACK, MAX_POWER));  // NOTE: ignore power
		task.tag = TASK_SQUAD_TAG;
		CDefendTask@ defendTask = cast<CDefendTask>(task);
		defendTask.isScripted = true;
		defendTask.isMergeAllowed = false;
		defendTask.isRegroupAllowed = false;
		defendTask.SetTargetPos(this.pos);
		defendTask.vipTargetId = -1;
		defendTask.attackRange = this.attackRange;
		defendTask.retreat = this.retreat;
		defendTask.groupRange = this.groupRange;
		defendTask.isSameSpeed = this.isSameSpeed;
		defendTask.isRetaliateAllowed = this.isRetaliateAllowed;
		defendTask.leashRange = this.leashRange;
		return task;
	}

	Id squadId;

	array<Recruit@> recruits;  // one for each unit of the composition
	AIFloat3 pos;
	Id vipTargetId = -1;
	float gatherRange = 64.f;  // Request assemble range
	float attackRange = -1.f;  // -1: default calculated
	float retreat = 0.f;
	float groupRange = -1.f;  // -1: default calculated
	bool isSameSpeed = true;
	bool isRetaliateAllowed = false;
	float leashRange = -1.f;  // -1: default calculated

	bool isRepeat = false;  // re-create on squad killed
	int repeatDelay = 0;
	int repeatDelayVariance = 0;
}


class Recruit {
	Recruit(Id p_defId) {
		defId = p_defId;
	}

	void Assign(Id paramUnitID) {
		state = ERecruitState::ASSIGNED;
		unitId = paramUnitID;
		AbortUnstartedRecruitTask();
	}

	private IUnitTask@ ReleaseRecruitTask() {
		if (recruitTaskId == -1)
			return null;

		IUnitTask@ task = aiFactoryMgr.GetTaskById(recruitTaskId);
		recruitTaskId = -1;  // BuildOrderCanceled ignores the task from here on
		return task;
	}

	void AbortRecruitTask() {
		IUnitTask@ task = ReleaseRecruitTask();
		if (task !is null)
			task.Abort();
	}

	void AbortUnstartedRecruitTask() {
		IUnitTask@ task = ReleaseRecruitTask();
		if (task !is null && cast<IBuilderTask>(task).target is null)
			task.Abort();
	}

	Id defId;
	ERecruitState state = ERecruitState::NEEDED;
	Id recruitTaskId = -1;
	Id unitId = -1;
}


class Pathing {
	float goalRange = -1.f;
	float ignoreThreat = 0.f;
	float avoidThreat = MAX_POWER;
	bool useEndPos = false;
}


class Manager {
	private void ParseRequestParams(const array<string>& in params, Request@ req) {
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<ESquadParam>=<values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {
			case ESquadParam::POSITION: {  // "<posX>,<posZ>"
				const array<string>@ posStr = kv[1].split(LuaMsg::SEP_SUBPARAM);
				req.pos.x = parseFloat(posStr[0]);
				req.pos.z = parseFloat(posStr[1]);
			} break;
			case ESquadParam::GATHER_RANGE: {
				req.gatherRange = parseFloat(kv[1]);
			} break;
			case ESquadParam::ATTACK_RANGE: {
				req.attackRange = parseFloat(kv[1]);
			} break;
			case ESquadParam::REBUILD: {
				req.isRepeat = LuaMsg::ToBool(kv[1]);
			} break;
			case ESquadParam::RETREAT: {
				req.retreat = parseFloat(kv[1]);
			} break;
			case ESquadParam::PRIO_TARGET: {
				req.vipTargetId = parseInt(kv[1]);
			} break;
			case ESquadParam::REPEAT_DELAY: {  // "<seconds>,<variance>"
				const array<string>@ delayStr = kv[1].split(LuaMsg::SEP_SUBPARAM);
				req.repeatDelay = int(parseFloat(delayStr[0]) * SECOND);
				req.repeatDelayVariance = int(parseFloat(delayStr[1]) * SECOND);
			} break;
			case ESquadParam::GROUP_RANGE: {
				req.groupRange = parseFloat(kv[1]);
			} break;
			case ESquadParam::SAME_SPEED: {
				req.isSameSpeed = LuaMsg::ToBool(kv[1]);
			} break;
			case ESquadParam::RETALIATE: {
				req.isRetaliateAllowed = LuaMsg::ToBool(kv[1]);
			} break;
			case ESquadParam::LEASH_RANGE: {
				req.leashRange = parseFloat(kv[1]);
			} break;
			default: break;
			}
		}
	}

	// Invoked by LuaMsg::Manager::SelectSquadId
	void SelectSquad(Id squadId) {
		bool success;
		Squad@ squad = squads.find(squadId, success);
		if (success)
			@selSquad = squad;
		else
			@selSquad = null;
	}

	// Invoked by LuaMsg::Manager::SelectSquadRequestId
	void SelectSquadRequest(Id squadId) {
		SelectSquad(squadId);
		if (selSquad !is null)
			return;

		bool success;
		@selSquad = pendingSquads.find(squadId, success);
		if (!success) {
			Request req(squadId);
			@selSquad = Squad(req);
			pendingSquads.insert(squadId, selSquad);
		}
	}

	private bool HasFactoryInRange(const Request@ req, const CCircuitDef@ cdef) {
		array<CCircuitUnit@>@ structures = ai.GetUnits(false);
		for (uint i = 0; i < structures.length(); ++i) {
			if (structures[i].circuitDef.CanBuild(cdef.id)
				&& structures[i].task.GetType() != Task::Type::EXTERNAL  // does not act on a new build order
				&& structures[i].GetPos(ai.frame).IsInRange(req.pos, req.gatherRange))
			{
				return true;
			}
		}
		return false;
	}

	// Check for an existing unit. Place build-order if not found.
	private void PlaceOrder(Squad@ squad, Recruit@ recruit, bool isFactoryRequired) {
		Request@ req = squad.req;
		CCircuitDef@ cdef = ai.GetCircuitDef(recruit.defId);
		CCircuitUnit@ freeUnit = ai.GetUnitInRange(req.pos, req.gatherRange,
				cdef.id, Task::Type::FIGHTER, TASK_NO_TAG);
		if (freeUnit !is null) {
			UpdateSquadTask(squad);
			recruit.Assign(freeUnit.id);
			aiMilitaryMgr.AssignTask(freeUnit, squad.task);
			return;
		}

		if (isFactoryRequired && !(cdef.IsAvailable(ai.frame) && HasFactoryInRange(req, cdef))) {
			recruit.state = ERecruitState::REMOVED;
			return;
		}

		IUnitTask@ task = aiFactoryMgr.Enqueue(TaskS::Recruit(Task::RecruitType::FIREPOWER, Task::Priority::NORMAL,
				cdef, req.pos, req.gatherRange));
		cast<CRecruitTask>(task).isSingleBuilder = true;
		recruit.state = ERecruitState::RECRUITING;
		recruit.recruitTaskId = task.id;
	}

	private void PlaceOrders(Squad@ squad, bool isFactoryRequired) {
		array<Recruit@>@ recruits = squad.req.recruits;
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state == ERecruitState::NEEDED)
				PlaceOrder(squad, recruits[i], isFactoryRequired);
		}
	}

	// Every decision about a gathering squad: what to order, when it is finished, when it can't gather at all
	private void UpdateGathering(Squad@ squad, bool isFactoryRequired) {
		array<Recruit@>@ recruits = squad.req.recruits;
		for (uint i = 0; i < recruits.length(); ++i) {
			if (recruits[i].state != ERecruitState::BUILT)
				continue;
			CCircuitUnit@ unit = ai.GetTeamUnit(recruits[i].unitId);
			if (unit is null)
				recruits[i].state = ERecruitState::NEEDED;
			else if (unit.task.GetType() == Task::Type::EXTERNAL)  // the AI does not control the unit
				recruits[i].state = ERecruitState::REMOVED;
		}
		PlaceOrders(squad, isFactoryRequired);

		if (squad.req.IsGathering())
			return;
		if (squad.task !is null)
			FinishSquad(squad);
		else if (!recruits.isEmpty())
			DisbandSquad(squad);
	}

	private bool IsIgnoreBuilder(const CCircuitDef@ cdef, Id squadId) {
		// NOTE: The builder manager takes these units, they never join a squad
		if (cdef.IsRoleAny(Unit::Role::BUILDER.mask) || cdef.IsRespRoleAny(Unit::Role::REZZER.mask)) {
			AiLog("Squad " + squadId + ": " + cdef.GetName() + " has a builder role and is left out");
			return true;
		}
		return false;
	}

	// Invoked by LuaMsg::Manager::SquadRequestCompose
	bool ComposeRequest(const array<string>& in params) {
		if (selSquad is null)
			return false;

		Request@ req = selSquad.req;
		if (selSquad.state == ESquadState::CREATED) {
			pendingSquads.erase(selSquad.id);
			requests.insertLast(req);
			squads.insert(selSquad.id, selSquad);
		}
		req.ClearForCompose();
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<unitDefId>=<amount>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			CCircuitDef@ cdef = ai.GetCircuitDef(parseInt(kv[0]));
			if (cdef is null || IsIgnoreBuilder(cdef, req.squadId))
				continue;
			int amount = parseInt(kv[1]);
			for (int j = 0; j < amount; ++j)
				req.recruits.insertLast(Recruit(cdef.id));
		}
		// NOTE: SQUAD_REQUEST_COMPOSE is a standalone message and can arrive multiple times at any time.
		//       The squad keeps its units, only the missing ones are ordered.
		if (selSquad.task !is null) {
			array<CCircuitUnit@>@ units = selSquad.task.GetUnits();
			for (uint i = 0; i < units.length(); ++i) {
				Recruit@ recruit = req.GetNextRecruit(ERecruitState::NEEDED, units[i].circuitDef.id);
				if (recruit !is null)
					recruit.Assign(units[i].id);
			}
			EndRetreat(selSquad);
		}
		if (selSquad.state != ESquadState::DELAYED) {  // RegatherSquad places the build-orders of a squad that waits
			selSquad.state = ESquadState::GATHERING;  // finishes again once it has the units
			UpdateGathering(selSquad, false);
		}
		return true;
	}

	private Request@ GetRequestToAssign(CCircuitUnit@ unit) {
		// NOTE: Actual assignment takes place in C++ after return from AiMakeTask
		for (uint i = 0; i < requests.length(); ++i) {
			Recruit@ recruit = requests[i].GetRecruitByUnitId(ERecruitState::BUILT, unit.id);
			if (recruit !is null) {
				recruit.Assign(unit.id);
				return requests[i];
			}
		}

		Id defId = unit.circuitDef.id;
		AIFloat3 unitPos = unit.GetPos(ai.frame);
		for (uint i = 0; i < requests.length(); ++i) {
			Request@ req = requests[i];
			if (!unitPos.IsInRange(req.pos, req.gatherRange))
				continue;
			Recruit@ recruit = req.GetNextRecruit(ERecruitState::RECRUITING, defId);
			if (recruit !is null) {
				recruit.Assign(unit.id);
				return req;
			}
		}
		return null;
	}

	private void UpdateSquadTask(Squad@ squad) {
		if (squad.task is null) {
			@squad.task = squad.req.InitialTask();
			@taskToSquad[squad.task.id] = squad;
			ApplyDeferredParams(squad);
		}
	}

	private void ApplyDeferredParams(Squad@ squad) {
		// TODO: deferred tasks first, then the params that apply to them?
		// TODO: or always in sequence so tasks sent w/ params get paired?
		if (squad.deferredEscortId != -1) {
			squad.SetEscort(squad.deferredEscortId);
			squad.deferredEscortId = -1;
		} else if (!squad.deferredRoute.isEmpty()) {
			const array<AIFloat3>@ waypoints = ParseWaypoints(squad.deferredRoute);
			squad.deferredIsLoop ? squad.SetPatrol(waypoints) : squad.SetRoute(waypoints);
			squad.deferredRoute.resize(0);
		}
		if (squad.deferredParams.length() > 0) {
			ParseSquadParam(squad.deferredParams, squad);
			squad.deferredParams.resize(0);
		}
		if (squad.isPathingDeferred) {
			squad.ApplyPathingParams();
			squad.isPathingDeferred = false;
		}
	}

	private void FinishSquad(Squad@ squad) {
		IFighterTask@ fighterTask = cast<IFighterTask>(squad.task);
		fighterTask.isRegroupAllowed = true;
		fighterTask.vipTargetId = squad.req.vipTargetId;
		squad.state = ESquadState::FINISHED;
		LuaMsg::mgr.SigSquadFinished(squad.req.squadId);
	}

	// Invoked by Military::AiMakeTask
	IUnitTask@ AssignToRequest(CCircuitUnit@ unit) {
		Request@ req = GetRequestToAssign(unit);
		if (req is null)
			return null;

		Squad@ squad = squads[req.squadId];
		UpdateSquadTask(squad);
		if (!req.IsGathering())
			FinishSquad(squad);

		return squad.task;
	}

	private void RemoveRequest(Request@ req, bool isRepeated) {
		int idx = requests.findByRef(req);
		if (idx < 0)
			return;

		req.ClearForRepeat();
		requests.removeAt(idx);

		LuaMsg::mgr.SigSquadDisbanded(req.squadId, isRepeated);
	}

	private void RemoveSquad(Squad@ squad) {
		squads.erase(squad.id);
		EndRetreat(squad);
		if (squad.task !is null) {
			taskToSquad.erase(squad.task.id);
			squad.task.Abort();
		}
	}

	private void DestroyRequest(Squad@ squad) {
		RemoveRequest(squad.req, false);
		RemoveSquad(squad);
	}

	// Invoked by LuaMsg::Manager::SquadRequestCancel
	bool DestroyRequestId(Id squadId) {
		bool success;
		Squad@ squad = squads.find(squadId, success);
		if (!success) {
			@squad = pendingSquads.find(squadId, success);
			if (!success)
				return false;
			pendingSquads.erase(squadId);
			if (selSquad is squad)
				@selSquad = null;
			return true; // NB: A pending squad ends without a signal.
		}

		DestroyRequest(squad);
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadFinish
	bool FinishSquadId(Id squadId) {
		bool success;
		Squad@ squad = squads.find(squadId, success);
		if (!success)
			return false;

		if (squad.state != ESquadState::GATHERING)
			return false;
		if (squad.task is null) {
			AiLog("Squad " + squadId + ": has no units yet and keeps gathering");
			return false;
		}

		squad.req.ClearForFinish();
		FinishSquad(squad);
		return true;
	}

	private int PickRepeatDelay(const Request@ req) {
		int minFrames = req.repeatDelay - req.repeatDelayVariance;
		int maxFrames = req.repeatDelay + req.repeatDelayVariance;
		return AiRandom(minFrames > 0 ? minFrames : 0, maxFrames > 0 ? maxFrames : 0);
	}

	private void RegatherSquad(Squad@ squad) {
		squad.state = ESquadState::GATHERING;
		requests.insertLast(squad.req);
		UpdateGathering(squad, false);
	}

	private void RepeatRequest(Squad@ squad) {
		Request@ req = squad.req;
		EndRetreat(squad);
		if (squad.task !is null) {
			taskToSquad.erase(squad.task.id);
			squad.task.Abort();
			@squad.task = null;
		}

		RemoveRequest(req, true);
		int delayFrames = PickRepeatDelay(req);
		if (delayFrames > 0) {
			squad.state = ESquadState::DELAYED;
			squad.repeatFrame = ai.frame + delayFrames;
		} else {
			RegatherSquad(squad);
		}
	}

	// Invoked by Main::AiUpdate
	void Update() {
		for (auto it = squads.begin(); it++;) {
			Squad@ squad = it.current_value();
			if (squad.state == ESquadState::DELAYED && squad.repeatFrame <= ai.frame)
				RegatherSquad(squad);
		}

		for (uint i = 0; i < requests.length();) {
			Request@ req = requests[i];
			Squad@ squad = squads[req.squadId];
			// NOTE: A new build-order waits for a factory. An order placed here replaces a lost one,
			//       and a mission must not wait on a factory that may never be rebuilt.
			if (squad.state == ESquadState::GATHERING)
				UpdateGathering(squad, true);
			if (i < requests.length() && requests[i] is req)  // the squad did not disband
				++i;
		}

		for (uint i = 0; i < retreatingSquads.length();) {
			Squad@ squad = retreatingSquads[i];
			const AIFloat3 basePos = aiSetupMgr.basePos;
			cast<IFighterTask>(squad.task).SetTargetPos(basePos);  // the base can move
			if (!IsAnyUnitInRange(squad, basePos, RETREAT_ARRIVE_RANGE)) {
				++i;
				continue;
			}
			EndRetreat(squad);
			LuaMsg::mgr.SigSquadRetreated(squad.id);
		}
	}

	private void DisbandSquad(Squad@ squad) {
		if (squad.req.isRepeat) {
			RepeatRequest(squad);
		} else {
			DestroyRequest(squad);
		}
	}

	// Invoked by LuaMsg::Manager::SquadDisband
	bool DisbandSquadId(Id squadId) {
		bool success;
		Squad@ squad = squads.find(squadId, success);
		if (!success)
			return false;

		if (squad.state != ESquadState::DELAYED)  // a squad was disbanded already if it is waiting
			DisbandSquad(squad);
		return true;
	}

	// Invoked by Factory::AiTaskRemoved done=false
	void BuildOrderCanceled(IUnitTask@ task) {
		for (uint i = 0; i < requests.length(); ++i) {
			Recruit@ recruit = requests[i].GetRecruitByTaskId(task.id);
			if (recruit is null)
				continue;

			// NOTE: A destroyed factory is still registered here, so the next Update decides; Not invoked on exit.
			recruit.recruitTaskId = -1;
			recruit.state = ERecruitState::NEEDED;
			return;
		}
	}

	// Invoked by Factory::AiTaskRemoved done=true
	void BuildOrderFinished(IUnitTask@ task) {
		for (uint i = 0; i < requests.length(); ++i) {
			Recruit@ recruit = requests[i].GetRecruitByTaskId(task.id);
			if (recruit is null)
				continue;

			recruit.recruitTaskId = -1;
			CCircuitUnit@ unit = cast<IBuilderTask>(task).target;
			recruit.state = (unit is null) ? ERecruitState::NEEDED : ERecruitState::BUILT;
			recruit.unitId = (unit is null) ? -1 : unit.id;
			return;
		}
	}

	// Invoked by Military::AiTaskRemoved done=false
	bool SquadTaskCanceled(IUnitTask@ task) {
		bool success;
		Squad@ squad = taskToSquad.find(task.id, success);
		if (!success)
			return false;

		if (squad.state == ESquadState::GATHERING) {  // the next unit gets a new task
			taskToSquad.erase(task.id);
			@squad.task = null;
			squad.req.ClearForNewTask();
		} else
			DisbandSquad(squad);
		return true;
	}

	// Invoked by Military::AiTaskRemoved done=true
	bool SquadTaskFinished(IUnitTask@ task) {
		bool success;
		Squad@ squad = taskToSquad.find(task.id, success);
		if (!success)
			return false;

		if (cast<IFighterTask>(task).GetFightType() == Task::FightType::GUARD) {
			// Guard target was destroyed
			squad.SetInitialTask();
		} else
			DisbandSquad(squad);
		return true;
	}

	// Invoked by Military::AiUnitRemoved
	bool SquadUnitDestroyed(CCircuitUnit@ unit) {
		bool success;
		Squad@ squad = taskToSquad.find(unit.task.id, success);
		if (!success)
			return false;

		// NOTE: Alternative is to create build-task
		Recruit@ recruit = squad.req.GetRecruitByUnitId(ERecruitState::ASSIGNED, unit.id);
		if (recruit !is null)
			recruit.state = ERecruitState::REMOVED;
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadRequestParams
	bool SetRequestParams(const array<string>& in params) {
		if (selSquad is null)
			return false;

		ParseRequestParams(params, selSquad.req);
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadRequestAssemble
	bool AssembleSquad(const array<string>& in params) {
		if (selSquad is null || selSquad.task !is null || params.isEmpty())  // assemble only new squads
			return false;

		Request@ req = selSquad.req;
		if (selSquad.state == ESquadState::CREATED) {
			pendingSquads.erase(selSquad.id);
			requests.insertLast(req);
			squads.insert(selSquad.id, selSquad);
		} else if (selSquad.state == ESquadState::DELAYED)
			requests.insertLast(req);
		selSquad.state = ESquadState::GATHERING;
		req.ClearForCompose();

		bool isFirstPass = true;
		// params contains "<UnitID1>;<UnitID2>;<UnitID3>"
		for (uint i = 0; i < params.length(); ++i) {
			Id unitId = parseInt(params[i]);
			CCircuitUnit@ unit = ai.GetTeamUnit(unitId);
			if (unit is null || IsIgnoreBuilder(unit.circuitDef, req.squadId))
				continue;

			Recruit recruit(unit.circuitDef.id);
			recruit.Assign(unitId);
			req.recruits.insertLast(recruit);

			UpdateSquadTask(selSquad);
			if (isFirstPass) {
				isFirstPass = false;
				req.pos = unit.GetPos(ai.frame);
				selSquad.SetPosition(req.pos);
			}
			aiMilitaryMgr.AssignTask(unit, selSquad.task);
		}

		if (selSquad.task is null) {  // wrong UnitID or they were destroyed
			DestroyRequest(selSquad);
			return false;
		}

		FinishSquad(selSquad);
		return true;
	}

	private void ParseSquadParam(const array<string>& in params, Squad@ squad) {
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<ESquadParam>=<values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {
			case ESquadParam::POSITION: {
				const array<string>@ posStr = kv[1].split(LuaMsg::SEP_SUBPARAM);
				AIFloat3 pos;
				pos.x = parseFloat(posStr[0]);
				pos.z = parseFloat(posStr[1]);
				squad.SetPosition(pos);
			} break;
			case ESquadParam::ATTACK_RANGE: {
				squad.SetAttackRange(parseFloat(kv[1]));
			} break;
			case ESquadParam::RETREAT: {
				squad.SetRetreat(parseFloat(kv[1]));
			} break;
			case ESquadParam::PRIO_TARGET: {
				squad.SetPriorityTarget(parseInt(kv[1]));
			} break;
			case ESquadParam::GROUP_RANGE: {
				squad.SetGroupRange(parseFloat(kv[1]));
			} break;
			case ESquadParam::SAME_SPEED: {
				squad.SetIsSameSpeed(LuaMsg::ToBool(kv[1]));
			} break;
			case ESquadParam::RETALIATE: {
				squad.SetIsRetaliateAllowed(LuaMsg::ToBool(kv[1]));
			} break;
			case ESquadParam::LEASH_RANGE: {
				squad.SetLeashRange(parseFloat(kv[1]));
			} break;
			default: break;
			}
		}
	}

	// Invoked by LuaMsg::Manager::SquadParams
	bool SetSquadParams(const array<string>& in params) {
		if (selSquad is null)
			return false;

		if (selSquad.task is null) {
			for (uint i = 0; i < params.length(); ++i)
				selSquad.deferredParams.insertLast(params[i]);
			return true;
		}

		ParseSquadParam(params, selSquad);
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadTask
	bool SetSquadTask(int type) {
		if (selSquad is null || selSquad.task is null)
			return false;

		selSquad.SetTask(type);
		return true;
	}

	private void ParseSquadPathParam(const array<string>& in params, Squad@ squad) {
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<ESquadPath>=<values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {
			case ESquadPath::GOAL_RANGE: {
				squad.pathParams.goalRange = parseFloat(kv[1]);
			} break;
			case ESquadPath::IGNORE_THREAT: {
				squad.pathParams.ignoreThreat = parseFloat(kv[1]);
			} break;
			case ESquadPath::AVOID_THREAT: {
				squad.pathParams.avoidThreat = parseFloat(kv[1]);
			} break;
			case ESquadPath::USE_END_POS: {
				squad.pathParams.useEndPos = LuaMsg::ToBool(kv[1]);
			}
			default: break;
			}
		}
		if (squad.task is null)
			squad.isPathingDeferred = true;
		else
			squad.ApplyPathingParams();
	}

	// Invoked by LuaMsg::Manager::SquadPathParams
	bool SetSquadPathParams(const array<string>& in params) {
		if (selSquad is null)
			return false;

		ParseSquadPathParam(params, selSquad);
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadEscort
	bool SetSquadEscort(const array<string>& in params) {
		if (selSquad is null)
			return false;

		Id vipId = parseInt(params[0]);
		if (selSquad.task is null) {
			selSquad.deferredEscortId = vipId;
			selSquad.deferredRoute.resize(0);
		} else {
			selSquad.SetEscort(vipId);
		}
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadRetreat
	bool RetreatSquadId(Id squadId) {
		bool success;
		Squad@ squad = squads.find(squadId, success);
		// NOTE: Not for a squad that is gathering, waiting to regather, or retreating already
		if (!success || squad.task is null || squad.state != ESquadState::FINISHED || IsRetreating(squad))
			return false;

		squad.Retreat();
		retreatingSquads.insertLast(squad);
		return true;
	}

	// Every way out of a retreat: arrival, a new task, a new composition, the end of the squad
	void EndRetreat(Squad@ squad) {
		int idx = retreatingSquads.findByRef(squad);
		if (idx < 0)
			return;

		retreatingSquads.removeAt(idx);
		IFighterTask@ fighterTask = cast<IFighterTask>(squad.task);
		fighterTask.attackRange = squad.req.attackRange;
		fighterTask.baseDefRange = -1.f;
		fighterTask.retreat = squad.req.retreat;
		fighterTask.isRetaliateAllowed = squad.req.isRetaliateAllowed;
	}

	bool IsRetreating(Squad@ squad) {
		return retreatingSquads.findByRef(squad) >= 0;
	}

	private bool IsAnyUnitInRange(Squad@ squad, const AIFloat3& in pos, float range) {
		array<CCircuitUnit@>@ units = squad.task.GetUnits();
		for (uint i = 0; i < units.length(); ++i) {
			if (units[i].GetPos(ai.frame).IsInRange(pos, range))
				return true;
		}
		return false;
	}

	private array<AIFloat3>@ ParseWaypoints(const array<string>& in posValues) {
		// posValues contains "<x1>;<z1>;<x2>;<z2>;<x3>;<z3>" array
		array<AIFloat3>@ waypoints = array<AIFloat3>();
		uint len = posValues.length() / 2;
		waypoints.reserve(len);
		for (uint i = 0; i < len; ++i) {
			const float x = parseFloat(posValues[i * 2 + 0]);
			const float z = parseFloat(posValues[i * 2 + 1]);
			waypoints.insertLast(AIFloat3(x, 0.f, z));
		}
		return waypoints;
	}

	// Invoked by LuaMsg::Manager::SquadRoute
	bool SetSquadRoute(const array<string>& in posValues) {
		if (selSquad is null)
			return false;

		if (selSquad.task is null) {
			selSquad.deferredRoute = posValues;
			selSquad.deferredIsLoop = false;
			selSquad.deferredEscortId = -1;
		} else {
			const array<AIFloat3>@ waypoints = ParseWaypoints(posValues);
			selSquad.SetRoute(waypoints);
		}
		return true;
	}

	// Invoked by LuaMsg::Manager::SquadPatrol
	bool SetSquadPatrol(const array<string>& in posValues) {
		if (selSquad is null)
			return false;

		if (selSquad.task is null) {
			selSquad.deferredRoute = posValues;
			selSquad.deferredIsLoop = true;
			selSquad.deferredEscortId = -1;
		} else {
			const array<AIFloat3>@ waypoints = ParseWaypoints(posValues);
			selSquad.SetPatrol(waypoints);
		}
		return true;
	}

	// Invoked by Military::AiTaskZoneChanged
	void SquadZoneChanged(CCircuitUnit@ unit, int srcZoneId, int dstZoneId) {
		bool success;
		Squad@ squad = taskToSquad.find(unit.task.id, success);
		if (!success)
			return;

		if (srcZoneId != 0)
			LuaMsg::mgr.SigRegionExit(srcZoneId, squad.id);
		if (dstZoneId != 0)
			LuaMsg::mgr.SigRegionEnter(dstZoneId, squad.id);
	}

	// Invoked by Military::AiPointReached
	void SquadRoutePointReached(IUnitTask@ task) {
		bool success;
		Squad@ squad = taskToSquad.find(task.id, success);
		if (!success)
			return;

		LuaMsg::mgr.SigRoutePointReached(squad.id);
	}

	void ClearTaskToSquad(Id taskId) {
		taskToSquad.erase(taskId);
	}

	void SetTaskToSquad(Id taskId, Squad@ squad) {
		@taskToSquad[taskId] = squad;
	}

	private map<Id, Squad@> squads;  // owner
	private array<Request@> requests;  // owner
	private map<Id, Squad@> taskToSquad;  // ISquadTask.id => Squad
	private array<Squad@> retreatingSquads;  // on their way to the base

	private Squad@ selSquad = null;  // Selected state
	// Selected by unknown request IDs; registered in ComposeRequest or AssembleSquad
	private map<Id, Squad@> pendingSquads;
}

Manager mgr;

}  // namespace Squad

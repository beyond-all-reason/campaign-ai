#include "../../task.as"
#include "../../lua_msg.as"
#include "../manager/builder.as"
#include "lua_msg_manager.as"


namespace Base {

// Must match the Lua definitions
enum EBaseParam {
	POSITION             =  1,
	METAL_POS            =  2,
	ENERGY_CHEAP_POS     =  3,
	ENERGY_MODERATE_POS  =  4,
	ENERGY_EXPENSIVE_POS =  5,

	RECLAIM_CONVERT      = 11,
	RECLAIM_ENERGY       = 12,

	REGION_STATE         = 21,

	REGION_ZONE          = 22,
	REGION_MASK          = 23,
}

enum EPlanParam {
	UNITDEF  = 1,
	POSITION = 2,
	REBUILD  = 3,
	FACING   = 4,
}

enum EBaseState {
	ACTIVE = 1,
	INACTIVE = 2,
	MAINTENANCE = 3,
}

class BaseRegion {
	BaseRegion(Id p_id) {
		id = p_id;
		@plan = BuildPlan();
		@plan.region = this;
	}

	void ClearZone() {
		if (poly !is null) {
			aiBuilderMgr.DelAllowedZone(id);
			allowedMask = 0;
			isFull = false;
		}
	}

	void Clear() {
		if (plan !is null) {
			@plan.region = null;
			@plan = null;
		}
		ClearZone();
	}

	Id id;
	EBaseState state = EBaseState::ACTIVE;
	// optional plan
	BuildPlan@ plan;
	// optional region config
	CPolygon@ poly;  // border
	uint16 allowedMask = 0;  // allowed struct types within border
	bool isFull = true;  // when not full: poly is not null
	bool isNoSpaceSig = false;  // for BuildTaskCanceled processing after MarkRegionFull
}

class BuildPlan {
	void adjustCenter(const AIFloat3& in pos) {
		const float weight = 1.0 / buildTasks.length();
		center += (pos - center) * weight;
	}

	array<BuildTask@> buildTasks;
	AIFloat3 center;  // nominal center
	weakref<BaseRegion> region;
	int unfinishedCount = 0;
	bool isDone = true;  // Manager::unfinishedPlans.contains(region) shortcut
	int siteRetryFrame = 0;  // throttles FindSiteInRegion retries when region has no free space
}

class BuildTask {
	BuildTask() {}

	BuildTask(Id udId, const AIFloat3& in p, bool isRepeat) {
		unitDefId = udId;
		pos = p;
		isRebuild = isRepeat;
	}

	bool opEquals(const BuildTask& in other) const {
		return (this.unitDefId == other.unitDefId && this.hasPos == other.hasPos
			&& (!this.hasPos || this.pos == other.pos));
	}

	Id unitDefId = -1;
	AIFloat3 pos;
	bool hasPos = false;  // false => AI picks a good position within the build region
	weakref<BuildPlan> plan;
	IBuilderTask@ task = null;
	bool isDone = false;
	bool isRebuild = false;
	int facing = UNIT_NO_FACING;  // -1 = auto (engine picks), else 0=S,1=E,2=N,3=W
}

funcdef bool Condition(const AIFloat3& in);
class ConditionClosure {
	ConditionClosure(CCircuitDef@ cdef, CCircuitUnit@ u) {
		@buildDef = cdef;
		@unit = u;
	}

	bool canBuild(const AIFloat3& in pos) {
		return aiTerrainMgr.CanBuildAt(unit, buildDef, pos);
	}

	CCircuitDef@ buildDef;
	CCircuitUnit@ unit;
}

class Manager {
	// Invoked by Main::AiRelease
	void Release() {
		for (auto it = regions.begin(); it++;) {
			BaseRegion@ region = it.current_value();
			ClearBuildPlan(region.plan);
			region.Clear();
		}
		regions.clear();
		unfinishedPlans.clear();
		taskToBuildTask.clear();
		unitToBuildTask.clear();
		taskToRegion.clear();
		unitToRegion.clear();
		@selBaseRegion = null;
	}

	private AIFloat3 ParsePosition(const string& in param) {
		// param contains "<posX>,<posZ>"
		const array<string>@ posStr = param.split(LuaMsg::SEP_SUBPARAM);
		return AIFloat3(parseFloat(posStr[0]), 0.f, parseFloat(posStr[1]));
	}

	private BuildTask@ ParseBuildTaskParams(const array<string>& in params) {
		BuildTask bt;
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<EPlanParam>=<positional_values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {  // kv[0]="<EPlanParam>"
			case EPlanParam::UNITDEF: {  // kv[1]="<unitDefId>"
				bt.unitDefId = parseInt(kv[1]);
			} break;
			case EPlanParam::POSITION: {  // kv[1]="<posX>,<posZ>"
				bt.pos = ParsePosition(kv[1]);
				bt.hasPos = true;
			} break;
			case EPlanParam::REBUILD: {  // kv[1]="<bool>"
				bt.isRebuild = LuaMsg::ToBool(kv[1]);
			} break;
			case EPlanParam::FACING: {
				bt.facing = parseInt(kv[1]);
			} break;
			default: break;
			}
		}
		return @bt;
	}

	// Invoked by LuaMsg::Manager::SelectBaseRegionId
	void SelectBaseRegion(Id regionId) {
		bool success;
		BaseRegion@ region = regions.find(regionId, success);
		if (!success) {
			@region = BaseRegion(regionId);
			regions.insert(region.id, @region);
		}
		@selBaseRegion = region;
	}

	// Invoked by LuaMsg::Manager::AddBuildTask
	bool AddToBuildPlan(const array<string>& in params) {
		if (selBaseRegion is null)
			return false;

		BuildTask@ bt = ParseBuildTaskParams(params);
		BuildPlan@ plan = selBaseRegion.plan;
		@bt.plan = plan;
		plan.buildTasks.insertLast(@bt);
		if (bt.hasPos)  // skip centering for position-less tasks (AI picks the site)
			plan.adjustCenter(bt.pos);
		++plan.unfinishedCount;
		if (plan.isDone) {
			plan.isDone = false;
			if (selBaseRegion.state != EBaseState::INACTIVE)
				unfinishedPlans.insert(selBaseRegion.id);
		}
		return true;
	}

	// Invoked by LuaMsg::Manager::DelBuildTask
	bool RemoveFromBuildPlan(const array<string>& in params) {
		if (selBaseRegion is null)
			return false;

		BuildTask@ bt = ParseBuildTaskParams(params);
		BuildPlan@ plan = selBaseRegion.plan;
		for (uint i = 0; i < plan.buildTasks.length(); ++i)
			if (plan.buildTasks[i] == bt) {
				@plan.buildTasks[i].plan = null;
				plan.buildTasks.removeAt(i);
				AdjustPlanFinished(plan);
				return true;
			}
		return false;
	}

	private BuildPlan@ GetNearestBuildPlan(const AIFloat3& in pos) {
		BuildPlan@ plan = null;
		float sqLeastDist = BIG_FLOAT;
		// NOTE: unfinishedPlans has only ACTIVE regions with non-empty plan.buildTasks
		for (auto it = unfinishedPlans.begin(); it++;) {
			BaseRegion@ region = regions[it.current()];
			BuildPlan@ checkPlan = region.plan;
			float sqDist = pos.SqDistance2D(checkPlan.center);
			if (sqLeastDist <= sqDist)
				continue;
			sqLeastDist = sqDist;
			@plan = checkPlan;
		}
		return plan;
	}

	private AIFloat3 FindSiteInRegion(BuildTask@ bt) {
		BuildPlan@ plan = bt.plan.get();
		BaseRegion@ region = (plan !is null) ? plan.region.get() : null;
		if (region is null)
			return -RgtVector;

		// Throttle retries: a builder may re-evaluate the same unfinished task
		// repeatedly; avoid re-scanning the region every time when it's full.
		const int frame = ai.frame;
		if (plan.siteRetryFrame > frame)
			return -RgtVector;
		plan.siteRetryFrame = frame + SECOND;  // retry after 1 second

		CCircuitDef@ buildDef = ai.GetCircuitDef(bt.unitDefId);
		if (buildDef is null)
			return -RgtVector;

		// 1. Region-constrained build-site search in C++ (polygon filter + standard
		//    blocking/allowed-zone/facing checks). bt.facing == UNIT_NO_FACING means
		//    auto, which FindBuildSite maps to facing 0 (south).
		if (region.poly !is null) {
			const int facing = (bt.facing >= 0) ? bt.facing : UNIT_FACING_SOUTH;
			AIFloat3 site = aiTerrainMgr.FindBuildSiteInRegion(buildDef, region.poly, plan.center, 200.0 * 8, facing);
			if (site.x != -RgtVector.x)  // geom::is_valid(site)
				return site;
		}

		// 2. Fallback: positions of already-placed tasks in the same plan
		if (plan !is null) {
			for (uint i = 0; i < plan.buildTasks.length(); ++i) {
				BuildTask@ other = plan.buildTasks[i];
				if ((other !is bt) && other.hasPos)
					return other.pos;
			}
		}

		return -RgtVector;
	}

	// Invoked by Builder::AiMakeTask
	IBuilderTask@ GetTaskToBuild(CCircuitUnit@ unit) {
		// NOTE: Builder controller periodically re-evaluates assigned task.
		//       Return cached task to save performance.
		if (taskToBuildTask.contains(unit.task.id))
			return cast<IBuilderTask>(unit.task);

		BuildPlan@ plan = GetNearestBuildPlan(unit.GetPos(ai.frame));
		if (plan is null)
			return null;

		for (uint i = 0; i < plan.buildTasks.length(); ++i) {
			BuildTask@ bt = plan.buildTasks[i];
			if (bt.isDone)
				continue;
			if (!unit.circuitDef.CanBuild(bt.unitDefId))
				continue;
			if (bt.task is null) {
				CCircuitDef@ buildDef = ai.GetCircuitDef(bt.unitDefId);
				if (buildDef is null)
					continue;  // invalid unitDefId
				AIFloat3 pos = bt.hasPos ? bt.pos : FindSiteInRegion(bt);
				SBuildTask record = Builder::MakeBuildRecord(bt.unitDefId, pos);
				if (record.buildDef is null)
					continue;  // no build chain for this def
				IUnitTask@ task = aiBuilderMgr.Enqueue(record);
				if (task is null)
					continue;
				taskToBuildTask.insert(task.id, @bt);
				@bt.task = cast<IBuilderTask>(task);
				if (pos.x != -RgtVector.x) {  // geom::is_valid(pos)
					// NOTE: SetFacing first — Pos2BuildPos swaps footprint for E/W facings
					if (bt.facing != UNIT_NO_FACING)
						bt.task.SetFacing(bt.facing);
					bt.task.SetBuildPos(pos);
				}
			}
			return bt.task;
		}
		return null;
	}

	private void AdjustPlanFinished(BuildPlan@ plan) {
		if (plan !is null && !plan.isDone && --plan.unfinishedCount == 0) {
			plan.isDone = true;
			BaseRegion@ reg = plan.region.get();
			if (reg !is null) {
				unfinishedPlans.erase(reg.id);
				LuaMsg::mgr.SigBasePlanFinished(reg.id);
			}
		}
	}

	// Invoked by Builder::AiTaskRemoved done=true
	void BuildTaskFinished(IBuilderTask@ task) {
		bool success;
		BuildTask@ bt = taskToBuildTask.find(task.id, success);
		if (success) {
			BuildPlan@ plan = bt.plan.get();
			AdjustPlanFinished(plan);

			taskToBuildTask.erase(task.id);
			if (bt.isRebuild) {
				unitToBuildTask.insert(task.target.id, @bt);
				bt.isDone = true;
				@bt.task = null;
				return;
			}

			if (plan !is null) {
				const int idx = plan.buildTasks.findByRef(bt);
				if (idx >= 0)
					plan.buildTasks.removeAt(idx);
			}
			@bt.plan = null;
		}

		BaseRegion@ region = taskToRegion.find(task.id, success);
		if (success) {
			taskToRegion.erase(task.id);
			unitToRegion.insert(task.target.id, region);
		}
	}

	// Invoked by Builder::AiTaskRemoved done=false
	void BuildTaskCanceled(IBuilderTask@ task) {
		bool success;
		BuildTask@ bt = taskToBuildTask.find(task.id, success);
		if (success) {
			taskToBuildTask.erase(task.id);
			@bt.task = null;
			if (bt.isRebuild)
				bt.isDone = false;
			else
				AdjustPlanFinished(bt.plan.get());
		}

		BaseRegion@ region = taskToRegion.find(task.id, success);
		if (success) {
			taskToRegion.erase(task.id);
			if (region.isNoSpaceSig)
				region.isNoSpaceSig = false;  // no free space
			else
				region.isFull = false;  // task canceled by enemy or economy
		}
	}

	// Invoked by Main::AiUnitDestroyed
	void OnUnitDestroyed(CCircuitUnit@ unit) {
		bool success;
		BuildTask@ bt = unitToBuildTask.find(unit.id, success);
		if (success) {
			unitToBuildTask.erase(unit.id);

			bt.isDone = false;
			BuildPlan@ plan = bt.plan.get();
			if (plan !is null) {
				plan.isDone = false;
				++plan.unfinishedCount;
				BaseRegion@ reg = plan.region.get();
				if (reg !is null && reg.state != EBaseState::INACTIVE)
					unfinishedPlans.insert(reg.id);
			}
		}

		BaseRegion@ region = unitToRegion.find(unit.id, success);
		if (success) {
			unitToRegion.erase(unit.id);
			region.isFull = false;
		}
	}

	private void ClearBuildPlan(BuildPlan@ plan) {
		// Break circular references for ALL tasks in the plan, not just active ones
		for (uint i = 0; i < plan.buildTasks.length(); ++i) {
			@plan.buildTasks[i].plan = null;
			@plan.buildTasks[i].task = null;
		}
		plan.buildTasks.resize(0);
		plan.unfinishedCount = 0;

		array<Id> remTasks;
		for (auto it = taskToBuildTask.begin(); it++;) {
			BuildTask@ bt = it.current_value();
			BuildPlan@ btPlan = bt.plan.get();
			if (btPlan is null/* || btPlan is plan*/) {  // Already nulled above
				@bt.plan = null;
				remTasks.insertLast(it.current_key());
			}
		}
		foreach (Id taskId : remTasks)
			taskToBuildTask.erase(taskId);

		plan.isDone = true;
		BaseRegion@ reg = plan.region.get();
		if (reg !is null)
			unfinishedPlans.erase(reg.id);
	}

	// Invoked by LuaMsg::Manager::BuildPlanCancel
	void FreeBuildPlan(Id regionId) {
		bool success;
		BaseRegion@ region = regions.find(regionId, success);
		if (!success)
			return;

		ClearBuildPlan(region.plan);
	}

	// Invoked by LuaMsg::Manager::BaseRegionCancel
	void FreeBaseRegion(Id regionId) {
		bool success;
		BaseRegion@ region = regions.find(regionId, success);
		if (!success)
			return;

		ClearBuildPlan(region.plan);
		region.Clear();
		regions.erase(regionId);
	}

	private void SetRegionState(EBaseState state) {
		switch (state) {
		case EBaseState::ACTIVE: {
			selBaseRegion.state = state;
			if (!selBaseRegion.plan.isDone)
				unfinishedPlans.insert(selBaseRegion.id);
		} break;
		case EBaseState::INACTIVE: {
			selBaseRegion.state = state;
			unfinishedPlans.erase(selBaseRegion.id);
		} break;
		case EBaseState::MAINTENANCE: {
			selBaseRegion.state = state;
			if (!selBaseRegion.plan.isDone)
				unfinishedPlans.insert(selBaseRegion.id);
		} break;
		default: break;
		}
	}

	// Invoked by LuaMsg::Manager::BaseParams
	void SetBaseParams(const array<string>& in params) {
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<EBaseParam>=<values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {
			case EBaseParam::POSITION: {  // kv[1]="<posX>,<posZ>"
				aiSetupMgr.SetBasePos(ParsePosition(kv[1]));
			} break;
			case EBaseParam::METAL_POS: {  // kv[1]="<posX>,<posZ>"
				aiSetupMgr.baseMetalPos = ParsePosition(kv[1]);
			} break;
			case EBaseParam::ENERGY_CHEAP_POS: {  // kv[1]="<posX>,<posZ>"
				aiSetupMgr.baseEnergy1Pos = ParsePosition(kv[1]);
			} break;
			case EBaseParam::ENERGY_MODERATE_POS: {  // kv[1]="<posX>,<posZ>"
				aiSetupMgr.baseEnergy2Pos = ParsePosition(kv[1]);
			} break;
			case EBaseParam::ENERGY_EXPENSIVE_POS: {  // kv[1]="<posX>,<posZ>"
				aiSetupMgr.baseEnergy3Pos = ParsePosition(kv[1]);
			} break;
			case EBaseParam::RECLAIM_CONVERT: {  // kv[1]="<ratio>"
				aiEconomyMgr.reclConvertEff = parseFloat(kv[1]);
			} break;
			case EBaseParam::RECLAIM_ENERGY: {  // kv[1]="<ratio>"
				aiEconomyMgr.reclEnergyEff = parseFloat(kv[1]);
			} break;
			case EBaseParam::REGION_STATE: {  // kv[1]="<EBaseState>"
				if (selBaseRegion !is null)
					SetRegionState(EBaseState(parseInt(kv[1])));
			} break;
			default: break;
			}
		}
	}

	// Invoked by LuaMsg::Manager::BaseRegionZone
	void MakeRegionZone(const array<string>& in params) {
		if (selBaseRegion is null)
			return;

		CPolygon@ poly = null;
		for (uint i = 0; i < params.length(); ++i) {
			// params contains "<EBaseParam>=<values>" pairs
			const array<string>@ kv = params[i].split(LuaMsg::SEP_KEY_VALUE);
			switch (parseInt(kv[0])) {
			case EBaseParam::REGION_ZONE: {  // kv[1]="<x1>,<z1>,<x2>,<z2>,<x3>,<z3>"
				const array<AIFloat3>@ verts = Region::mgr.ParseStrVerts(kv[1]);
				@poly = CPolygon(verts);
			} break;
			case EBaseParam::REGION_MASK: {  // kv[1]="<UnitDefID1>,<UnitDefID2>,<UnitDefID3>"
				Mask mask = 0;
				const array<string>@ buildMaskTypes = kv[1].split(LuaMsg::SEP_SUBPARAM);
				for (uint j = 0; j < buildMaskTypes.length(); ++j) {
					const int unitDefId = parseInt(buildMaskTypes[j]);
					mask |= aiTerrainMgr.GetStructMask(unitDefId);
				}
				selBaseRegion.allowedMask = mask;
			} break;
			default: break;
			}
		}

		if (aiTerrainMgr.allowedClearValue != 0) {  // default value is ALL
			aiTerrainMgr.allowedClearValue = 0;  // NONE
			aiTerrainMgr.FillAllowedGrid(aiTerrainMgr.allowedClearValue);
		}
		if (poly !is null) {
			@selBaseRegion.poly = poly;
			aiBuilderMgr.DelAllowedZone(selBaseRegion.id);
			aiBuilderMgr.AddAllowedZone(selBaseRegion.id, selBaseRegion.poly, selBaseRegion.allowedMask);
		} else
			aiBuilderMgr.SetAllowedMask(selBaseRegion.id, selBaseRegion.allowedMask);
		selBaseRegion.isFull = false;
	}

	// Invoked by LuaMsg::Manager::BaseZoneCancel
	void FreeBaseZone(Id regionId) {
		bool success;
		BaseRegion@ region = regions.find(regionId, success);
		if (!success)
			return;

		region.ClearZone();
	}

	// Invoked by LuaMsg::Manager::BaseRegionSnapshot
	void MakeBuildPlanSnapshot(const array<string>& in params) {
		if (selBaseRegion is null)
			return;

		BuildPlan@ plan = selBaseRegion.plan;
		ClearBuildPlan(plan);
		// params contains "<x1>","<z1>","<x2>","<z2>","<x3>","<z3>"
		const array<AIFloat3>@ verts = Region::mgr.ParseVerts(params);
		CPolygon@ zone = CPolygon(verts);
		const array<CCircuitUnit@>@ buildings = ai.GetUnits(false);
		if (buildings.isEmpty())
			return;

		foreach (CCircuitUnit@ unit : buildings) {
			if (!zone.ContainsPoint(unit.GetPos(ai.frame)))
				continue;

			BuildTask bt(unit.circuitDef.id, unit.GetPos(ai.frame), true);
			bt.hasPos = true;  // snapshot tasks have concrete positions

			@bt.plan = plan;
			plan.buildTasks.insertLast(@bt);
			plan.adjustCenter(bt.pos);
		}
	}

	private BaseRegion@ GetNearestBaseRegion(const AIFloat3& in pos, Mask buildMask, Condition @cond) {
		BaseRegion@ bestRegion = null;
		float sqLeastDist = BIG_FLOAT;
		for (auto it = regions.begin(); it++;) {
			BaseRegion@ region = it.current_value();
			if (region.state != EBaseState::ACTIVE || region.isFull
				|| (region.allowedMask & buildMask) == 0
				|| !cond(region.poly.center))  // || !aiTerrainMgr.CanBuildAt(unit, buildDef, region.poly.center))
			{
				continue;
			}
			float sqDist = pos.SqDistance2D(region.poly.center);
			if (sqLeastDist <= sqDist)
				continue;
			sqLeastDist = sqDist;
			@bestRegion = region;
		}
		return bestRegion;
	}

	private IBuilderTask@ FindTaskSiteUnit(CCircuitDef@ buildDef, CCircuitUnit@ unit, const AIFloat3& in pos) {
		Mask buildMask = aiTerrainMgr.GetStructMask(buildDef.id);
		ConditionClosure closure(buildDef, unit);
		BaseRegion@ region = GetNearestBaseRegion(pos, buildMask, Condition(closure.canBuild));
		if (region is null)
			return null;
		IUnitTask@ task = aiBuilderMgr.Enqueue(Builder::MakeBuildRecord(buildDef.id, region.poly.center));
		taskToRegion.insert(task.id, region);
		return cast<IBuilderTask>(task);
	}

	private IBuilderTask@ FindTaskSite(CCircuitDef@ buildDef, const AIFloat3& in pos) {
		Mask buildMask = aiTerrainMgr.GetStructMask(buildDef.id);
		Condition @passthrough = function(const AIFloat3& in) { return true; };
		BaseRegion@ region = GetNearestBaseRegion(pos, buildMask, passthrough);
		if (region is null)
			return null;
		IUnitTask@ task = aiBuilderMgr.Enqueue(Builder::MakeBuildRecord(buildDef.id, region.poly.center));
		taskToRegion.insert(task.id, region);
		return cast<IBuilderTask>(task);
	}

	IBuilderTask@ FindEnergyTaskSite(CCircuitDef@ buildDef, CCircuitUnit@ unit, const AIFloat3& in pos) {
		return FindTaskSiteUnit(buildDef, unit, pos);
	}

	IBuilderTask@ FindStorageTaskSite(CCircuitDef@ buildDef, const AIFloat3& in pos) {
		return FindTaskSite(buildDef, pos);
	}

	IBuilderTask@ FindAirpadTaskSite(CCircuitDef@ buildDef, CCircuitUnit@ unit, const AIFloat3& in pos) {
		return FindTaskSiteUnit(buildDef, unit, pos);
	}

	IBuilderTask@ FindAssistTaskSite(CCircuitDef@ buildDef, CCircuitUnit@ unit, const AIFloat3& in pos) {
		return FindTaskSiteUnit(buildDef, unit, pos);
	}

	bool FindFactoryTaskSite(IBuilderTask@ task, CCircuitUnit@ unit, const AIFloat3& in pos) {
		CCircuitDef@ buildDef = task.buildDef;
		Mask buildMask = aiTerrainMgr.GetStructMask(buildDef.id);
		ConditionClosure closure(buildDef, unit);
		BaseRegion@ region = GetNearestBaseRegion(pos, buildMask, Condition(closure.canBuild));
		if (region is null)
			return false;
		task.SetBuildPos(region.poly.center);
		taskToRegion.insert(task.id, @region);
		return true;
	}

	IBuilderTask@ FindConvertTaskSite(CCircuitDef@ buildDef, const AIFloat3& in pos) {
		return FindTaskSite(buildDef, pos);
	}

	bool MarkRegionFull(IBuilderTask@ task) {
		bool success;
		BaseRegion@ region = taskToRegion.find(task.id, success);
		if (!success)
			return true;

		region.isFull = true;
		region.isNoSpaceSig = true;
		return false;  // return false to abort task
	}

	private map<Id, BaseRegion@> regions;  // owner
	private set<Id> unfinishedPlans;  // BaseRegion.id; regions with unfinished BuildPlan
	private map<Id, BuildTask@> taskToBuildTask;  // IBuilderTask.id => BuildTask
	private map<Id, BuildTask@> unitToBuildTask;  // CCircuitUnit.id => BuildTask

	private map<Id, BaseRegion@> taskToRegion;  // IBuilderTask.id => BaseRegion
	private map<Id, BaseRegion@> unitToRegion;  // CCircuitUnit.id => BaseRegion

	private BaseRegion@ selBaseRegion = null;  // Selected state
	// FIXME: handle unitToBuildTask when BuildPlan overwritten
	// FIXME: handle unitToRegion when Zone params overwritten
}

Manager mgr;

}  // namespace Base

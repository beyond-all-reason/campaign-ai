/*
 * AntiAirTask.inl
 *
 *  Created on: Jan 6, 2016
 *      Author: rlcevg
 */

// The anti-air role of CAttackTask, included into AttackTask.cpp.

bool CAttackTask::CanAssignToAntiAir(CCircuitUnit* unit) const
{
	if (!unit->GetCircuitDef()->IsRoleAA() ||
		(unit->GetCircuitDef() != leader->GetCircuitDef()))
	{
		return false;
	}
	return IsNearLeader(unit);
}

void CAttackTask::UpdateAntiAir()
{
	/*
	 * Check safety
	 */
	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();

	if (IsInterruptedBy(ISquadInterruption::Kind::DISENGAGEMENT)) {
		if (updCount % 32 != 1) {
			return;
		}
		UpdateInterruption(frame);
		if (GetInterruption() != nullptr) {
			if (IsQueryReady(leader)) {
				FallbackAntiAirDisengage();
			}
			return;
		}
	}

	if (!UpdateSquad(2, true, NO_SPEED_LIMIT)) {
		return;
	}

	/*
	 * Update target
	 */
	FindAntiAirTarget();

	const AIFloat3& startPos = leader->GetPos(frame);
	state = State::ROAM;
	if (GetTarget() != nullptr) {
		if (geom::is_in_range(position, startPos, lowestRange)) {
			state = State::ENGAGE;
			Attack(frame);
			return;
		}
	}

	if (!IsQueryReady(leader)) {
		return;
	}

	if (GetTarget() == nullptr) {
		FallbackAntiAirSafePos();
		return;
	}

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathSingleQuery(
			leader, circuit->GetThreatMap(),
			startPos, position, pathfinder->GetSquareSize(), GetAntiAirHitTest());
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyAntiAirTargetPath(static_cast<const CQueryPathSingle*>(query));
	});
}

void CAttackTask::OnAntiAirIdle(CCircuitUnit* unit)
{
	if (IsInterruptedBy(ISquadInterruption::Kind::DISENGAGEMENT)) {
		return;
	}
	OnSquadIdle(unit);
}

void CAttackTask::OnAntiAirDamaged(CCircuitUnit* unit, CEnemyInfo* attacker)
{
	ISquadTask::OnUnitDamaged(unit, attacker);

	if ((leader == nullptr) || IsInterruptedBy(ISquadInterruption::Kind::DISENGAGEMENT) ||
		((attacker != nullptr) && (attacker->GetCircuitDef() != nullptr) && attacker->GetCircuitDef()->IsAbleToFly()))
	{
		return;
	}

//	if (!IsQueryReady(unit)) {
//		return;
//	}

	CCircuitAI* circuit = manager->GetCircuit();
	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());
	circuit->GetMilitaryManager()->FillSafePos(leader, urgentPositions);
	const float pathRange = DEFAULT_SLACK * 4;

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathMultiQuery(
			leader, circuit->GetThreatMap(),
			startPos, pathRange, urgentPositions);
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyAntiAirDamagedPath(static_cast<const CQueryPathMulti*>(query));
	});
}

NSMicroPather::HitFunc CAttackTask::GetAntiAirHitTest() const
{
	CCircuitDef* cdef = leader->GetCircuitDef();
	if (cdef->IsAbleToFly() || cdef->IsSurfer()) {
		return nullptr;
	}
	CCircuitAI* circuit = manager->GetCircuit();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	const std::vector<SSector>& sectors = terrainMgr->GetAreaData()->sector;
	const int sectorXSize = terrainMgr->GetSectorXSize();
	const AIFloat3& ePos = GetTarget()->GetPos();
	if (GetTarget()->GetCircuitDef()->IsInWater(circuit->GetMap()->GetElevationAt(ePos.x, ePos.z), ePos.y)) {
		return [&sectors, sectorXSize, cdef](int2 start, int2 end) {  // cdef->IsAmphibious()
			const float elevation = sectors[start.y * sectorXSize + start.x].minElevation;
			return cdef->IsPredictInWater(elevation) ? cdef->HasSubToWater() : cdef->HasSurfToWater();
		};
	}
	return [&sectors, sectorXSize, cdef](int2 start, int2 end) {  // cdef->IsAmphibious()
		const float elevation = sectors[start.y * sectorXSize + start.x].minElevation;
		return cdef->IsPredictInWater(elevation) ? cdef->HasSubToAir() : cdef->HasSurfToAir();
	};
}

void CAttackTask::FindAntiAirTarget()
{
	CCircuitAI* circuit = manager->GetCircuit();
	CMap* map = circuit->GetMap();
	CTerrainManager* terrainMgr = circuit->GetTerrainManager();
	CThreatMap* threatMap = circuit->GetThreatMap();
	const AIFloat3& pos = leader->GetPos(circuit->GetLastFrame());
	SArea* area = leader->GetArea();
	CCircuitDef* cdef = leader->GetCircuitDef();
	const int canTargetCat = cdef->GetTargetCategory();
	const int noChaseCat = cdef->GetNoChaseCategory();
	const float maxPower = attackPower * powerMod;
//	const CCircuitDef::RoleT role = cdef->GetMainRole();

	CEnemyInfo* bestTarget = nullptr;
	float minSqDist = std::numeric_limits<float>::max();

	threatMap->SetThreatType(leader);
	const CCircuitAI::EnemyInfos& enemies = circuit->GetEnemyInfos();
	for (auto& kv : enemies) {
		CEnemyInfo* enemy = kv.second;
		if (enemy->IsHidden()) {
			continue;
		}

		const AIFloat3& ePos = enemy->GetPos();
		if ((maxPower <= threatMap->GetThreatAt(ePos)/* - enemy->GetThreat(role)*/)
			|| !terrainMgr->CanMoveToPos(area, ePos))
		{
			continue;
		}

		CCircuitDef* edef = enemy->GetCircuitDef();
		if ((edef == nullptr)  // TODO: for edef == nullptr check elevation and speed
			|| ((edef->GetCategory() & canTargetCat) == 0)
			|| ((edef->GetCategory() & noChaseCat) != 0)
			|| circuit->GetCircuitDef(edef->GetId())->IsIgnore())
		{
			continue;
		}
		const float elevation = map->GetElevationAt(ePos.x, ePos.z);
		const bool IsInWater = cdef->IsPredictInWater(elevation);
		if (edef->IsInWater(elevation, ePos.y)) {
			if (!(IsInWater ? cdef->HasSubToWater() : cdef->HasSurfToWater())) {  // notAW
				continue;
			}
		} else if (edef->IsAbleToFly()) {
			if (!(IsInWater ? cdef->HasSubToAir() : cdef->HasSurfToAir())) {  // notAA
				continue;
			}
		} else {
			if (!(IsInWater ? cdef->HasSubToLand() : cdef->HasSurfToLand())) {  // notAL
				continue;
			}
		}

		const float sqDist = pos.SqDistance2D(ePos);
		if (minSqDist > sqDist) {
			minSqDist = sqDist;
			bestTarget = enemy;
		}
	}

	SetTarget(bestTarget);
	if (bestTarget != nullptr) {
		position = GetTarget()->GetPos();
	}
	// Return: target, startPos=leader->pos, endPos=position
}

void CAttackTask::FallbackAntiAirDisengage()
{
	CCircuitAI* circuit = manager->GetCircuit();
	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathSingleQuery(
			leader, circuit->GetThreatMap(),
			startPos, GetInterruption()->GetGoalPos(), pathfinder->GetSquareSize());
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyAntiAirDisengagePath(static_cast<const CQueryPathSingle*>(query));
	});
}

void CAttackTask::ApplyAntiAirDisengagePath(const CQueryPathSingle* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->path.empty()) {
		if (pPath->path.size() > 2) {
			ActivePath();
		}
		return;
	}

	if (!IsInterruptedBy(ISquadInterruption::Kind::DISENGAGEMENT)) {
		return;
	}

	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();
	for (CCircuitUnit* unit : units) {
		unit->GetTravelAct()->StateWait();
		TRY_UNIT(circuit, unit,
			unit->CmdMoveTo(GetInterruption()->GetGoalPos(), UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, frame + FRAMES_PER_SEC * 60);
		)
	}
	EndInterruption();
}

void CAttackTask::ApplyAntiAirTargetPath(const CQueryPathSingle* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->posPath.empty()) {
		ActivePath();
	} else {
		FallbackAntiAir();
	}
}

void CAttackTask::FallbackAntiAirSafePos()
{
	CCircuitAI* circuit = manager->GetCircuit();
	circuit->GetMilitaryManager()->FillSafePos(leader, urgentPositions);
	if (urgentPositions.empty()) {
		FallbackAntiAirCommPos();
		return;
	}

	const AIFloat3& startPos = leader->GetPos(circuit->GetLastFrame());
	const float pathRange = DEFAULT_SLACK * 4;

	CPathFinder* pathfinder = circuit->GetPathfinder();
	std::shared_ptr<IPathQuery> query = pathfinder->CreatePathMultiQuery(
			leader, circuit->GetThreatMap(),
			startPos, pathRange, urgentPositions);
	pathQueries[leader] = query;

	pathfinder->RunQuery(circuit->GetScheduler().get(), query, [this](const IPathQuery* query) {
		this->ApplyAntiAirSafePos(static_cast<const CQueryPathMulti*>(query));
	});
}

void CAttackTask::ApplyAntiAirSafePos(const CQueryPathMulti* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->posPath.empty()) {
		position = pPath->posPath.back();
		ActivePath();
	} else {
		FallbackAntiAirCommPos();
	}
}

void CAttackTask::FallbackAntiAirCommPos()
{
	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();
	CCircuitUnit* commander = circuit->GetSetupManager()->GetCommander();
	if ((commander != nullptr) &&
		circuit->GetTerrainManager()->CanMoveToPos(leader->GetArea(), commander->GetPos(frame)))
	{
		// ApplyCommPos
		for (CCircuitUnit* unit : units) {
			unit->GetTravelAct()->StateWait();
			unit->Guard(commander, frame + FRAMES_PER_SEC * 60);
		}
		return;
	}

	FallbackAntiAir();
}

void CAttackTask::FallbackAntiAir()
{
	CCircuitAI* circuit = manager->GetCircuit();
	const int frame = circuit->GetLastFrame();
	for (CCircuitUnit* unit : units) {
		unit->GetTravelAct()->StateWait();
		TRY_UNIT(circuit, unit,
			unit->CmdFightTo(position, UNIT_COMMAND_OPTION_RIGHT_MOUSE_KEY, frame + FRAMES_PER_SEC * 60);
		)
	}
}

void CAttackTask::ApplyAntiAirDamagedPath(const CQueryPathMulti* query)
{
	pPath = query->GetPathInfo();

	if (!pPath->posPath.empty()) {
		const float arriveRange = std::max<float>(lowestRange, manager->GetCircuit()->GetPathfinder()->GetSquareSize());
		StartInterruption(std::make_unique<CDisengagement>(pPath->posPath.back(), arriveRange));
		state = State::ROAM;
		ActivePath();
	} else {
		position = manager->GetCircuit()->GetSetupManager()->GetBasePos();
		FallbackAntiAir();
	}
}

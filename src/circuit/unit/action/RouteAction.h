/*
 * RouteAction.h
 *
 *  Created on: Feb 16, 2026
 *      Author: rlcevg
 */

#ifndef SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_
#define SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

#include "unit/action/TravelAction.h"

namespace circuit {

class CRouteAction final: public ITravelAction {
public:
	CRouteAction(CCircuitUnit* owner, int squareSize, float speed = NO_SPEED_LIMIT);
	virtual ~CRouteAction();

	virtual void SetPath(const std::shared_ptr<CPathInfo>& pPath, float speed = NO_SPEED_LIMIT) override;
	void InitPathIterator();

	virtual void Update(CCircuitAI* circuit) override;

protected:
	int NearestPathIterator();
};

} // namespace circuit

#endif // SRC_CIRCUIT_UNIT_ACTION_ROUTEACTION_H_

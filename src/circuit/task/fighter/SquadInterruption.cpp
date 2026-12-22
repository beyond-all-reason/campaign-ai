/*
 * SquadInterruption.cpp
 *
 *  Created on: Dec 21, 2026
 *      Author: efrec
 */

#include "task/fighter/SquadInterruption.h"

namespace circuit {

ISquadInterruption::ISquadInterruption(Kind kind)
		: kind(kind)
{
}

ISquadInterruption::~ISquadInterruption()
{
}

} // namespace circuit

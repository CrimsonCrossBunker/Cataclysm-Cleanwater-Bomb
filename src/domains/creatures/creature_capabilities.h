#pragma once
#ifndef CATA_SRC_DOMAINS_CREATURES_CREATURE_CAPABILITIES_H
#define CATA_SRC_DOMAINS_CREATURES_CREATURE_CAPABILITIES_H

#include "sim/actors/actor_capabilities.h"

class Character;
class monster;

namespace ccb::domains::creatures
{

ccb::sim::ActorCapabilities actor_capabilities_for( const Character &who );
ccb::sim::ActorCapabilities actor_capabilities_for( const monster &mon );

} // namespace ccb::domains::creatures

#endif // CATA_SRC_DOMAINS_CREATURES_CREATURE_CAPABILITIES_H

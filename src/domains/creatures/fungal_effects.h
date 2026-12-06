#pragma once
#ifndef CATA_SRC_FUNGAL_EFFECTS_H
#define CATA_SRC_FUNGAL_EFFECTS_H

#include "domains/map/coords_fwd.h"

class Creature;
class map;

class fungal_effects
{
    public:
        void marlossify( map &here, const tripoint_bub_ms &p );
        /** Makes spores at p. source is used for kill counting */
        void create_spores( map &here, const tripoint_bub_ms &p, Creature *origin = nullptr );
        void fungalize( map &here, const tripoint_bub_ms &p, Creature *origin = nullptr,
                        double spore_chance = 0.0 );

        void spread_fungus( map &here, const tripoint_bub_ms &p );
};

#endif // CATA_SRC_FUNGAL_EFFECTS_H

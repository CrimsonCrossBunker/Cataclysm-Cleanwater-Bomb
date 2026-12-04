#pragma once
#ifndef CATA_SRC_FUNGAL_EFFECTS_H
#define CATA_SRC_FUNGAL_EFFECTS_H

#include "coords_fwd.h"

class Creature;
class map;

class fungal_effects
{
    public:
        void marlossify( map &here, const tripoint_bub_ms &p );
        // WAVE2-CROSS-SHARD: pending peer callers (map_extras, dialogue_effects_character, install_gameplay_events)
        void marlossify( const tripoint_bub_ms &p );
        /** Makes spores at p. source is used for kill counting */
        void create_spores( map &here, const tripoint_bub_ms &p, Creature *origin = nullptr );
        // WAVE2-CROSS-SHARD: pending peer callers without map (farming, map_bash_execute, iexamine_plants_farming)
        void create_spores( const tripoint_bub_ms &p, Creature *origin = nullptr );
        void fungalize( map &here, const tripoint_bub_ms &p, Creature *origin = nullptr,
                        double spore_chance = 0.0 );
        // STEP3-LEGACY-WRAPPER (LF-ONLY): tests/plant_test.cpp
        void fungalize( const tripoint_bub_ms &p, Creature *origin = nullptr, double spore_chance = 0.0 );

        void spread_fungus( map &here, const tripoint_bub_ms &p );
        // WAVE2-CROSS-SHARD: pending peer caller (map_field)
        void spread_fungus( const tripoint_bub_ms &p );
};

#endif // CATA_SRC_FUNGAL_EFFECTS_H

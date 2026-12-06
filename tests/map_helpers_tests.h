#pragma once
#ifndef CATA_TESTS_MAP_HELPERS_H
#define CATA_TESTS_MAP_HELPERS_H

#include <string>

#include "domains/map/coords_fwd.h"
#include "domains/systems/type_id.h"

class map;
struct mongroup;
class monster;
class submap;
class time_point;

monster &spawn_test_monster( const std::string &monster_type, const tripoint_bub_ms &start,
                             bool death_drops = true );
void build_test_map( const ter_id &terrain );
void build_water_test_map( const ter_id &surface, const ter_id &mid, const ter_id &bottom );
void player_add_headlamp();
void player_wear_blindfold();
void set_time_to_day();
void set_time( const time_point &time );

class map_meddler
{
    public:
        static bool has_altered_submaps( map &m );
        static void spawn_monsters_submap_group( map &m, const tripoint_rel_sm &p, mongroup &group,
                bool ignore_sight );
        static void set_abs_sub( map &m, const tripoint_abs_sm &p );
        static submap *unsafe_get_submap_at( tripoint_bub_ms &p, point_sm_ms &l );
        static submap *get_submap_at_grid( map &m, const tripoint_rel_sm &p );
};

#endif // CATA_TESTS_MAP_HELPERS_H

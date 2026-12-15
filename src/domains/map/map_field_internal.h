#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_FIELD_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_FIELD_INTERNAL_H

#include "domains/map/coords_fwd.h" // IWYU pragma: export
#include "domains/map/maptile_fwd.h" // IWYU pragma: export
#include "sim/map/field_rule_registry.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class Character;
class field_entry;
class map;
class monster;
struct scent_block;
struct field_type;

struct field_proc_data {
    scent_block &sblk;
    const oter_id &om_ter;
    map &here;
    maptile &map_tile;
    field_type_id cur_fd_type_id;
    field_type const *cur_fd_type;
};

void field_processor_fd_fire( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd );
void field_processor_spread_gas( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd );
void field_processor_wandering_field( const tripoint_bub_ms &p, field_entry &cur,
                                      field_proc_data &pd );
void field_processor_fd_fire_vent( const tripoint_bub_ms &p, field_entry &cur,
                                   field_proc_data &pd );
void field_processor_fd_flame_burst( const tripoint_bub_ms &p, field_entry &cur,
                                     field_proc_data &pd );
void field_processor_monster_spawn( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd );
void field_processor_fd_incendiary( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd );

namespace map_field_processing
{
void field_processor_fd_electricity_impl( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd );

struct char_field_contact_ctx {
    map &here;
    Character &you;
    field_entry &cur;
    bool inside = false;
    bool skip_rest = false;
};

struct mon_field_contact_ctx {
    map &here;
    monster &z;
    field_entry &cur;
    int dam = 0;
    bool early_return = false;
};

const ccb::sim::map::FieldRuleRegistry &contact_field_registry();
} // namespace map_field_processing

#endif // CATA_SRC_DOMAINS_MAP_MAP_FIELD_INTERNAL_H

#include "domains/movement/grappling.h"
#include "domains/movement/movement_system.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/game_internal.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/systems/game_constants.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

#include "domains/movement/movement_walk_feedback.h"

namespace ccb::domains::movement
{
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );

void report_slow_walk( Character &who, map &here, const tripoint_bub_ms &pos,
                       const tripoint_bub_ms &dest_loc, const int mcost_from )
{
    const optional_vpart_position vp_here = here.veh_at( pos );
    const optional_vpart_position vp_there = here.veh_at( dest_loc );
    const int mcost_to = here.move_cost( dest_loc );
    const bool fungus = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos ) ||
                        here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, dest_loc );
    const bool slowed = ( ( !who.has_proficiency( proficiency_prof_parkour ) && ( mcost_to > 2 ||
                            mcost_from > 2 ) ) ||
                          mcost_to > 4 || mcost_from > 4 ) ||
                        ( !who.has_trait( trait_M_IMMUNE ) && fungus );
    if( !slowed || who.is_mounted() ) {
        return;
    }
    const bool dest_slower = mcost_to >= mcost_from;
    const optional_vpart_position &vp = dest_slower ? vp_there : vp_here;
    const tripoint_bub_ms &tile = dest_slower ? dest_loc : pos;
    const char *msg = dest_slower ? _( "Moving onto this %s is slow!" )
                      : _( "Moving off of this %s is slow!" );
    if( auto displayed_part = vp.part_displayed() ) {
        who.add_msg_if_player( m_warning, msg, displayed_part->part().name() );
        if( who.world() != nullptr && who.world()->primary_avatar() == &who ) {
            sfx::do_obstacle( who.world(), displayed_part->part().info().id.str() );
        }
    } else {
        who.add_msg_if_player( m_warning, msg, here.name( tile ) );
        if( who.world() != nullptr && who.world()->primary_avatar() == &who ) {
            sfx::do_obstacle( who.world(), here.has_furn( tile ) ? here.furn( tile ).id().str()
                              : here.ter( tile ).id().str() );
        }
    }
}

void draw_sprint_trail( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &pos,
                        const tripoint_bub_ms &oldpos )
{
    if( !options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                            "ANIMATIONS" ) ) {
        return;
    }
    const char *anim_id = nullptr;
    const char *glyph = nullptr;
    if( pos.y() < oldpos.y() ) {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_nw";
            glyph = "\\";
        } else if( pos.x() == oldpos.x() ) {
            anim_id = "run_n";
            glyph = "|";
        } else {
            anim_id = "run_ne";
            glyph = "/";
        }
    } else if( pos.y() == oldpos.y() ) {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_w";
            glyph = "-";
        } else {
            anim_id = "run_e";
            glyph = "-";
        }
    } else {
        if( pos.x() < oldpos.x() ) {
            anim_id = "run_sw";
            glyph = "/";
        } else if( pos.x() == oldpos.x() ) {
            anim_id = "run_s";
            glyph = "|";
        } else {
            anim_id = "run_se";
            glyph = "\\";
        }
    }
    ccb::internal::game_split::draw_sprint_trail_anim( oldpos, anim_id, glyph );
}

}

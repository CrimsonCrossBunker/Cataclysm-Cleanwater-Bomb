#include "domains/character/character_internal.h"
#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scent_map.h"
#include "sim/world/world_runtime.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"


static const bionic_id bio_targeting( "bio_targeting" );
static const bionic_id bio_ups( "bio_ups" );
static const character_modifier_id character_modifier_bleed_staunch_mod( "bleed_staunch_mod" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_subaquatic_sonar( "subaquatic_sonar" );
static const fault_id fault_bionic_salvaged( "fault_bionic_salvaged" );
static const itype_id itype_UPS( "UPS" );
static const itype_id itype_fire( "fire" );
static const itype_id itype_human_sample( "human_sample" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const quality_id qual_DRILL( "DRILL" );
static const quality_id qual_HAMMER( "HAMMER" );
static const quality_id qual_SCREW( "SCREW" );

units::energy ccb::domains::character::available_ups( const Character &char_self )
{
    units::energy available_charges = 0_kJ;

    if( char_self.is_mounted() && char_self.body_state().mounted_creature.get()->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        auto *mons = char_self.body_state().mounted_creature.get();
        available_charges += units::from_kilojoule( static_cast < std::int64_t >
            ( mons->battery_item->ammo_remaining( ) ) );
    }

    bool has_bio_powered_ups = false;
    ccb::domains::character::cache_visit_items_with( char_self,  flag_IS_UPS, [&has_bio_powered_ups]( const item_location & it ) {
        if( it->has_flag( flag_USES_BIONIC_POWER ) && !has_bio_powered_ups ) {
            has_bio_powered_ups = true;
        }
    } );
    if( ccb::domains::character::has_active_bionic( char_self,  bio_ups ) || has_bio_powered_ups ) {
        available_charges += char_self.get_power_level();
    }

    ccb::domains::character::cache_visit_items_with( char_self,  flag_IS_UPS, [&available_charges]( const item_location & it ) {
        if( ccb::domains::items::uses_energy( *(it) ) ) {
            available_charges += ccb::domains::items::energy_remaining( *(it),  nullptr );
            return;
        }
        available_charges += units::from_kilojoule( static_cast < std::int64_t >
            ( it->ammo_remaining( ) ) );
    } );

    return available_charges;
}

units::energy ccb::domains::character::consume_ups( Character &char_self,  units::energy qty, const int radius )
{
    const units::energy wanted_qty = qty;

    // UPS from mounted mech
    if( qty != 0_kJ && char_self.is_mounted() && char_self.body_state().mounted_creature.get()->has_flag( mon_flag_RIDEABLE_MECH ) &&
        char_self.body_state().mounted_creature.get()->battery_item ) {
        auto *mons = char_self.body_state().mounted_creature.get();
        qty -= mons->use_mech_power( qty );
    }

    // UPS from bionic
    bool has_bio_powered_ups = false;
    ccb::domains::character::cache_visit_items_with( char_self,  flag_IS_UPS, [&has_bio_powered_ups]( const item_location & it ) {
        if( it->has_flag( flag_USES_BIONIC_POWER ) && !has_bio_powered_ups ) {
            has_bio_powered_ups = true;
        }
    } );
    if( qty != 0_kJ && ccb::domains::character::has_power( char_self ) && ( ccb::domains::character::has_active_bionic( char_self,  bio_ups ) || has_bio_powered_ups ) ) {
        units::energy bio = std::min( char_self.get_power_level(), qty );
        ccb::domains::character::mod_power_level( char_self,  -bio );
        qty -= std::min( qty, bio );
    }

    // UPS from inventory
    if( qty != 0_kJ ) {
        ccb::domains::character::cache_visit_items_with( char_self,  flag_IS_UPS, [&char_self, &qty]( item_location & it ) {
            if( it->is_tool() && it->type->tool->fuel_efficiency >= 0 ) {
                qty -= ccb::domains::items::energy_consume( *(it),  qty, tripoint_bub_ms::zero, nullptr,
                                           it->type->tool->fuel_efficiency );
            } else if( !ccb::domains::items::uses_energy( *(it) ) ) {
                const int charges = divide_round_up( units::to_millijoule( qty ),
                                                     units::to_millijoule( 1_kJ ) );
                qty -= std::min( qty, ccb::domains::items::ammo_consume( *(it),  charges, char_self.pos_bub(), nullptr ) * 1_kJ );
            } else {
                qty -= ccb::domains::items::energy_consume( *(it),  qty, tripoint_bub_ms::zero, nullptr );
            }
        } );
    }

    // UPS from nearby map
    if( qty != 0_kJ && radius > 0 ) {
        map &here = ( char_self.world() != nullptr &&
                      char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                    g->runtime().current_map();
        qty -= ccb::domains::maps::consume_ups( here,  char_self.pos_bub(), radius, qty );
    }

    return wanted_qty - qty;
}

std::list < item > Character::use_charges( const itype_id &what, int qty, const int radius,
        const std::function < bool( const item & ) > &filter, bool in_tools )
{
    std::list < item > res;
    temp_crafting_inventory inv = crafting_inventory( pos_bub(), radius, true );

    if( qty <= 0 ) {
        return res;
    }

    if( what == itype_fire ) {
        ccb::domains::character::use_fire( *this,  qty );
        return res;

    } else if( what == itype_UPS ) {
        // Fairly sure that nothing comes here. But handle it anyways.
        debugmsg( _( "This UPS use needs updating.  Create issue on github." ) );
        ccb::domains::character::consume_ups( *this,  units::from_kilojoule( static_cast < std::int64_t >( qty ) ), radius );
        return res;
    }

    std::vector < item * > del;

    bool has_tool_with_UPS = false;
    // Detection of UPS tool
    inv.visit_items( [ &what, &qty, &has_tool_with_UPS, &filter]( item * e, item * ) {
        if( filter( *e ) && e->typeId() == what && e->has_flag( flag_USE_UPS ) ) {
            has_tool_with_UPS = true;
            return VisitResponse::ABORT;
        }
        return qty > 0 ? VisitResponse::NEXT : VisitResponse::ABORT;
    } );

    if( radius >= 0 ) {
        map &here = ( world() != nullptr &&
                      world()->active_map_context() != nullptr ) ? world()->current_map() :
                    g->runtime().current_map();
        here.use_charges( pos_bub(), radius, what, qty, filter, nullptr, in_tools );
    }
    if( qty > 0 ) {
        visit_items( [this, &what, &qty, &res, &del, &filter, &in_tools]( item * e,
        item * parent ) {
            // Only roots: this callback sees every descendant, and item::use_charges
            // descends again, so a reserved root must prune its subtree here.
            if( parent == nullptr && craft_reservation::contains_reserved( *e ) ) {
                return VisitResponse::SKIP;
            }
            if( e->use_charges( what, qty, res, pos_bub(), filter, this, in_tools ) ) {
                del.push_back( e );
            }
            return qty > 0 ? VisitResponse::NEXT : VisitResponse::ABORT;
        } );
    }

    for( item *e : del ) {
        remove_item( *e );
    }

    if( has_tool_with_UPS ) {
        ccb::domains::character::consume_ups( *this,  units::from_kilojoule( static_cast < std::int64_t >( qty ) ), radius );
    }
    invalidate_inventory_validity_cache();

    return res;
}

std::list < item > Character::use_charges( const itype_id &what, int qty,
        const std::function < bool( const item & ) > &filter )
{
    return use_charges( what, qty, -1, filter );
}

void ccb::domains::character::clear_moncams( Character &char_self )
{
    char_self.body_state().moncams.clear();
}

void ccb::domains::character::remove_moncam( Character &char_self,  const mtype_id &moncam_id )
{
    char_self.body_state().moncams.erase( moncam_id );
}

void ccb::domains::character::add_moncam( Character &char_self,  const std::pair < mtype_id, int > &moncam )
{
    char_self.body_state().moncams.insert( moncam );
}

void ccb::domains::character::set_moncams( Character &char_self,  std::map < mtype_id, int > nmoncams )
{
    char_self.body_state().moncams = std::move( nmoncams );
}

std::map < mtype_id, int > const &ccb::domains::character::get_moncams( const Character &char_self )
{
    return char_self.body_state().moncams;
}

Character::moncam_cache_t ccb::domains::character::get_active_moncams( const Character &char_self )
{
    Character::moncam_cache_t ret;
    for( monster const &mon : g->all_monsters() ) {
        for( const std::pair < const mtype_id, int > &moncam : ccb::domains::character::get_moncams( char_self ) ) {
            if( mon.type->id == moncam.first && mon.friendly != 0 &&
                rl_dist( ( char_self.world() != nullptr ? char_self.world()->u() :
                           g->runtime().u() ).pos_abs(), mon.pos_abs() ) < moncam.second ) {
                ret.insert( { &mon, mon.pos_abs() } );
            }
        }
    }
    return ret;
}

void ccb::domains::character::use_fire( Character &char_self,  const int quantity )
{
    //Okay, so checks for nearby fires first,
    //then held lit torch or candle, bionic tool/lighter/laser
    //tries to use 1 charge of lighters, matches, flame throwers
    //If there is enough power, will use power of one activation of the bio_lighter, bio_tools and bio_laser
    // (home made, military), hotplate, welder in that order.
    // bio_lighter, bio_laser, bio_tools, has_active_bionic("bio_tools"

    const map &here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                      g->runtime().current_map();
    if( ccb::domains::maps::has_nearby_fire( here,  char_self.pos_bub() ) ) {
        return;
    }
    if( char_self.cache_has_item_with( flag_FIRE ) ) {
        return;
    }

    const item firestarter = ccb::domains::character::find_firestarter_with_charges( char_self,  quantity );
    if( firestarter.is_null() ) {
        return;
    }
    if( firestarter.type->has_flag( flag_USES_BIONIC_POWER ) ) {
        ccb::domains::character::mod_power_level( char_self,  -quantity * 5_kJ );
        return;
    }
    if( ccb::domains::items::ammo_sufficient( firestarter,  (&char_self), quantity ) ) {
        char_self.use_charges( firestarter.typeId(), quantity );
        return;
    }
}

ret_val < crush_tool_type > ccb::domains::character::can_crush_frozen_liquid( const Character &char_self,  item_location const &loc )
{
    crush_tool_type tool_type = CRUSH_NO_TOOL;
    bool success = false;
    if( !loc.has_parent() || !loc.parent_pocket()->get_pocket_data()->rigid ) {
        tool_type = CRUSH_HAMMER;
        success = char_self.has_quality( qual_HAMMER );
    } else {
        bool enough_quality = false;
        tool_type = CRUSH_DRILL_OR_HAMMER_AND_SCREW;
        if( char_self.has_quality( qual_DRILL ) ) {
            enough_quality = true;
        } else if( char_self.has_quality( qual_HAMMER ) && char_self.has_quality( qual_SCREW ) ) {
            int num_hammer_tools = 0;
            int num_screw_tools = 0;
            int num_both_tools = 0;
            for( item_location &tool : const_cast < Character * >( (&char_self) )->all_items_loc() ) {
                bool can_hammer = false;
                bool can_screw = false;
                if( ccb::domains::items::has_quality_nonrecursive( *(tool),  qual_HAMMER ) ) {
                    can_hammer = true;
                    num_hammer_tools++;
                }
                if( ccb::domains::items::has_quality_nonrecursive( *(tool),  qual_SCREW ) ) {
                    can_screw = true;
                    num_screw_tools++;
                }
                if( can_hammer && can_screw ) {
                    num_both_tools++;
                }
            }
            if( num_hammer_tools > 0 && num_screw_tools > 0 &&
                // Only one tool that fulfils both requirements: can't hammer itself
                !( num_hammer_tools == 1 && num_screw_tools == 1 && num_both_tools == 1 ) ) {
                enough_quality = true;
            }
        }
        success = enough_quality;
    }
    if( success ) {
        return ret_val < crush_tool_type >::make_success( tool_type );
    } else {
        return ret_val < crush_tool_type >::make_failure( tool_type,
                _( "You don't have the tools to crush frozen liquids." ) );
    }
}

void ccb::domains::character::place_corpse( Character &char_self,  map *here )
{
    //If the character/NPC is on a distant mission, don't drop their their gear when they die since they still have a local pos
    if( !char_self.identity().death_drops ) {
        return;
    }
    const time_point now = calendar::now( char_self.world() );
    std::vector < item * > tmp = char_self.inv_dump();
    item body = item::make_corpse( mtype_id::NULL_ID(), now, char_self.get_name() );
    ccb::domains::items::set_item_temperature( body,  units::from_celsius( 37 ) );
    for( item *itm : tmp ) {
        ccb::domains::items::force_insert_item( body,  *itm, pocket_type::CONTAINER );
    }
    // One sample, as you would get from dissecting any other human.
    body.put_in( item( itype_human_sample ), pocket_type::CORPSE );

    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        if( item::type_is_defined( bio.info().itype() ) ) {
            item cbm( bio.info().itype(), now );
            cbm.set_flag( flag_FILTHY );
            cbm.set_flag( flag_NO_STERILE );
            cbm.set_flag( flag_NO_PACKED );
            ccb::domains::items::set_fault( cbm,  fault_bionic_salvaged, false, nullptr, true );
            body.put_in( cbm, pocket_type::CORPSE );
        }
    }

    here->add_item_or_charges( char_self.pos_bub( *here ), body );
}

void ccb::domains::character::place_corpse( Character &char_self,  const tripoint_abs_omt &om_target )
{
    ccb::sim::WorldRuntime *rt = char_self.world() != nullptr ? char_self.world() :
                                 ( g != nullptr ? &g->runtime() : nullptr );
    tinymap bay( rt );
    bay.load( om_target, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *bay.cast_to_map() );
    point_omt_ms fin = rng_map_point < point_omt_ms > ( 1 );
    // This makes no sense at all. It may find a random tile without furniture, but
    // if the first try to find one fails, it will go through all tiles of the map
    // and essentially select the last one that has no furniture.
    // Q: Why check for furniture? (Check for passable or can-place-items seems more useful.) A: Furniture blocks revival?
    // Q: Why not grep a random point out of all the possible points (e.g. via random_entry)?
    // TODO: fix it, see above.
    if( bay.furn( fin ) != furn_str_id::NULL_ID() ) {
        for( const tripoint_omt_ms &p : bay.points_on_zlevel() ) {
            if( bay.furn( p ) == furn_str_id::NULL_ID() ) {
                fin.x() = p.x();
                fin.y() = p.y();
            }
        }
    }

    const time_point now = calendar::now( char_self.world() );
    std::vector < item * > tmp = char_self.inv_dump();
    item body = item::make_corpse( mtype_id::NULL_ID(), now, char_self.get_name() );
    for( item *itm : tmp ) {
        ccb::domains::items::force_insert_item( body,  *itm, pocket_type::CONTAINER );
    }
    // One sample, as you would get from dissecting any other human.
    body.put_in( item( itype_human_sample ), pocket_type::CORPSE );

    for( const bionic &bio : *char_self.body_state().my_bionics ) {
        const itype_id &bio_itype = bio.info().itype();
        if( item::type_is_defined( bio_itype ) ) {
            body.put_in( item( bio_itype, now ), pocket_type::CORPSE );
        }
    }

    bay.add_item_or_charges( fin, body );
}

void ccb::domains::character::echo_pulse( Character &char_self )
{
    map &here = ( char_self.world() != nullptr &&
                  char_self.world()->active_map_context() != nullptr ) ? char_self.world()->current_map() :
                g->runtime().current_map();
    int echo_volume = 0;
    int pulse_range = 10;
    // Sound travels farther underwater
    if( char_self.has_effect( effect_subaquatic_sonar ) && char_self.is_underwater() ) {
        pulse_range = 16;
        sounds::sound( char_self.pos_bub(), 5, sounds::sound_t::movement, _( "boop." ), true,
                       "none", "none" );
    } else if( !char_self.has_effect( effect_subaquatic_sonar ) && char_self.is_underwater() ) {
        char_self.add_msg_if_player( m_warning, _( "You can't echolocate underwater!" ) );
        return;
    } else {
        sounds::sound( char_self.pos_bub(), 5, sounds::sound_t::movement, _( "chirp." ), true,
                       "none", "none" );
    }
    for( tripoint_bub_ms origin : points_in_radius( char_self.pos_bub(), pulse_range ) ) {
        if( here.move_cost( origin ) == 0 && here.sees( char_self.pos_bub(), origin, pulse_range, false ) ) {
            sounds::sound( origin, 5, sounds::sound_t::sensory, _( "clack." ), true,
                           "none", "none" );
            // This only counts obstacles which can be moved through, so the echo is pretty quiet.
        } else if( ccb::internal::character_split::is_obstacle( origin ) &&
                   here.sees( char_self.pos_bub(), origin, pulse_range, false ) ) {
            sounds::sound( origin, 1, sounds::sound_t::sensory, _( "click." ), true,
                           "none", "none" );
        }
        const trap &tr = here.tr_at( origin );
        if( !ccb::domains::character::knows_trap( char_self,  origin ) && tr.detected_by_echolocation() ) {
            const std::string direction = direction_name( direction_from( char_self.pos_bub(), origin ) );
            char_self.add_msg_if_player( m_warning, _( "You detect a %1$s to the %2$s!" ),
                                         tr.name(), direction );
            ccb::domains::character::add_known_trap( char_self,  origin, tr );
        }
        Creature *critter = ( *( char_self.world() != nullptr ? *char_self.world() :
                                 g->runtime() ).creatures() ).creature_at( origin, true );
        if( critter && here.sees( char_self.pos_bub(), origin, pulse_range, false ) ) {
            switch( critter->get_size() ) {
                case creature_size::tiny:
                    echo_volume = 1;
                    break;
                case creature_size::small:
                    echo_volume = 2;
                    break;
                case creature_size::medium:
                    echo_volume = 3;
                    break;
                case creature_size::large:
                    echo_volume = 4;
                    break;
                case creature_size::huge:
                    echo_volume = 5;
                    break;
                case creature_size::num_sizes:
                    debugmsg( "ERROR: Invalid Creature size class." );
                    break;
            }
            // Some monsters are harder to get a read on
            if( critter->has_flag( mon_flag_PLASTIC ) ) {
                echo_volume -= std::max( 1, 1 );
            }
            if( critter->has_flag( mon_flag_HARDTOSHOOT ) ) {
                echo_volume -= std::max( 1, 1 );
            }
            const char *echo_string = nullptr;
            // bio_targeting has a visual HUD and automatically interprets the raw audio data,
            // but only for electronic SONAR. Its designers didn't anticipate bat mutations
            if( char_self.has_bionic( bio_targeting ) && char_self.has_effect( effect_subaquatic_sonar ) ) {
                switch( echo_volume ) {
                    case 1:
                        echo_string = _( "Target [Tiny]." );
                        break;
                    case 2:
                        echo_string = _( "Target [Small]." );
                        break;
                    case 3:
                        echo_string = _( "Target [Medium]." );
                        break;
                    case 4:
                        echo_string = _( "Warning!  Target [Large]." );
                        break;
                    case 5:
                        echo_string = _( "Warning!  Target [Huge]." );
                        break;
                    default:
                        debugmsg( "ERROR: Invalid echo string." );
                        break;
                }
            } else if( !char_self.has_bionic( bio_targeting ) && char_self.has_effect( effect_subaquatic_sonar ) ) {
                switch( echo_volume ) {
                    case 1:
                        echo_string = _( "tick." );
                        break;
                    case 2:
                        echo_string = _( "pii." );
                        break;
                    case 3:
                        echo_string = _( "ping." );
                        break;
                    case 4:
                        echo_string = _( "pong." );
                        break;
                    case 5:
                        echo_string = _( "bloop." );
                        break;
                    default:
                        debugmsg( "ERROR: Invalid echo string." );
                        break;
                }
            } else {
                switch( echo_volume ) {
                    case 1:
                        echo_string = _( "ch." );
                        break;
                    case 2:
                        echo_string = _( "chk." );
                        break;
                    case 3:
                        echo_string = _( "chhk." );
                        break;
                    case 4:
                        echo_string = _( "chkch." );
                        break;
                    case 5:
                        echo_string = _( "chkchh." );
                        break;
                    default:
                        debugmsg( "ERROR: Invalid echo string." );
                        break;
                }
            }
            // It's not moving. Must be an obstacle
            if( critter->has_flag( mon_flag_IMMOBILE ) ||
                critter->has_flag( json_flag_CANNOT_MOVE ) ) {
                echo_string = _( "click." );
            }
            sounds::sound( origin, echo_volume, sounds::sound_t::sensory, _( echo_string ), false,
                           "none", "none" );
        }
    }
}

bodypart_id ccb::domains::character::most_staunchable_bp( Character &char_self )
{
    int max;
    return ccb::domains::character::most_staunchable_bp( char_self,  max );
}

bodypart_id ccb::domains::character::most_staunchable_bp( Character &char_self,  int &max_staunch )
{
    // Calculate max staunchable bleed level
    // Top out at 10 intensity for base, unencumbered survivors
    max_staunch = 10;
    max_staunch *= ccb::domains::character::get_modifier( char_self,  character_modifier_bleed_staunch_mod );
    add_msg_debug( debugmode::DF_CHARACTER, "Staunch limit after limb score modifier %d", max_staunch );

    // +5 bonus if you know your first aid
    if( char_self.has_proficiency( proficiency_prof_wound_care ) ||
        char_self.has_proficiency( proficiency_prof_wound_care_expert ) ) {
        max_staunch += 5;
        add_msg_debug( debugmode::DF_CHARACTER, "Wound care proficiency found, new limit %d", max_staunch );
    }

    int num_broken_arms = char_self.get_num_broken_body_parts_of_type( bp_type::arm );
    int num_arms = char_self.get_num_body_parts_of_type( bp_type::arm );

    // Don't warn about encumbrance if your arms are broken
    if( num_broken_arms ) {
        // Handle multiple arms
        max_staunch *= ( 1.0f - num_broken_arms / static_cast < float >( num_arms ) );
        add_msg_debug( debugmode::DF_CHARACTER, "%d out of %d arms broken, staunch limit %d",
                       num_broken_arms, num_arms, max_staunch );
    }

    int most = 0;
    int intensity = 0;
    bodypart_id bp_id = bodypart_str_id::NULL_ID();
    for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
        intensity = char_self.get_effect_int( effect_bleed, bp );
        // Staunching a bleeding on one of your arms is hard (handle multiple arms)
        if( bp->has_type( bp_type::arm ) ) {
            intensity /= ( 1.0f - 1.0f / num_arms );
        }
        // Tourniquets make staunching easier, letting you treat arterial bleeds on your legs
        if( char_self.worn_with_flag( flag_TOURNIQUET, bp ) ) {
            intensity /= 2;
        }
        if( most < char_self.get_effect_int( effect_bleed, bp ) && intensity <= max_staunch ) {
            // Don't use intensity here, we might have increased it for the arm penalty
            most = char_self.get_effect_int( effect_bleed, bp );
            bp_id = bp;
        }
    }
    add_msg_debug( debugmode::DF_CHARACTER,
                   "Selected %s to staunch (base intensity %d, modified intensity %d)", bp_id->name, intensity, most );

    return bp_id;
}

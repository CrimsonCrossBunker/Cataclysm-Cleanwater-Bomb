#include "domains/iuse/iuse_actor.h"


#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <stdexcept>
#include <functional>
#include <memory>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const efftype_id effect_pet( "pet" );
static const itype_id itype_char_smoker( "char_smoker" );
static const quality_id qual_MOP( "MOP" );

using namespace ccb::internal::iuse_split;

std::unique_ptr<iuse_actor> place_monster_iuse::clone() const
{
    return std::make_unique<place_monster_iuse>( *this );
}

void place_monster_iuse::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "monster_id", mtypeid );
    optional( obj, false, "friendly_msg", friendly_msg );
    optional( obj, false, "hostile_msg", hostile_msg );
    optional( obj, false, "difficulty", difficulty, 0 );
    optional( obj, false, "moves", moves, 100 );
    optional( obj, false, "place_randomly", place_randomly, false );
    optional( obj, false, "is_pet", is_pet, false );
    optional( obj, false, "need_charges", need_charges, numeric_bound_reader{ 0 }, 0 );

    optional( obj, false, "skills", skills );
}

std::optional<int> place_monster_iuse::use( Character *p, item &it, map *here,
        const tripoint_bub_ms & ) const
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    if( !here || !here->is_reality_bubble() ) { // Because of the map usage below
        debugmsg( "Not supported for maps other than the reality bubble" );
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world =
        p->world() != nullptr ? p->world() : here->world();
    if( world == nullptr ) {
        throw std::logic_error( "place_monster_iuse::use requires active world runtime" );
    }

    if( it.ammo_remaining( ) < need_charges ) {
        p->add_msg_if_player( m_info, _( "This requires %d charges to activate." ), need_charges );
        return std::nullopt;
    }

    shared_ptr_fast<monster> newmon_ptr = make_shared_fast<monster>( mtypeid );
    monster &newmon = *newmon_ptr;
    newmon.bind_world( world );
    newmon.init_from_item( it );
    if( place_randomly ) {
        // place_critter_around returns the same pointer as its parameter (or null)
        if( !ccb::domains::game::place_critter_around( *world, newmon_ptr, p->pos_bub( *here ), 1 ) ) {
            p->add_msg_if_player( m_info, _( "There is no adjacent square to release the %s in!" ),
                                  newmon.name() );
            return std::nullopt;
        }
    } else {
        const std::string query = string_format( _( "Place the %s where?" ), newmon.name() );
        const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active(
                    world, ccb::protocol::ChoiceSpec::target_coord( "iuse_actor::place_monster", query ) );
        if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
            return std::nullopt;
        }
        const tripoint_bub_ms place_pos = here->get_bub( tripoint_abs_ms(
                                              pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );
        // place_critter_at returns the same pointer as its parameter (or null)
        if( !ccb::domains::game::place_critter_at( *world, newmon_ptr, place_pos ) ) {
            p->add_msg_if_player( m_info, _( "You can't place a %s there." ), newmon.name() );
            return std::nullopt;
        }
    }
    // Uses the moves specified by iuse_actor's definition
    p->mod_moves( -moves );

    newmon.ammo = newmon.type->starting_ammo;
    if( !newmon.has_flag( mon_flag_INTERIOR_AMMO ) ) {
        for( std::pair<const itype_id, int> &amdef : newmon.ammo ) {
            item ammo_item( amdef.first, calendar::turn_zero );
            const int available = p->charges_of( amdef.first );
            if( available == 0 ) {
                amdef.second = 0;
                p->add_msg_if_player( m_info,
                                      _( "If you had standard factory-built %1$s bullets, you could load the %2$s." ),
                                      ammo_item.type_name( 2 ), newmon.name() );
                continue;
            }
            // Don't load more than the default from the monster definition.
            ammo_item.charges = std::min( available, amdef.second );
            p->use_charges( amdef.first, ammo_item.charges );
            //~ First %s is the ammo item (with plural form and count included), second is the monster name
            p->add_msg_if_player( n_gettext( "You load %1$d x %2$s round into the %3$s.",
                                             "You load %1$d x %2$s rounds into the %3$s.", ammo_item.charges ),
                                  ammo_item.charges, ammo_item.type_name( ammo_item.charges ),
                                  newmon.name() );
            amdef.second = ammo_item.charges;
        }
    }

    float skill_offset = 0;
    for( const skill_id &sk : skills ) {
        skill_offset += p->get_skill_level( sk ) / 2.0f;
    }
    /** @EFFECT_INT increases chance of a placed turret being friendly */
    if( difficulty < 0 ||
        ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0,
                                 p->get_int() / 2 ) + skill_offset < ccb::sim::random::range( ( p != nullptr ? p->world() :
                                         nullptr ),  0, difficulty ) ) {
        if( hostile_msg.empty() ) {
            p->add_msg_if_player( m_bad, _( "You deploy the %s wrong.  It is hostile!" ), newmon.name() );
        } else {
            p->add_msg_if_player( m_bad, "%s", hostile_msg );
        }
    } else {
        if( friendly_msg.empty() ) {
            p->add_msg_if_player( m_warning, _( "You deploy the %s." ), newmon.name() );
        } else {
            p->add_msg_if_player( m_warning, "%s", friendly_msg );
        }
        newmon.friendly = -1;
        if( is_pet ) {
            newmon.add_effect( effect_pet, 1_turns, true );
        }
    }
    return 1;
}

std::unique_ptr<iuse_actor> place_npc_iuse::clone() const
{
    return std::make_unique<place_npc_iuse>( *this );
}

void place_npc_iuse::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "npc_class_id", npc_class_id );
    optional( obj, false, "summon_msg", summon_msg );
    optional( obj, false, "moves", moves, 100 );
    optional( obj, false, "place_randomly", place_randomly, false );
}

std::optional<int> place_npc_iuse::use( Character *p, item &, map *here,
                                        const tripoint_bub_ms & ) const
{
    if( p == nullptr || here == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world =
        p->world() != nullptr ? p->world() : here->world();
    if( world == nullptr || world->creatures() == nullptr ) {
        throw std::logic_error( "place_npc_iuse::use requires active world creatures" );
    }
    tripoint_bub_ms npc_origin = p->pos_bub( *here );
    if( !place_randomly ) {
        const ccb::protocol::ChoiceAnswer *const npc_ans = ccb::sim::ChoiceSession::query_active(
                    world, ccb::protocol::ChoiceSpec::target_coord(
                        "iuse_actor::place_npc", _( "Place NPC where?" ) ) );
        if( npc_ans && !npc_ans->cancelled && npc_ans->target_coord ) {
            npc_origin = here->get_bub( tripoint_abs_ms(
                                            npc_ans->target_coord->x, npc_ans->target_coord->y, npc_ans->target_coord->z ) );
        }
    }
    const tripoint_range<tripoint_bub_ms> target_range = points_in_radius( npc_origin,
            place_randomly ? radius : 0 );

    const std::optional<tripoint_bub_ms> target_pos =
    random_point( world, target_range, [here, world]( const tripoint_bub_ms & t ) {
        return here->passable_through( t ) &&
               !world->creatures()->creature_at( t );
    } );

    if( !target_pos.has_value() ) {
        p->add_msg_if_player( m_info, _( "There is no square to spawn NPC in!" ) );
        return std::nullopt;
    }

    here->place_npc( target_pos.value().xy(), npc_class_id );
    p->mod_moves( -moves );
    p->add_msg_if_player( m_info, "%s", summon_msg );
    return 1;
}

std::unique_ptr<iuse_actor> deploy_furn_actor::clone() const
{
    return std::make_unique<deploy_furn_actor>( *this );
}

void deploy_furn_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    std::vector<std::string> can_function_as;
    const furn_t &the_furn = furn_type.obj();
    const std::string furn_name = the_furn.name();

    if( the_furn.workbench ) {
        can_function_as.emplace_back( _( "a <info>crafting station</info>" ) );
    }
    if( the_furn.has_flag( ter_furn_flag::TFLAG_BUTCHER_EQ ) ) {
        can_function_as.emplace_back(
            _( "a place to hang <info>corpses for butchering</info>" ) );
    }
    if( the_furn.has_flag( ter_furn_flag::TFLAG_FLAT_SURF ) ) {
        can_function_as.emplace_back(
            _( "a flat surface to <info>butcher</info> onto or <info>eat meals</info> from" ) );
    }
    if( the_furn.has_flag( ter_furn_flag::TFLAG_CAN_SIT ) ) {
        can_function_as.emplace_back( _( "a place to <info>sit</info>" ) );
    }
    if( the_furn.has_flag( ter_furn_flag::TFLAG_HIDE_PLACE ) ) {
        can_function_as.emplace_back( _( "a place to <info>hide</info>" ) );
    }
    if( the_furn.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER ) ) {
        can_function_as.emplace_back( _( "a safe place to <info>contain a fire</info>" ) );
    }
    if( the_furn.crafting_pseudo_item == itype_char_smoker ) {
        can_function_as.emplace_back( _( "a place to <info>smoke or dry food</info> for preservation" ) );
    }

    if( can_function_as.empty() ) {
        dump.emplace_back( "DESCRIPTION",
                           string_format( _( "Can be <info>activated</info> to deploy as furniture (<stat>%s</stat>)." ),
                                          furn_name ) );
    } else {
        std::string furn_usages = enumerate_as_string( can_function_as, enumeration_conjunction::or_ );
        dump.emplace_back( "DESCRIPTION",
                           string_format(
                               _( "Can be <info>activated</info> to deploy as furniture (<stat>%s</stat>), which can then be used as %s." ),
                               furn_name, furn_usages ) );
    }
}

void deploy_furn_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "furn_type", furn_type );
}

static ret_val<tripoint_bub_ms> check_deploy_square( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos )
{
    if( ccb::domains::character::cant_do_mounted( *( p ) ) ) {
        return ret_val<tripoint_bub_ms>::make_failure( pos );
    }
    ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr )
        ? p->world()
        : ( here != nullptr ? here->world() : nullptr );
    tripoint_bub_ms pnt( pos );
    if( pos == p->pos_bub( *here ) ) {
        const ccb::protocol::ChoiceAnswer *const dep_ans = ccb::sim::ChoiceSession::query_active(
                    world, ccb::protocol::ChoiceSpec::target_coord(
                        "iuse_actor::deploy_furn", _( "Deploy where?" ) ) );
        if( dep_ans && !dep_ans->cancelled && dep_ans->target_coord ) {
            pnt = here->get_bub( tripoint_abs_ms(
                                     dep_ans->target_coord->x, dep_ans->target_coord->y, dep_ans->target_coord->z ) );
        } else {
            return ret_val<tripoint_bub_ms>::make_failure( pos );
        }
    }

    if( pnt == p->pos_bub( *here ) ) {
        return ret_val<tripoint_bub_ms>::make_failure( pos,
                _( "You attempt to become one with the %s.  It doesn't work." ), it.tname() );
    }

    tripoint_bub_ms where = pnt;
    tripoint_bub_ms below = pnt + tripoint::below;
    while( ccb::domains::maps::valid_move( *( here ),  where, below, false, true ) ) {
        where += tripoint::below;
        below += tripoint::below;
    }

    const int height = pnt.z() - where.z();
    if( height > 1 && here->has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, pnt ) ) {
        const std::string prompt_msg = string_format(
                                           _( "Deploying %s there will make it fall down %i stories.  Do you still want to deploy it?" ),
                                           it.tname(), height );
        const ccb::protocol::ChoiceAnswer *const height_ans = ccb::sim::ChoiceSession::query_active(
                    world, ccb::protocol::ChoiceSpec::confirm( "iuse_actor::deploy_furn_height", prompt_msg ) );
        if( !height_ans || height_ans->cancelled || !height_ans->confirmed ) {
            return ret_val<tripoint_bub_ms>::make_failure( pos );
        }
    }

    optional_vpart_position veh_there = here->veh_at( pnt );
    if( veh_there.has_value() ) {
        // TODO: check for protrusion+short furniture, wheels+tiny furniture, NOCOLLIDE flag, etc.
        // and/or integrate furniture deployment with construction (which already seems to perform these checks sometimes?)
        return ret_val<tripoint_bub_ms>::make_failure( pos,
                _( "The space under %s is too cramped to deploy a %s in." ),
                veh_there.value().vehicle().disp_name(), it.tname() );
    }

    // For example: dirt = 2, long grass = 3
    if( here->move_cost( pnt ) != 2 && here->move_cost( pnt ) != 3 ) {
        return ret_val<tripoint_bub_ms>::make_failure( pos, _( "You can't deploy a %s there." ),
                it.tname() );
    }

    if( here->has_furn( pnt ) ) {
        return ret_val<tripoint_bub_ms>::make_failure( pos,
                _( "The %s at that location is blocking the %s." ),
                here->furnname( pnt ), it.tname() );
    }

    if( here->has_items( pnt ) ) {
        // Check that there are no other people's belongings in the place where the furniture is placed.
        // Avoid easy theft of NPC items (e.g. carton theft).
        for( item &i : here->i_at( pnt ) ) {
            if( !i.is_owned_by( *p, true ) ) {
                return ret_val<tripoint_bub_ms>::make_failure( pos,
                        _( "You can't deploy the %s on other people's belongings!" ), it.tname() );
            }
        }

        // Check that there is no liquid on the floor.
        // If there is, it needs to be mopped dry with a mop.
        if( ccb::domains::maps::terrain_moppable( *( here ),  pnt ) ) {
            if( world == nullptr ) {
                throw std::logic_error( "deploy_furn_check requires active world runtime" );
            }
            if( p->crafting_inventory().has_quality( qual_MOP ) ) {
                ccb::domains::maps::mop_spills( *( here ),  pnt );
                p->add_msg_if_player( m_info, _( "You mopped up the spill with a nearby mop when deploying a %s." ),
                                      it.tname() );
                p->mod_moves( -to_moves<int>( 15_seconds ) );
            } else {
                return ret_val<tripoint_bub_ms>::make_failure( pos,
                        _( "You need a mop to clean up liquids before deploying the %s." ), it.tname() );
            }
        }
    }

    return ret_val<tripoint_bub_ms>::make_success( pnt );
}

std::optional<int> deploy_furn_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos ) const
{
    ret_val<tripoint_bub_ms> suitable = check_deploy_square( p, it, here, pos );
    if( !suitable.success() ) {
        p->add_msg_if_player( m_info, suitable.str() );
        return std::nullopt;
    }

    here->furn_set( suitable.value(), furn_type, false, false, true );
    ccb::domains::items::spill_contents( it, here, suitable.value() );
    if( it.count_by_charges() && it.count() > 1 ) {
        it.split( 1 );
    } else {
        form_loc( *p, here, pos, it ).remove_item();
    }
    p->mod_moves( -to_moves<int>( 2_seconds ) );
    return 0;
}

std::unique_ptr<iuse_actor> deploy_appliance_actor::clone() const
{
    return std::make_unique<deploy_appliance_actor>( *this );
}

void deploy_appliance_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    dump.emplace_back( "DESCRIPTION",
                       string_format( _( "Can be <info>activated</info> to deploy as an appliance (<stat>%s</stat>)." ),
                                      vpart_appliance_from_item( appliance_base )->name() ) );
}

void deploy_appliance_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "base", appliance_base );
}

std::optional<int> deploy_appliance_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos ) const
{
    ret_val<tripoint_bub_ms> suitable = check_deploy_square( p, it, here, pos );
    if( !suitable.success() ) {
        p->add_msg_if_player( m_info, suitable.str() );
        return std::nullopt;
    }

    ccb::domains::items::spill_contents( it, here, suitable.value() );
    // TODO: Use map aware operation when available
    if( place_appliance( *here, suitable.value(),
                         vpart_appliance_from_item( appliance_base ), *p, it ) ) {
        form_loc( *p, here, pos, it ).remove_item();
        p->mod_moves( -to_moves<int>( 2_seconds ) );
    }
    return 0;
}

std::unique_ptr<iuse_actor> reveal_map_actor::clone() const
{
    return std::make_unique<reveal_map_actor>( *this );
}

namespace
{
class omt_reveal_type_reader : public generic_typed_reader<omt_reveal_type_reader>
{
    public:
        std::pair<std::string, ot_match_type> get_next( const JsonValue &jv ) const {
            if( jv.test_string() ) {
                return std::make_pair( jv.get_string(), ot_match_type::contains );
            }
            if( !jv.test_object() ) {
                jv.throw_error( "Invalid format" );
            }
            JsonObject jo = jv.get_object();
            return std::make_pair( jo.get_string( "om_terrain" ),
                                   jo.get_enum_value<ot_match_type>( "om_terrain_match_type", ot_match_type::contains ) );
        }
};
bool reveal_target_matches( Character &you, const tripoint_abs_omt &center,
                            const std::pair<std::string, ot_match_type> &target,
                            const int search_radius, const int reveal_distance )
{
    if( you.world() == nullptr || you.world()->overmaps() == nullptr ) {
        throw std::logic_error( "reveal_map_actor::reveal_targets requires active overmaps" );
    }
    overmapbuffer &omb = *you.world()->overmaps();
    const auto places = omb.find_all( center, target.first, search_radius, false,
                                      target.second );
    for( const tripoint_abs_omt &place : places ) {
        if( omb.seen( place ) != om_vision_level::full ) {
            you.progression().map_revealed_omts.emplace( place );
        }
        omb.reveal( place, reveal_distance );
    }
    return !places.empty();
}
} // namespace

void reveal_map_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "radius", radius );
    optional( obj, false, "message", message );
    optional( obj, false, "terrain", omt_types, omt_reveal_type_reader{} );
    optional( obj, false, "atlas_jurisdiction", atlas_jurisdiction );
}

void reveal_map_actor::reveal_targets( Character &you, const tripoint_abs_omt &center,
                                       const std::pair<std::string, ot_match_type> &target,
                                       int reveal_distance ) const
{
    reveal_target_matches( you, center, target, radius, reveal_distance );
}

std::optional<int> reveal_map_actor::use( Character *p, item &it, map *,
        const tripoint_bub_ms & ) const
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    if( ccb::domains::items::already_used_by_player( it,  *p ) ) {
        p->add_msg_if_player( _( "There isn't anything new on the %s." ), it.tname() );
        return std::nullopt;
    } else if( p->fine_detail_vision_mod() > 4 && !it.has_flag( flag_CAN_USE_IN_DARK ) ) {
        p->add_msg_if_player( _( "It's too dark to read." ) );
        return std::nullopt;
    }

    if( !atlas_jurisdiction.empty() ) {
        if( !north_america::active( p->world() ) ) {
            return std::nullopt;
        }
        const std::string key = north_america::chart_discovery_key( atlas_jurisdiction );
        if( p->maybe_get_value( key ) ) {
            p->add_msg_if_player( _( "You already have this chart in your atlas." ) );
        } else {
            p->set_value( key, 1 );
            p->add_msg_if_player( m_good, _( "You add the chart to your North America atlas." ) );
        }
        ccb::domains::items::mark_as_used_by_player( it,  *p );
        return 0;
    }

    const tripoint_abs_ms map_pos_ms = it.get_var( "spawn_location", tripoint_abs_ms::invalid );
    city_reference closest_city = city_reference::invalid;
    if( !map_pos_ms.is_invalid() ) {
        if( p->world() == nullptr || p->world()->overmaps() == nullptr ) {
            throw std::logic_error( "reveal_map_actor::use requires active overmaps" );
        }
        const tripoint_abs_omt map_pos_omt = project_to<coords::omt>( map_pos_ms );
        const tripoint_abs_sm map_pos = project_to<coords::sm>( map_pos_omt );
        overmapbuffer &omb = *p->world()->overmaps();
        closest_city = omb.closest_city( map_pos );
    }
    if( closest_city.city == nullptr ) {
        p->add_msg_if_player( _( "The %s is unreadable." ), it.tname() );
        return std::nullopt;
    }

    const tripoint_abs_omt center( project_to<coords::omt>( closest_city.abs_sm_pos ) );

    // Clear highlight on previously revealed OMTs before revealing new ones
    p->progression().map_revealed_omts.clear();
    bool found_any = false;
    for( const auto &omt : omt_types ) {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
            found_any |= reveal_target_matches( *p, tripoint_abs_omt( center.xy(), z ), omt, radius, 0 );
        }
    }

    if( p->progression().map_revealed_omts.empty() ) {
        p->add_msg_if_player( _( "You didn't learn anything new from the %s." ), it.tname() );
        if( !found_any ) {
            // Do not mark the map as used when no matching terrain exists in range.
            return std::nullopt;
        }
    } else if( !message.empty() ) {
        p->add_msg_if_player( m_good, "%s", message );
    }
    ccb::domains::items::mark_as_used_by_player( it,  *p );

    return 0;
}


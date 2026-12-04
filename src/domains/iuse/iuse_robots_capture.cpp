#include "radio_car_control.h"
#include "talker.h"
#include "dialogue.h"
#include "iuse.h"
#include "vehicle_heating.h"

#include "item_activation.h"
#include "remote_vehicle_activity.h"
#include "tool_activity_target.h"

#include <clone_ptr.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "character_action_guard.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "city.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "sim/world/choice_session.h"
#include "crafting.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "damage.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "flexbuffer_json.h"
#include "hacksaw_activity.h"
#include "vehicle_tool_use.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "iteminfo_query.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "memory_fast.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "speech.h"
#include "stomach.h"
#include "string_formatter.h"
#include "teleport.h"
#include "temp_crafting_inventory.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_control.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace

static const efftype_id effect_contacts( "contacts" );
static const efftype_id effect_docile( "docile" );
static const efftype_id effect_transition_contacts( "transition_contacts" );
static const json_character_flag json_flag_CANNOT_USE_COMPUTERS( "CANNOT_USE_COMPUTERS" );
static const json_character_flag json_flag_ENHANCED_VISION( "ENHANCED_VISION" );
static const json_character_flag json_flag_HYPEROPIC( "HYPEROPIC" );
static const skill_id skill_computer( "computer" );
static const species_id species_ROBOT( "ROBOT" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );


bool iuse::robotcontrol_can_target( Character &p, const monster &m )
{
    return !m.is_dead()
           && m.type->in_species( species_ROBOT )
           && m.friendly == 0
           && rl_dist( p.pos_bub(), m.pos_bub() ) <= 10;
}

std::optional<int> iuse::robotcontrol( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = target_map( p );

    bool isComputer = !it->has_flag( flag_MAGICAL );
    int choice = 0;

    const std::vector<std::string> rc_opts = {
        _( "Prepare IFF protocol override" ),
        _( "Set friendly robots to passive mode" ),
        _( "Set friendly robots to combat mode" )
    };
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "iff_override", rc_opts[0], true },
        { "passive", rc_opts[1], true },
        { "combat", rc_opts[2], true },
    };
    if( isComputer ) {
        if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
            p->add_msg_if_player( _( "The %s's batteries are dead." ), it->tname() );
            return std::nullopt;
        }

        if( p->has_trait( trait_ILLITERATE ) ) {
            p->add_msg_if_player( _( "You can't read a computer screen." ) );
            return std::nullopt;
        }

        if( p->has_flag( json_flag_CANNOT_USE_COMPUTERS ) ) {
            p->add_msg_if_player( m_info, _( "You don't have any idea how to operate that." ) );
            return std::nullopt;
        }

        if( p->has_flag( json_flag_HYPEROPIC ) && !p->worn_with_flag( flag_FIX_FARSIGHT ) &&
            !p->has_effect( effect_contacts ) && !p->has_effect( effect_transition_contacts ) &&
            !p->has_flag( json_flag_ENHANCED_VISION ) ) {
            p->add_msg_if_player( m_info,
                                  _( "You'll need to put on reading glasses before you can see the screen." ) );
            return std::nullopt;
        }

        if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
            p->add_msg_if_player( m_bad,
                                  _( "The screen of the %s remains blank." ), it->tname() );
            return std::nullopt;
        }

        const ccb::protocol::ChoiceAnswer *const rc_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::robotcontrol_computer", _( "Welcome to hackPRO!" ), std::move( options ) ) );
        choice = ( rc_ans && !rc_ans->cancelled && rc_ans->selected_index )
                 ? *rc_ans->selected_index : -1;
    } else {
        if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
            p->add_msg_if_player( _( "The %s lacks charge to function." ), it->tname() );
            return std::nullopt;
        }
        const ccb::protocol::ChoiceAnswer *const rc_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse::robotcontrol_magic", _( "You prepare to manipulate nearby robots!" ),
                std::move( options ) ) );
        choice = ( rc_ans && !rc_ans->cancelled && rc_ans->selected_index )
                 ? *rc_ans->selected_index : -1;
    }
    switch( choice ) {
        case 0: { // attempt to make a robot friendly
            // Build a list of all unfriendly robots in range.
            // TODO: change into vector<Creature*>
            std::vector< shared_ptr_fast< monster> > mons;
            std::vector< tripoint_bub_ms > locations;
            for( const monster &candidate : g->all_monsters() ) {
                if( robotcontrol_can_target( *p, candidate ) ) {
                    mons.push_back( g->shared_from( candidate ) );
                    // Show locations of seen robots, center on player if robot is not seen
                    locations.push_back( p->sees( here, candidate ) ? candidate.pos_bub() : p->pos_bub() );
                }
            }
            if( mons.empty() ) {
                p->add_msg_if_player( m_info, _( "No enemy robots in range." ) );
                return 1;
            }
            std::vector<ccb::protocol::ChoiceOption> mon_opts;
            mon_opts.reserve( mons.size() );
            for( std::size_t i = 0; i < mons.size(); ++i ) {
                mon_opts.push_back( { std::to_string( i ), mons[i]->name(), true } );
            }
            const ccb::protocol::ChoiceAnswer *const pick_ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse::robotcontrol_pick_robot", _( "Choose an endpoint to hack." ),
                    std::move( mon_opts ) ) );
            const int picked_idx = ( pick_ans && !pick_ans->cancelled && pick_ans->selected_index )
                                   ? *pick_ans->selected_index : -1;
            if( picked_idx < 0 || static_cast<size_t>( picked_idx ) >= mons.size() ) {
                p->add_msg_if_player( m_info, _( "Never mind" ) );
                return 1;
            }
            const size_t mondex = picked_idx;
            shared_ptr_fast< monster > z = mons[mondex];
            p->add_msg_if_player( _( "You start reprogramming the %s into an ally." ), z->name() );

            /** @EFFECT_INT speeds up hacking preparation */
            /** @EFFECT_COMPUTER speeds up hacking preparation */
            const time_duration move_cost = time_duration::from_moves<int>( std::max( 100,
                1000 - static_cast<int>( p->get_int() * 10 - p->get_skill_level( skill_computer ) * 10 ) ) );
            const int monster_temp_id = ( *( p->world() != nullptr &&
                                             p->world()->creatures() != nullptr ? p->world()->creatures() :
                                             g->runtime().creatures() ) ).temporary_id( *z );
            p->assign_activity( robot_control_activity_actor( move_cost, monster_temp_id ) );

            return 1;
        }
        case 1: { //make all friendly robots stop their purposeless extermination of (un)life.
            p->mod_moves( -to_moves<int>( 1_seconds ) );
            int f = 0; //flag to check if you have robotic allies
            for( monster &critter : g->all_monsters() ) {
                if( critter.friendly != 0 && critter.type->in_species( species_ROBOT ) ) {
                    p->add_msg_if_player( _( "A following %s goes into passive mode." ),
                                          critter.name() );
                    critter.add_effect( effect_docile, 1_turns, true );
                    f = 1;
                }
            }
            if( f == 0 ) {
                p->add_msg_if_player( _( "You aren't commanding any robots." ) );
                return std::nullopt;
            }
            return 1;
        }
        case 2: { //make all friendly robots terminate (un)life with extreme prejudice
            p->mod_moves( -to_moves<int>( 1_seconds ) );
            int f = 0; //flag to check if you have robotic allies
            for( monster &critter : g->all_monsters() ) {
                if( critter.friendly != 0 && critter.has_flag( mon_flag_ELECTRONIC ) ) {
                    p->add_msg_if_player( _( "A following %s goes into combat mode." ),
                                          critter.name() );
                    critter.remove_effect( effect_docile );
                    f = 1;
                }
            }
            if( f == 0 ) {
                p->add_msg_if_player( _( "You aren't commanding any robots." ) );
                return std::nullopt;
            }
            return 1;
        }
    }
    return 0;
}

std::optional<int> iuse::capture_monster_veh( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !it->has_flag( flag_VEHICLE ) ) {
        p->add_msg_if_player( m_info, _( "The %s must be installed in a vehicle before being loaded." ),
                              it->tname() );
        return std::nullopt;
    }
    capture_monster_act( p, it, pos );
    return 0;
}

bool ccb::domains::items::release_monster( item &item_self,  const tripoint_bub_ms &target,
        const int radius, ccb::sim::WorldRuntime *const world )
{
    shared_ptr_fast<monster> new_monster = make_shared_fast<monster>();
    new_monster->bind_world( world );
    try {
        ::deserialize_from_string( *new_monster, item_self.get_var( "contained_json", "" ) );
    } catch( const std::exception &e ) {
        debugmsg( _( "Error restoring monster: %s" ), e.what() );
        return false;
    }
    if( !g->place_critter_around( new_monster, target, radius ) ) {
        return false;
    }
    item_self.erase_var( "contained_name" );
    item_self.erase_var( "contained_json" );
    item_self.erase_var( "name" );
    item_self.erase_var( "weight" );
    return true;
}

// didn't want to drag the monster:: definition into item.h, so just reacquire the monster
// at target
int ccb::domains::items::contain_monster( item &item_self,  const tripoint_bub_ms &target,
        ccb::sim::WorldRuntime *const world )
{
    const monster *const mon_ptr = ( *( world != nullptr ? *world :
                                        g->runtime() ).creatures() ).creature_at<monster>( target );
    if( !mon_ptr ) {
        return 0;
    }
    const monster &f = *mon_ptr;

    item_self.set_var( "contained_json", ::serialize( f ) );
    item_self.set_var( "contained_name", f.type->nname() );
    item_self.set_var( "name", string_format( _( "%s holding %s" ), item_self.type->nname( 1 ),
                                    f.type->nname() ) );
    // Need to add the weight of the empty container because item::weight uses the "weight" variable directly.
    item_self.set_var( "weight", static_cast<double>( to_milligram( item_self.type->weight + f.get_weight() ) ) );
    g->remove_zombie( f );
    return 0;
}

std::optional<int> iuse::capture_monster_act( Character *p, item *it, const tripoint_bub_ms &pos )
{
    map &here = target_map( p );

    if( p->is_mounted() ) {
        p->add_msg_if_player( m_info, _( "You can't capture a creature mounted." ) );
        return std::nullopt;
    }
    if( it->has_var( "contained_name" ) ) {
        // Remember contained_name for messages after release_monster erases it
        const std::string contained_name = it->get_var( "contained_name", "" );

        if( ccb::domains::items::release_monster( *( it ), pos, 0, p->world() ) ) {
            p->invalidate_weight_carried_cache();
            // It's been activated somewhere where there isn't a player or monster, good.
            return 0;
        }
        if( it->has_flag( flag_PLACE_RANDOMLY ) ) {
            if( ccb::domains::items::release_monster( *( it ), p->pos_bub(), 1, p->world() ) ) {
                return 0;
            }
            p->add_msg_if_player( _( "There is no place to put the %s." ), contained_name );
            return std::nullopt;
        } else {
            const std::string query = string_format( _( "Place the %s where?" ), contained_name );
            const ccb::protocol::ChoiceAnswer *const rel_ans = ccb::sim::ChoiceSession::query_active( (
                        p != nullptr &&
                        p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
                    ccb::protocol::ChoiceSpec::target_coord( "iuse::capture_release", query ) );
            if( !rel_ans || rel_ans->cancelled || !rel_ans->target_coord ) {
                return std::nullopt;
            }
            const tripoint_bub_ms rel_pos = here.get_bub( tripoint_abs_ms(
                                                rel_ans->target_coord->x, rel_ans->target_coord->y, rel_ans->target_coord->z ) );
            if( ccb::domains::items::release_monster( *( it ), rel_pos, 0, p->world() ) ) {
                p->add_msg_if_player( _( "You release the %s." ), contained_name );
                p->invalidate_weight_carried_cache();
                return 0;
            }
            p->add_msg_if_player( m_info, _( "You can't place the %s there!" ), contained_name );
            return std::nullopt;
        }
    } else {
        if( !ccb::domains::items::has_property( *(it),  "creature_size_capacity" ) ) {
            debugmsg( "%s has no creature_size_capacity.", it->tname() );
            return std::nullopt;
        }
        const std::string capacity = ccb::domains::items::get_property_string( *(it),  "creature_size_capacity" );
        if( Creature::size_map.count( capacity ) == 0 ) {
            debugmsg( "%s has invalid creature_size_capacity %s.",
                      it->tname(), capacity.c_str() );
            return std::nullopt;
        }
        const std::function<bool( const tripoint_bub_ms & )> adjacent_capturable = [p](
        const tripoint_bub_ms & pnt ) {
            const monster *mon_ptr = ( *( p->world() != nullptr &&
                                          p->world()->creatures() != nullptr ? p->world()->creatures() :
                                          g->runtime().creatures() ) ).creature_at<monster>( pnt );
            return mon_ptr != nullptr;
        };
        std::vector<ccb::protocol::ChoiceOption> cap_hints;
        for( const tripoint_bub_ms &cand : here.points_in_radius( p->pos_bub( here ), 1 ) ) {
            if( adjacent_capturable( cand ) ) {
                const tripoint_abs_ms abs_c = here.get_abs( cand );
                const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
                cap_hints.push_back( { cid, cid, true } );
            }
        }
        if( cap_hints.empty() ) {
            p->add_msg_if_player( m_info, _( "There is no creature nearby you can capture." ) );
            return std::nullopt;
        }
        const std::string query = string_format( _( "Grab which creature to place in the %s?" ),
            it->tname() );
        const ccb::protocol::ChoiceAnswer *const cap_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::target_coord(
                "iuse::capture_monster", query, std::move( cap_hints ) ) );
        if( !cap_ans || cap_ans->cancelled || !cap_ans->target_coord ) {
            p->add_msg_if_player( m_info, _( "You can't use a %s there." ), it->tname() );
            return std::nullopt;
        }
        const tripoint_bub_ms target = here.get_bub( tripoint_abs_ms(
            cap_ans->target_coord->x, cap_ans->target_coord->y, cap_ans->target_coord->z ) );

        // Capture the thing, if it's on the target square.
        if( const monster *const mon_ptr = ( *( p->world() != nullptr &&
                                                p->world()->creatures() != nullptr ? p->world()->creatures() :
                                                g->runtime().creatures() ) ).creature_at<monster>( target ) ) {
            const monster &f = *mon_ptr;

            if( f.get_size() > Creature::size_map.find( capacity )->second ) {
                p->add_msg_if_player( m_info, _( "The %1$s is too big to put in your %2$s." ),
                                      f.type->nname(), it->tname() );
                return std::nullopt;
            }
            // TODO: replace this with some kind of melee check.
            int chance = f.hp_percentage() / 10;
            // A weaker monster is easier to capture.
            // If the monster is friendly, then put it in the item
            // without checking if it rolled a success.
            if( f.friendly != 0 ||
                ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  chance ) ) {
                p->add_msg_if_player( _( "You capture the %1$s in your %2$s." ),
                                      f.type->nname(), it->tname() );
                p->invalidate_weight_carried_cache();
                return ccb::domains::items::contain_monster( *( it ), target, p->world() );
            } else {
                p->add_msg_if_player( m_bad, _( "The %1$s avoids your attempts to put it in the %2$s." ),
                                      f.type->nname(), it->type->nname( 1 ) );
            }
            p->mod_moves( -to_moves<int>( 1_seconds ) );
        } else {
            ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),
                                      _( "The %s can't capture nothing" ), it->tname() );
            return std::nullopt;
        }
    }
    return 0;
}


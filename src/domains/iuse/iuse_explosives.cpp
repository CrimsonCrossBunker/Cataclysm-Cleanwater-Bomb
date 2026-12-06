#include "domains/vehicles/radio_car_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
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
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

namespace
{
map &target_map( const Character *who )
{
    if( who != nullptr && who->world() != nullptr && who->world()->active_map_context() != nullptr ) {
        return who->world()->current_map();
    }
    throw std::logic_error( "iuse character has no bound WorldRuntime map context" );
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_blind( "blind" );
static const itype_id itype_canister_empty( "canister_empty" );
static const itype_id itype_mininuke_act( "mininuke_act" );
static const itype_id itype_spiral_stone( "spiral_stone" );
static const mtype_id mon_blob( "mon_blob" );
static const mtype_id mon_vortex( "mon_vortex" );
static const species_id species_INSECT( "INSECT" );
static const trap_str_id tr_goo( "tr_goo" );
static const trap_str_id tr_portal( "tr_portal" );

using namespace ccb::internal::iuse_split;

std::optional<int> iuse::extinguisher( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    // If anyone other than the player wants to use one of these,
    // they're going to need to figure out how to aim it.
    map &here = target_map( p );
    const ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr || world->player_view() == nullptr ) {
        throw std::logic_error( "iuse::extinguisher requires WorldRuntime creatures and player_view" );
    }
    const ccb::protocol::ChoiceAnswer *const dest_ans = ccb::sim::ChoiceSession::query_active(
        here.world(),
        ccb::protocol::ChoiceSpec::target_coord( "iuse::extinguisher", _( "Spray where?" ) ) );
    if( !dest_ans || dest_ans->cancelled || !dest_ans->target_coord ) {
        return std::nullopt;
    }
    tripoint_bub_ms dest = here.get_bub( tripoint_abs_ms(
        dest_ans->target_coord->x, dest_ans->target_coord->y, dest_ans->target_coord->z ) );

    p->mod_moves( -to_moves<int>( 2_seconds ) );

    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        p->add_msg_if_player( m_bad, _( "You aim your %s and activate it, but nothing happens." ),
                              it->tname() );
        return std::nullopt;
    }

    // Reduce the strength of fire (if any) in the target tile.
    here.add_field( dest, fd_extinguisher, 3, 10_turns );

    // Also spray monsters in that tile.
    if( monster *const mon_ptr = world->creatures()->creature_at<monster>( dest, true ) ) {
        monster &critter = *mon_ptr;
        critter.mod_moves( -to_moves<int>( 2_seconds ) );
        bool blind = false;
        if( ccb::sim::random::chance( world, 2 ) &&
            critter.has_flag( mon_flag_SEES ) ) {
            blind = true;
            critter.add_effect( effect_blind, ccb::sim::random::range( world, 1_minutes, 2_minutes ) );
        }
        viewer &player_view = ( critter.world() != nullptr &&
                                critter.world()->player_view() != nullptr ) ? *critter.world()->player_view() :
                              *world->player_view();
        if( player_view.sees( here, critter ) ) {
            p->add_msg_if_player( _( "The %s is sprayed!" ), critter.name() );
            if( blind ) {
                p->add_msg_if_player( _( "The %s looks blinded." ), critter.name() );
            }
        }
        if( critter.made_of( phase_id::LIQUID ) ) {
            if( player_view.sees( here, critter ) ) {
                p->add_msg_if_player( _( "The %s is frozen!" ), critter.name() );
            }
            critter.apply_damage( p, bodypart_id( "torso" ),
                                  ccb::sim::random::range( world, 20, 60 ) );
            critter.set_speed_base( critter.get_speed_base() / 2 );
        }
    }

    // Slightly reduce the strength of fire immediately behind the target tile.
    if( here.passable( dest ) ) {
        const tripoint_bub_ms p_pos = p->pos_bub( here );
        dest.x() += ( dest.x() - p_pos.x() );
        dest.y() += ( dest.y() - p_pos.y() );

        ccb::domains::maps::mod_field_intensity( here, dest, fd_fire,
                std::min( 0 - ccb::sim::random::range( world, 0,
                          1 ) + ccb::sim::random::range( world, 0, 1 ), 0 ) );
    }

    return 1;
}

std::optional<int> iuse::mace( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    // If anyone other than the player wants to use one of these,
    // they're going to need to figure out how to aim it.
    map &here = target_map( p );
    const ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr || world->player_view() == nullptr ) {
        throw std::logic_error( "iuse::mace requires WorldRuntime creatures and player_view" );
    }
    const ccb::protocol::ChoiceAnswer *const dest_ans = ccb::sim::ChoiceSession::query_active(
        here.world(),
        ccb::protocol::ChoiceSpec::target_coord( "iuse::mace", _( "Spray where?" ) ) );
    if( !dest_ans || dest_ans->cancelled || !dest_ans->target_coord ) {
        return std::nullopt;
    }
    tripoint_bub_ms dest = here.get_bub( tripoint_abs_ms(
        dest_ans->target_coord->x, dest_ans->target_coord->y, dest_ans->target_coord->z ) );

    p->mod_moves( -to_moves<int>( 2_seconds ) );

    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        p->add_msg_if_player( m_bad, _( "You try to use your %s, but nothing happens." ), it->tname() );
        return std::nullopt;
    }

    here.add_field( dest, fd_tear_gas, 2, 3_turns );

    // Also spray monsters in that tile.
    if( monster *const mon_ptr = world->creatures()->creature_at<monster>( dest, true ) ) {
        monster &critter = *mon_ptr;
        critter.mod_moves( -to_moves<int>( 2_seconds ) );
        bool blind = false;
        if( ccb::sim::random::chance( world, 2 ) &&
            critter.has_flag( mon_flag_SEES ) ) {
            blind = true;
            critter.add_effect( effect_blind, ccb::sim::random::range( world, 1_minutes, 2_minutes ) );
        }
        // even if it's not blinded getting maced hurts a lot and stuns it
        if( !critter.has_flag( mon_flag_NO_BREATHE ) ) {
            critter.mod_moves( -to_moves<int>( 3_seconds ) );
            p->add_msg_if_player( _( "The %s recoils in pain!" ), critter.name() );
        }
        viewer &player_view = ( critter.world() != nullptr &&
                                critter.world()->player_view() != nullptr ) ? *critter.world()->player_view() :
                              *world->player_view();
        if( player_view.sees( here, critter ) ) {
            p->add_msg_if_player( _( "The %s is sprayed!" ), critter.name() );
            if( blind ) {
                p->add_msg_if_player( _( "The %s looks blinded." ), critter.name() );
            }
        }
    }

    return 1;
}

std::optional<int> iuse::teleport( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        // That would be evil
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    p->mod_moves( -to_moves<int>( 1_seconds ) );
    teleport::teleport_creature( *p );
    return 1;
}

std::optional<int> iuse::can_goo( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr ) {
        throw std::logic_error( "iuse::can_goo requires WorldRuntime creatures" );
    }

    it->convert( itype_canister_empty );
    int tries = 0;
    const tripoint_bub_ms p_pos = p->pos_bub( here );
    tripoint_bub_ms goop;
    goop.z() = p_pos.z();

    do {
        goop.x() = p_pos.x() + ccb::sim::random::range( world, -2, 2 );
        goop.y() = p_pos.y() + ccb::sim::random::range( world, -2, 2 );
        tries++;
    } while( here.impassable( goop ) && tries < 10 );
    if( tries == 10 ) {
        return std::nullopt;
    }
    creature_tracker &creatures = *world->creatures();
    if( monster *const mon_ptr = creatures.creature_at<monster>( goop ) ) {
        monster &critter = *mon_ptr;
        add_msg_if_player_sees( world, goop, _( "Black goo emerges from the canister and envelopes the %s!" ),
                                critter.name() );
        critter.poly( mon_blob );

        critter.set_speed_base( critter.get_speed_base() - ccb::sim::random::range( world, 5, 25 ) );
        critter.set_hp( critter.get_speed() );
    } else {
        add_msg_if_player_sees( world, goop, _( "Living black goo emerges from the canister!" ) );
        if( monster *const goo = ccb::domains::game::place_critter_at( *world, mon_blob, goop ) ) {
            goo->friendly = -1;
        }
    }
    if( ccb::sim::random::ratio( world, 3.0, 4.0 ) ) {
        tries = 0;
        bool found = false;
        do {
            goop.x() = p_pos.x() + ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 );
            goop.y() = p_pos.y() + ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  -2, 2 );
            tries++;
            found = here.passable( goop ) && here.tr_at( goop ).is_null();
        } while( !found && tries < 10 );
        if( found ) {
            add_msg_if_player_sees( world, goop, m_warning,
                                    _( "A nearby splatter of goo forms into a goo pit." ) );
            here.trap_set( goop, tr_goo );
        } else {
            return 0;
        }
    }
    return 1;
}

namespace
{
void apply_granade_stats( Character &who, const ccb::sim::WorldRuntime *const world,
                          const bool buff, const bool adjust_hp )
{
    /** @EFFECT_STR_MAX,@EFFECT_DEX_MAX,@EFFECT_INT_MAX,@EFFECT_PER_MAX scale granade stat shift. */
    const auto shift_stat = [world, buff]( const int cur ) {
        const int delta = ccb::sim::random::range( world, 0, cur / 2 );
        return buff ? std::max( cur, std::min( 15, cur + delta ) ) : cur - delta;
    };
    who.set_str_base( shift_stat( who.get_str_base() ) );
    who.set_dex_base( shift_stat( who.get_dex_base() ) );
    who.set_int_base( shift_stat( who.get_int_base() ) );
    who.set_per_base( shift_stat( who.get_per_base() ) );
    if( !adjust_hp ) {
        return;
    }
    ccb::domains::character::recalc_hp( who );
    for( const bodypart_id &bp : who.get_all_body_parts( get_body_part_flags::only_main ) ) {
        const int hp_cur = who.get_part_hp_cur( bp );
        if( buff ) {
            who.set_part_hp_cur( bp, hp_cur * rng_float( world, 1, 1.2 ) );
            const int hp_max = who.get_part_hp_max( bp );
            if( who.get_part_hp_cur( bp ) > hp_max ) {
                who.set_part_hp_cur( bp, hp_max );
            }
        } else if( hp_cur > 0 ) {
            who.set_part_hp_cur( bp, ccb::sim::random::range( world, 1, hp_cur ) );
        }
    }
}
} // namespace

std::optional<int> iuse::granade_act( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( pos.x() == -999 || pos.y() == -999 ) {
        return std::nullopt;
    }

    ccb::sim::WorldRuntime *const rt = ( p != nullptr && p->world() != nullptr )
                                       ? p->world()
                                       : ( it != nullptr ? const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr );
    if( rt == nullptr || rt->active_map_context() == nullptr || rt->creatures() == nullptr ) {
        throw std::logic_error( "iuse::granade_act requires bound WorldRuntime context" );
    }
    const ccb::sim::WorldRuntime *const world = rt;
    map &here = rt->current_map();
    creature_tracker &creatures = *rt->creatures();

    int explosion_radius = 3;
    int effect_roll = ccb::sim::random::range( world, 1, 4 );
    Character &player_character = rt->u();
    switch( effect_roll ) {
        case 1:
            sounds::sound( world, pos, 100, sounds::sound_t::electronic_speech, _( "BUGFIXES!" ),
                           true, "speech", it->typeId().str() );
            explosion_handler::draw_explosion( pos, explosion_radius, c_light_cyan );
            for( const tripoint_bub_ms &dest : here.points_in_radius( pos, explosion_radius ) ) {
                monster *const mon = creatures.creature_at<monster>( dest, true );
                if( mon && ( mon->type->in_species( species_INSECT ) || mon->is_hallucination() ) ) {
                    mon->die_in_explosion( nullptr );
                }
            }
            break;

        case 2:
            sounds::sound( world, pos, 100, sounds::sound_t::electronic_speech, _( "BUFFS!" ),
                           true, "speech", it->typeId().str() );
            explosion_handler::draw_explosion( pos, explosion_radius, c_green );
            for( const tripoint_bub_ms &dest : here.points_in_radius( pos, explosion_radius ) ) {
                if( monster *const mon_ptr = creatures.creature_at<monster>( dest ) ) {
                    monster &critter = *mon_ptr;
                    critter.set_speed_base( critter.get_speed_base() * rng_float( world, 1.1, 2.0 ) );
                    critter.set_hp( critter.get_hp() * rng_float( world, 1.1, 2.0 ) );
                } else if( npc *const person = creatures.creature_at<npc>( dest ) ) {
                    apply_granade_stats( *person, world, true, false );
                } else if( player_character.pos_bub() == dest ) {
                    apply_granade_stats( player_character, world, true, true );
                }
            }
            break;

        case 3:
            sounds::sound( world, pos, 100, sounds::sound_t::electronic_speech, _( "NERFS!" ),
                           true, "speech", it->typeId().str() );
            explosion_handler::draw_explosion( pos, explosion_radius, c_red );
            for( const tripoint_bub_ms &dest : here.points_in_radius( pos, explosion_radius ) ) {
                if( monster *const mon_ptr = creatures.creature_at<monster>( dest ) ) {
                    monster &critter = *mon_ptr;
                    critter.set_speed_base( ccb::sim::random::range( world, 0, critter.get_speed_base() ) );
                    critter.set_hp( ccb::sim::random::range( world, 1, critter.get_hp() ) );
                } else if( npc *const person = creatures.creature_at<npc>( dest ) ) {
                    apply_granade_stats( *person, world, false, false );
                } else if( player_character.pos_bub() == dest ) {
                    apply_granade_stats( player_character, world, false, true );
                }
            }
            break;

        case 4:
            sounds::sound( world, pos, 100, sounds::sound_t::electronic_speech, _( "REVERTS!" ),
                           true, "speech", it->typeId().str() );
            explosion_handler::draw_explosion( pos, explosion_radius, c_pink );
            for( const tripoint_bub_ms &dest : here.points_in_radius( pos, explosion_radius ) ) {
                if( monster *const mon_ptr = creatures.creature_at<monster>( dest ) ) {
                    monster &critter = *mon_ptr;
                    critter.set_speed_base( critter.type->speed );
                    critter.set_hp( critter.get_hp_max() );
                    critter.clear_effects();
                } else if( npc *const person = creatures.creature_at<npc>( dest ) ) {
                    ccb::domains::character::environmental_revert_effect( *(person) );
                } else if( player_character.pos_bub() == dest ) {
                    ccb::domains::character::environmental_revert_effect( player_character );
                    do_purify( player_character );
                }
            }
            break;
    }
    return 1;
}

std::optional<int> iuse::acidbomb_act( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( !p ) {
        it->charges = -1;
        ccb::sim::WorldRuntime *const rt = it != nullptr ?
                                           const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr;
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            throw std::logic_error( "iuse::acidbomb_act requires bound WorldRuntime context" );
        }
        map &here = rt->current_map();
        for( const tripoint_bub_ms &tmp : here.points_in_radius( pos, 1 ) ) {
            here.add_field( tmp, fd_acid, 3 );
        }
        return 1;
    }
    return std::nullopt;
}

std::optional<int> iuse::grenade_inc_act( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( pos.x() == -999 || pos.y() == -999 ) {
        return std::nullopt;
    }

    ccb::sim::WorldRuntime *const rt = ( p != nullptr && p->world() != nullptr )
                                       ? p->world()
                                       : ( it != nullptr ? const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr );
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse::grenade_inc_act requires bound WorldRuntime context" );
    }
    const ccb::sim::WorldRuntime *const world = rt;
    map &here = rt->current_map();
    int num_flames = ccb::sim::random::range( world, 3, 5 );
    for( int current_flame = 0; current_flame < num_flames; current_flame++ ) {
        tripoint_bub_ms dest( pos + point( ccb::sim::random::range( world, -5, 5 ),
                                           ccb::sim::random::range( world, -5, 5 ) ) );
        std::vector<tripoint_bub_ms> flames = line_to( pos, dest, 0, 0 );
        for( tripoint_bub_ms &flame : flames ) {
            here.add_field( flame, fd_fire, ccb::sim::random::range( world, 0, 2 ) );
        }
    }
    explosion_handler::explosion( p, &here, pos, 8, 0.8, true );
    for( const tripoint_bub_ms &dest : here.points_in_radius( pos, 2 ) ) {
        here.add_field( dest, fd_incendiary, 3 );
    }

    Character &player = rt->u();
    if( ccb::domains::character::has_unfulfilled_pyromania( player ) ) {
        ccb::domains::character::fulfill_pyromania_sees( player, here, pos, _( "Fire…  Good…" ), false );
    }
    return 0;
}

std::optional<int> iuse::firecracker_pack_act( Character *p, item *it, const tripoint_bub_ms &pos )
{
    const ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr ) ? p->world()
        : ( it != nullptr ? it->runtime_state().world : nullptr );
    const time_point now = calendar::now( world );
    int seconds_left = to_seconds<int>( it->countdown_point - now );

    // Two seconds of lit fuse burning
    // Followed by random number of explosions (4-6) per turn until 25 epxlosions have happened
    // Finally item despawns since countdown has ended
    if( seconds_left > 25 ) {
        sounds::sound( world, pos, 0, sounds::sound_t::alarm, _( "ssss…" ), true, "misc", "lit_fuse" );
    } else {
        // Time left to countdown_point is used to track of number of explosions
        int explosions = ccb::sim::random::range( world, 4, 6 );
        int i = 0;
        explosions = std::min( explosions, seconds_left );

        for( i = 0; i < explosions; i++ ) {
            sounds::sound( world, pos, 20, sounds::sound_t::combat, _( "Bang!" ), false, "explosion",
                           "small" );
        }

        it->countdown_point -= ( explosions - 1 ) * 1_seconds;
    }

    return 0;
}

std::optional<int> iuse::mininuke( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    ccb::sim::WorldRuntime *const world = p->world();
    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        p->add_msg_if_player( _( "You try to set the timer of the %s, but the screen remains blank." ),
                              it->tname() );
        return std::nullopt;
    }

    int time = 0;
    const std::string prompt_msg = _( "Set the timer to how many seconds (0 to cancel)?" );
    const ccb::protocol::ChoiceAnswer *const timer_ans = ccb::sim::ChoiceSession::query_active(
        world,
        ccb::protocol::ChoiceSpec::integer_input( "iuse::mininuke_timer", prompt_msg ) );
    if( !timer_ans || timer_ans->cancelled || !timer_ans->int_value || *timer_ans->int_value <= 0 ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }
    if( world == nullptr || world->events() == nullptr ) {
        throw std::logic_error( "iuse::mininuke requires bound WorldRuntime events" );
    }
    time = *timer_ans->int_value;
    p->add_msg_if_player( _( "You set the timer to %s." ),
                          to_string( world, time_duration::from_turns( time ) ) );
    world->events()->send<event_type::activates_mininuke>( p->getID() );
    it->convert( itype_mininuke_act, p );
    it->countdown_point = calendar::now( world ) + time_duration::from_seconds( time );
    it->active = true;
    return 1;
}

std::optional<int> iuse::portal( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    const ccb::sim::WorldRuntime *const world = here.world();
    const tripoint_bub_ms pos = p->pos_bub( here );

    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    tripoint_bub_ms t( pos.x() + ccb::sim::random::range( world, -2, 2 ),
                       pos.y() + ccb::sim::random::range( world, -2, 2 ),
                       pos.z() );
    here.trap_set( t, tr_portal );
    return 1;
}

std::optional<int> iuse::tazer( Character *p, item *it, const tripoint_bub_ms &pos )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    if( !ccb::domains::items::ammo_sufficient( *(it),  p ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world->creatures() == nullptr ) {
        throw std::logic_error( "iuse::tazer requires WorldRuntime creatures" );
    }

    tripoint_bub_ms pnt = pos;
    if( pos == p->pos_bub( here ) ) {
        const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::target_coord( "iuse::tazer_target", _( "Shock where?" ) ) );
        if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
            return std::nullopt;
        }
        pnt = here.get_bub( tripoint_abs_ms(
            pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );
    }

    if( pnt == p->pos_bub( here ) ) {
        p->add_msg_if_player( m_info, _( "Umm.  No." ) );
        return std::nullopt;
    }

    Creature *target = world->creatures()->creature_at( pnt, true );
    if( target == nullptr ) {
        p->add_msg_if_player( _( "There's nothing to zap there!" ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), world ) ) {
        p->add_msg_if_player( m_bad, _( "You try to activate your %s, but nothing happens." ),
                              it->tname() );
        return std::nullopt;
    }

    if( target->blocks_player_automove_npc() &&
        target->attitude_perceived_by( *p ) != Creature::Attitude::HOSTILE ) {
        const std::string prompt_msg = string_format( _( "Do you really want to shock %s?" ),
            target->disp_name() );
        const ccb::protocol::ChoiceAnswer *const shock_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm( "iuse::tazer_friendly", prompt_msg ) );
        if( !shock_ans || shock_ans->cancelled || !shock_ans->confirmed ) {
            return std::nullopt;
        }
    }

    const float hit_roll = p->hit_roll();
    p->mod_moves( -to_moves<int>( 1_seconds ) );

    const bool tazer_was_dodged = target->dodge_check( p->hit_roll() );
    const bool tazer_was_armored = hit_roll < target->get_armor_type( damage_bash,
        bodypart_id( "torso" ) );
    if( tazer_was_dodged ) {
        p->add_msg_player_or_npc( _( "You attempt to shock %s, but miss." ),
                                  _( "<npcname> attempts to shock %s, but misses." ),
                                  target->disp_name() );
    } else if( tazer_was_armored ) {
        p->add_msg_player_or_npc( _( "You attempt to shock %s, but are blocked by armor." ),
                                  _( "<npcname> attempts to shock %s, but is blocked by armor." ),
                                  target->disp_name() );
    } else {
        // Stun duration scales harshly inversely with big creatures
        if( target->get_size() == creature_size::tiny ) {
            target->mod_moves( -to_moves<int>( 1_seconds ) * rng_float( world, 1.5, 2.5 ) );
        } else if( target->get_size() == creature_size::small ) {
            target->mod_moves( -to_moves<int>( 1_seconds ) * rng_float( world, 1.25, 2.0 ) );
        } else if( target->get_size() == creature_size::large ) {
            target->mod_moves( -to_moves<int>( 1_seconds ) * rng_float( world, 0.95, 1.15 ) );
        } else if( target->get_size() == creature_size::huge ) {
            target->mod_moves( -to_moves<int>( 1_seconds ) * rng_float( world, 0.5, 0.8 ) );
        } else {
            target->mod_moves( -to_moves<int>( 1_seconds ) * rng_float( world, 1.1, 1.5 ) );
        }
        p->add_msg_player_or_npc( m_good,
                                  _( "You shock %s!" ),
                                  _( "<npcname> shocks %s!" ),
                                  target->disp_name() );
    }

    target->on_attacked( *p );

    return 1;
}

std::optional<int> iuse::vortex( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    std::vector<point_rel_ms> spawn;
    spawn.reserve( 28 );
    for( int i = -3; i <= 3; i++ ) {
        spawn.emplace_back( -3, i );
        spawn.emplace_back( +3, i );
        spawn.emplace_back( i, -3 );
        spawn.emplace_back( i, +3 );
    }

    while( !spawn.empty() ) {
        const tripoint_rel_ms offset( random_entry_removed( world, spawn ), 0 );
        monster *const mon = ccb::domains::game::place_critter_at(
            *world, mon_vortex, p->pos_bub( here ) + offset );
        if( !mon ) {
            continue;
        }
        p->add_msg_if_player( m_warning, _( "Air swirls all over…" ) );
        p->mod_moves( -to_moves<int>( 1_seconds ) );
        it->convert( itype_spiral_stone, p );
        mon->friendly = -1;
        return 1;
    }

    // Only reachable when no monster has been spawned.
    p->add_msg_if_player( m_warning, _( "Air swirls around you for a moment." ) );
    return 0;
}

std::optional<int> iuse::call_of_tindalos( Character *p, item *, const tripoint_bub_ms & )
{
    map &here = target_map( p );
    const ccb::sim::WorldRuntime *const world = here.world();
    for( const tripoint_bub_ms &dest : here.points_in_radius( p->pos_bub(), 12 ) ) {
        if( ccb::domains::maps::is_cornerfloor( here,  dest ) ) {
            here.add_field( dest, fd_tindalos_rift, 3 );
            ccb::sim::messages::push( world, m_info,
                                      _( "You hear a low-pitched echoing howl." ) );
        }
    }
    return 1;
}


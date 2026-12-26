#include "activities/activity_actor.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include <array>
#include <cstdint>
#include <list>
#include <optional>
#include <stdexcept>
#include <vector>
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/character_actions.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const activity_id ACT_GLIDE( "ACT_GLIDE" );
static const bionic_id bio_painkiller( "bio_painkiller" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_gliding( "gliding" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_under_operation( "under_operation" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const species_id species_ZOMBIE( "ZOMBIE" );

void bionic_operation_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( operation_difficulty * 20_minutes );
    act.moves_left = act.moves_total;
}

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

struct bionic_operation_guard {
    safe_reference<Creature> character_reference;
    player_activity &act;
    std::uint64_t expected_activity_identity;
    bool expected_activity_active;

    bionic_operation_guard( player_activity &a, Character &who )
        : character_reference( who.get_safe_reference() ),
          act( a ),
          expected_activity_identity( a.identity_generation() ),
          expected_activity_active( static_cast<bool>( a ) ) {}

    bool is_expected() const {
        return character_reference &&
               act.identity_generation() == expected_activity_identity &&
               static_cast<bool>( act ) == expected_activity_active;
    }

    void clear_activity() {
        act.set_to_null();
        expected_activity_identity = act.identity_generation();
        expected_activity_active = static_cast<bool>( act );
    }
};

bool handle_autodoc_catastrophic_failure( bionic_operation_guard &guard, Character &who,
        const map &here, const tripoint_bub_ms &actor_pos, const std::vector<bodypart_id> &bps,
        int difficulty, bool u_see )
{
    const std::list<tripoint_bub_ms> autodocs = ccb::domains::maps::find_furnitures_with_flag_in_radius(
                here, actor_pos, 1, ter_furn_flag::TFLAG_AUTODOC );
    if( here.has_flag_furn( ter_furn_flag::TFLAG_AUTODOC_COUCH, actor_pos ) &&
        !autodocs.empty() ) {
        return true;
    }

    who.remove_effect( effect_under_operation );
    if( !guard.is_expected() ) {
        return false;
    }
    guard.clear_activity();
    if( !guard.is_expected() ) {
        return false;
    }

    if( u_see ) {
        ccb::sim::messages::push( who.world(),  m_bad, _( "The Autodoc suffers a catastrophic failure." ) );
        who.add_msg_player_or_npc( m_bad,
                                   _( "The Autodoc's failure damages you greatly." ),
                                   _( "The Autodoc's failure damages <npcname> greatly." ) );
    }
    if( !bps.empty() ) {
        for( const bodypart_id &bp : bps ) {
            who.add_effect( effect_bleed, 1_minutes * difficulty, bp, true, 1 );
            if( !guard.is_expected() ) {
                return false;
            }
            who.apply_damage( nullptr, bp, 20 * difficulty );
            if( !guard.is_expected() ) {
                return false;
            }
            if( u_see ) {
                who.add_msg_player_or_npc( m_bad, _( "Your %s is ripped open." ),
                                           _( "<npcname>'s %s is ripped open." ), body_part_name_accusative( bp ) );
            }
            if( bp == bodypart_id( "eyes" ) ) {
                who.add_effect( effect_blind, 1_hours );
                if( !guard.is_expected() ) {
                    return false;
                }
            }
        }
    } else {
        who.add_effect( effect_bleed, 1_minutes * difficulty, bodypart_str_id::NULL_ID(), true, 1 );
        if( !guard.is_expected() ) {
            return false;
        }
        who.apply_damage( nullptr, bodypart_id( "torso" ), 20 * difficulty );
        if( !guard.is_expected() ) {
            return false;
        }
    }
    return true;
}

bool perform_bionic_operation_midpoint( bionic_operation_guard &guard, Character &who,
                                        const tripoint_bub_ms &actor_pos, const bionic_id &bid,
                                        bionic_uid removal_uid, bool is_installing, bool autodoc,
                                        bool u_see, int difficulty, int result, int skill,
                                        const std::string &installer_name,
                                        const std::optional<item> &source_item )
{
    if( !is_installing ) {
        if( u_see && autodoc ) {
            ccb::sim::messages::push( who.world(),  m_info,
                                      _( "The Autodoc attempts to carefully extract the bionic." ) );
        }
        if( std::optional<bionic *> bio = who.find_bionic_by_uid( removal_uid ) ) {
            ccb::domains::character::perform_uninstall( who, **bio, difficulty, result, skill );
            return guard.is_expected();
        }
        debugmsg( _( "Tried to uninstall bionic with UID %u, but you don't have this bionic installed." ),
                  removal_uid );
        who.remove_effect( effect_under_operation );
        if( !guard.is_expected() ) {
            return false;
        }
        guard.clear_activity();
        return guard.is_expected();
    }

    if( u_see && autodoc ) {
        ccb::sim::messages::push( who.world(),  m_info,
                                  _( "The Autodoc attempts to carefully insert the bionic." ) );
    }
    if( bid.is_valid() ) {
        const bionic_id upbid = bid->upgraded_bionic;
        // TODO: Let the user pick bionic to upgrade if multiple candidates exist
        bionic_uid upbio_uid = 0;
        if( std::optional<bionic *> bio = who.find_bionic_by_type( upbid ) ) {
            upbio_uid = ( *bio )->get_uid();
        }
        ccb::domains::character::perform_install( who,  bid, upbio_uid, difficulty, result, skill,
                installer_name, bid->canceled_mutations, actor_pos, source_item );
        return guard.is_expected();
    }
    debugmsg( _( "%s is not a valid bionic_id" ), bid.c_str() );
    who.remove_effect( effect_under_operation );
    if( !guard.is_expected() ) {
        return false;
    }
    guard.clear_activity();
    return guard.is_expected();
}

void maintain_operation_anesthesia( bionic_operation_guard &guard, Character &who,
                                    const time_duration &time_left )
{
    // Makes sure NPC is still under anesthesia
    if( who.has_effect( effect_narcosis ) ) {
        const time_duration remaining_time = who.get_effect_dur( effect_narcosis );
        if( remaining_time < time_left ) {
            const time_duration top_off_time = time_left - remaining_time;
            who.add_effect( effect_narcosis, top_off_time );
            if( !guard.is_expected() ) {
                return;
            }
            who.add_effect( effect_sleep, top_off_time );
        }
    } else {
        who.add_effect( effect_narcosis, time_left );
        if( !guard.is_expected() ) {
            return;
        }
        who.add_effect( effect_sleep, time_left );
    }
}

} // namespace

void bionic_operation_activity_actor::do_turn( player_activity &act, Character &who )
{
    bionic_operation_guard guard( act, who );

    const map &here = target_map( who );
    const bionic_id bid = installed_bionic;
    const bool autodoc = operation_autodoc;
    const bool is_installing = installing;
    const int result = operation_success;
    const int skill = operation_skill;
    const int difficulty = operation_difficulty;
    const bionic_uid removal_uid = uninstalled_bionic;
    Character *player_character = who.world() != nullptr ? who.world()->primary_character() : nullptr;
    const tripoint_bub_ms actor_pos = who.pos_bub( here );
    const bool u_see = player_character != nullptr &&
                       player_character->sees( here, actor_pos ) &&
                       ( !player_character->has_effect( effect_narcosis ) ||
                         player_character->has_bionic( bio_painkiller ) ||
                         player_character->has_flag( json_flag_PAIN_IMMUNE ) );

    const std::vector<bodypart_id> bps = get_occupied_bodyparts( bid );
    const time_duration half_op_duration = difficulty * 10_minutes;
    const time_duration message_freq = difficulty * 2_minutes;
    time_duration time_left = time_duration::from_moves( act.moves_left );

    if( autodoc && here.inbounds( who.pos_bub( here ) ) &&
        !handle_autodoc_catastrophic_failure( guard, who, here, actor_pos, bps, difficulty, u_see ) ) {
        return;
    }

    if( time_left > half_op_duration ) {
        if( !bps.empty() ) {
            for( const bodypart_id &bp : bps ) {
                if( calendar::once_every( who.world(), message_freq ) && u_see && autodoc ) {
                    who.add_msg_player_or_npc( m_info,
                                               _( "The Autodoc is meticulously cutting your %s open." ),
                                               _( "The Autodoc is meticulously cutting <npcname>'s %s open." ),
                                               body_part_name_accusative( bp ) );
                }
            }
        } else if( calendar::once_every( who.world(), message_freq ) && u_see ) {
            who.add_msg_player_or_npc( m_info,
                                       _( "The Autodoc is meticulously cutting you open." ),
                                       _( "The Autodoc is meticulously cutting <npcname> open." ) );
        }
    } else if( time_left == half_op_duration ) {
        if( !perform_bionic_operation_midpoint( guard, who, actor_pos, bid, removal_uid,
                                                is_installing, autodoc, u_see, difficulty, result,
                                                skill, installer_name, source_item ) ) {
            return;
        }
    } else if( result > 0 ) {
        if( !bps.empty() ) {
            for( const bodypart_id &bp : bps ) {
                if( calendar::once_every( who.world(), message_freq ) && u_see && autodoc ) {
                    who.add_msg_player_or_npc( m_info,
                                               _( "The Autodoc is stitching your %s back up." ),
                                               _( "The Autodoc is stitching <npcname>'s %s back up." ),
                                               body_part_name_accusative( bp ) );
                }
            }
        } else if( calendar::once_every( who.world(), message_freq ) && u_see && autodoc ) {
            who.add_msg_player_or_npc( m_info,
                                       _( "The Autodoc is stitching you back up." ),
                                       _( "The Autodoc is stitching <npcname> back up." ) );
        }
    } else if( calendar::once_every( who.world(), message_freq ) && u_see && autodoc ) {
        who.add_msg_player_or_npc( m_bad,
                                   _( "The Autodoc is moving erratically through the rest of its program, not actually stitching your wounds." ),
                                   _( "The Autodoc is moving erratically through the rest of its program, not actually stitching <npcname>'s wounds." ) );
    }

    if( !guard.is_expected() ) {
        return;
    }
    maintain_operation_anesthesia( guard, who, time_left );
}

void bionic_operation_activity_actor::finish( player_activity &act, Character &who )
{
    const safe_reference<Creature> character_reference = who.get_safe_reference();
    const std::uint64_t activity_identity = act.identity_generation();
    const auto activity_is_original = [&]() {
        return character_reference && act &&
               act.identity_generation() == activity_identity;
    };
    const bool autodoc = operation_autodoc;
    const int result = operation_success;
    map &here = target_map( who );
    const tripoint_bub_ms actor_pos = who.pos_bub( here );
    if( autodoc ) {
        if( result > 0 ) {
            ccb::sim::messages::push( who.world(),  m_good,
                                      _( "The Autodoc returns to its resting position after successfully performing the operation." ) );
            const std::list<tripoint_bub_ms> autodocs = ccb::domains::maps::find_furnitures_with_flag_in_radius(
                        here,
                        actor_pos, 1, ter_furn_flag::TFLAG_AUTODOC );
            sounds::sound( who.world(), autodocs.front(), 10, sounds::sound_t::music,
                           _( "a short upbeat jingle: \"Operation successful\"" ), true,
                           "Autodoc",
                           "success" );
        } else {
            ccb::sim::messages::push( who.world(),  m_bad,
                                      _( "The Autodoc jerks back to its resting position after failing the operation." ) );
            const std::list<tripoint_bub_ms> autodocs = ccb::domains::maps::find_furnitures_with_flag_in_radius(
                        here,
                        actor_pos, 1, ter_furn_flag::TFLAG_AUTODOC );
            sounds::sound( who.world(), autodocs.front(), 10, sounds::sound_t::music,
                           _( "a sad beeping noise: \"Operation failed\"" ), true,
                           "Autodoc",
                           "failure" );
        }
    } else {
        if( result > 0 ) {
            ccb::sim::messages::push( who.world(),  m_good,
                                      _( "The operation is a success." ) );
        } else {
            ccb::sim::messages::push( who.world(),  m_bad,
                                      _( "The operation is a failure." ) );
        }
    }
    who.remove_effect( effect_under_operation );
    if( !activity_is_original() ) {
        return;
    }
    act.set_to_null();
}

void bionic_operation_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "operation_success", operation_success );
    jsout.member( "operation_autodoc", operation_autodoc );
    jsout.member( "operation_skill", operation_skill );
    jsout.member( "operation_difficulty", operation_difficulty );
    jsout.member( "installing", installing );
    jsout.member( "installed_bionic", installed_bionic );
    jsout.member( "installer_name", installer_name );
    jsout.member( "uninstalled_bionic", uninstalled_bionic );
    if( source_item ) {
        jsout.member( "source_item", *source_item );
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> bionic_operation_activity_actor::deserialize( JsonValue &jsin )
{
    bionic_operation_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "operation_success", actor.operation_success );
    data.read( "operation_autodoc", actor.operation_autodoc );
    data.read( "operation_skill", actor.operation_skill );
    data.read( "operation_difficulty", actor.operation_difficulty );
    data.read( "installing", actor.installing );
    data.read( "installed_bionic", actor.installed_bionic );
    data.read( "installer_name", actor.installer_name );
    data.read( "uninstalled_bionic", actor.uninstalled_bionic );
    if( data.has_member( "source_item" ) ) {
        actor.source_item = item();
        data.read( "source_item", *actor.source_item );
    }
    return actor.clone();
}

static void end_glide_effect( Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    who.remove_effect( effect_gliding );
    if( lifetime && !who.has_effect( effect_gliding ) ) {
        who.gravity_check();
    }
}

static void finish_gliding( player_activity &act, Character &who )
{
    // Clearing first preserves activities installed by effect/landing callbacks.
    act.set_to_null();
    end_glide_effect( who );
}

bool glide_activity_actor::bind_operator( Character &who )
{
    if( !operator_id.is_valid() ) {
        // Old saves did not carry an owner or position. Bind once to their reader.
        operator_id = who.getID();
        expected_position = who.pos_abs();
    }
    return operator_id == who.getID();
}

glide_activity_actor::glide_activity_actor( const Character &who, const tripoint_abs_ms &ledge,
        int direction, int distance )
    : operator_id( who.getID() ), expected_position( who.pos_abs() ), entry_position( ledge ),
      jump_direction( direction ), glide_distance( distance )
{
}

void glide_activity_actor::start( player_activity &act, Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !bind_operator( who ) ) {
        act.set_to_null();
        return;
    }
    map &here = target_map( who );
    if( !entry_position || !expected_position || who.pos_abs() != *expected_position ||
        jump_direction < 0 || jump_direction > 7 || glide_distance <= 0 ||
        !here.inbounds( *entry_position ) || !ccb::domains::character::can_glide( who ) ) {
        act.set_to_null();
        return;
    }
    const tripoint_abs_ms origin = who.pos_abs();
    const auto entry = *entry_position;
    const tripoint_bub_ms current = who.pos_bub( here );
    const tripoint_bub_ms target = here.get_bub( entry );
    if( target.z() != current.z() || square_dist( target.xy(), current.xy() ) != 1 ||
        !ccb::domains::maps::is_open_air( here,  target ) ||
        !ccb::domains::maps::valid_move( here,  current, target, false, true ) ||
        ( who.world()->creatures() != nullptr && who.world()->creatures()->creature_at( target ) ) ) {
        act.set_to_null();
        return;
    }
    const std::uint64_t generation = act.identity_generation();
    const auto still_current = [&]() {
        return lifetime && who.mind().activity.identity_generation() == generation &&
               who.mind().activity.actor.get() == this;
    };
    const on_out_of_scope clear_replaced_glide( [&]() {
        if( lifetime && !still_current() && who.mind().activity.id() != ACT_GLIDE &&
            who.has_effect( effect_gliding ) ) {
            end_glide_effect( who );
        }
    } );
    entry_position.reset();
    expected_position = entry;
    act.moves_total = moves_total;
    act.moves_left = moves_total;
    who.grab( object_type::NONE );
    who.remove_effect( effect_bouldering );
    if( !still_current() ) {
        return;
    }
    if( who.pos_abs() != origin ) {
        finish_gliding( act, who );
        return;
    }
    who.add_effect( effect_gliding, 1_turns, true );
    if( !still_current() ) {
        return;
    }
    if( who.pos_abs() != origin || !here.inbounds( entry ) ||
        !ccb::domains::maps::is_open_air( here,  here.get_bub( entry ) ) ||
        !ccb::domains::maps::valid_move( here,  who.pos_bub( here ), here.get_bub( entry ), false, true ) ||
        ( who.world()->creatures() != nullptr && who.world()->creatures()->creature_at( entry ) ) ) {
        finish_gliding( act, who );
        return;
    }
    who.setpos( here, here.get_bub( entry ) );
}

namespace
{
enum class glide_collision_result {
    clear,
    halted,
    interrupted,
};

template<typename StillCurrentFn>
glide_collision_result check_glide_creature_collision(
    Character &who, creature_tracker &creatures, const tripoint_abs_ms &origin,
    const tripoint_abs_ms &newpos, const StillCurrentFn &still_current )
{
    Creature *ahead = creatures.creature_at( newpos );
    if( !ahead || ahead->get_size() < creature_size::medium ||
        who.get_size() < creature_size::medium ) {
        return glide_collision_result::clear;
    }
    const safe_reference<Creature> target = ahead->get_safe_reference();
    const auto retained_monster = creatures.find( newpos );
    std::optional<character_action_guard> retained_person;
    if( Character *person = ahead->as_character() ) {
        retained_person.emplace( *person );
    }
    const auto target_present = [&]() {
        return target && ( !retained_person || static_cast<bool>( *retained_person ) ) &&
               creatures.creature_at( newpos ) == ahead;
    };
    bool evaded = who.dodge_check( 15, true );
    if( !still_current() || who.pos_abs() != origin || !target_present() ) {
        return glide_collision_result::interrupted;
    }
    if( evaded && !ahead->in_species( species_ZOMBIE ) ) {
        evaded = ahead->dodge_check( 15, true );
        if( !still_current() || who.pos_abs() != origin || !target_present() ) {
            return glide_collision_result::interrupted;
        }
    }
    if( !evaded ) {
        who.add_msg_player_or_npc( m_bad,
                                   _( "You collide with %s, bringing an abrupt halt to your glide." ),
                                   _( "<npcname> collides with %s, bringing an abrupt halt to their glide." ), ahead->disp_name() );
        if( ahead->get_size() < creature_size::huge ) {
            ahead->add_effect( effect_downed, 2_turns, false );
        }
        return glide_collision_result::halted;
    }
    who.add_msg_player_or_npc( m_good, _( "You deftly maneuver around %s." ),
                               _( "<npcname> deftly maneuvers around %s." ), ahead->disp_name() );
    return glide_collision_result::clear;
}
} // namespace

void glide_activity_actor::do_turn( player_activity &act, Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !bind_operator( who ) ) {
        act.set_to_null();
        return;
    }
    if( !expected_position || who.pos_abs() != *expected_position ||
        jump_direction < 0 || jump_direction > 7 || glide_distance <= 0 ||
        moved_tiles < 0 || moved_tiles >= glide_distance ) {
        finish_gliding( act, who );
        return;
    }
    const std::uint64_t generation = act.identity_generation();
    const auto still_current = [&]() {
        return lifetime && who.mind().activity.identity_generation() == generation &&
               who.mind().activity.actor.get() == this;
    };
    const on_out_of_scope clear_replaced_glide( [&]() {
        if( lifetime && !still_current() && who.mind().activity.id() != ACT_GLIDE &&
            who.has_effect( effect_gliding ) ) {
            end_glide_effect( who );
        }
    } );
    static const std::array<tripoint_rel_ms, 8> headings = {{
            tripoint_rel_ms::south, tripoint_rel_ms::south_west, tripoint_rel_ms::west,
            tripoint_rel_ms::north_west, tripoint_rel_ms::north, tripoint_rel_ms::north_east,
            tripoint_rel_ms::east, tripoint_rel_ms::south_east
        }
    };
    const tripoint_abs_ms origin = who.pos_abs();
    const tripoint_abs_ms newpos = origin + headings[jump_direction];
    map &here = target_map( who );
    tripoint_bub_ms checknewpos = here.get_bub( newpos );
    if( !ccb::domains::maps::is_open_air( here,  who.pos_bub( here ) ) ) {
        who.add_msg_player_or_npc( m_good, _( "You come to a gentle landing." ),
                                   _( "<npcname> comes to a gentle landing." ) );
        finish_gliding( act, who );
        return;
    }
    const bool can_continue = ccb::domains::character::can_fly( who );
    if( !still_current() || who.pos_abs() != origin ) {
        return;
    }
    checknewpos = here.get_bub( newpos );
    if( !here.inbounds( newpos ) || here.impassable( checknewpos ) || !can_continue ) {
        if( here.inbounds( newpos ) && here.impassable( checknewpos ) ) {
            who.add_msg_player_or_npc( m_bad,
                                       _( "You collide with %s, bringing an abrupt halt to your glide." ),
                                       _( "<npcname> collides with %s, bringing an abrupt halt to their glide." ),
                                       here.tername( checknewpos ) );
        }
        finish_gliding( act, who );
        return;
    }
    if( who.world() == nullptr || who.world()->creatures() == nullptr ) {
        finish_gliding( act, who );
        return;
    }
    const glide_collision_result collision = check_glide_creature_collision(
                who, *who.world()->creatures(), origin, newpos, still_current );
    if( collision == glide_collision_result::interrupted ) {
        return;
    }
    if( collision == glide_collision_result::halted ) {
        if( still_current() ) {
            finish_gliding( act, who );
        }
        return;
    }
    const bool descend = ++moved_tiles >= glide_distance;
    if( descend ) {
        moved_tiles = 0;
    }
    expected_position = newpos;
    who.move_to( newpos );
    if( !still_current() || who.pos_abs() != newpos ) {
        return;
    }
    if( descend ) {
        // Airborne descent is one vertical step, never a search for nearby stairs.
        const tripoint_bub_ms below = who.pos_bub( here ) + tripoint::below;
        if( ccb::domains::maps::is_open_air( here,  who.pos_bub( here ) ) && here.inbounds( below ) &&
            ccb::domains::maps::valid_move( here,  who.pos_bub( here ), below, false, true ) ) {
            const tripoint_abs_ms below_position = here.get_abs( below );
            if( who.world() != nullptr ) {
                ccb::domains::game::vertical_move( *who.world(), who, -1, true, false );
            }
            if( !still_current() ) {
                return;
            }
            if( who.pos_abs() != below_position && who.pos_abs() != newpos ) {
                // A trap or callback relocated us; do not carry the old flight
                // into another location on the next tick.
                finish_gliding( act, who );
                return;
            }
            expected_position = who.pos_abs();
        }
    }
    who.mod_moves( -who.get_speed() * 0.5 );
    here.set_seen_cache_dirty( who.posz() );
    if( who.world() != nullptr && &who == who.world()->primary_avatar() ) {
        ccb::domains::game::update_map( *who.world(), who );
    }
}

void glide_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "operator", operator_id );
    out.member( "expected_position", expected_position );
    out.member( "entry_position", entry_position );
    out.member( "moved_tiles", moved_tiles );
    out.member( "moves_total", moves_total );
    out.member( "jump_direction", jump_direction );
    out.member( "glide_distance", glide_distance );
    out.end_object();
}

std::unique_ptr<activity_actor> glide_activity_actor::deserialize( JsonValue &input )
{
    glide_activity_actor actor;
    const JsonObject data = input.get_object();
    data.read( "operator", actor.operator_id );
    data.read( "expected_position", actor.expected_position );
    data.read( "entry_position", actor.entry_position );
    data.read( "moved_tiles", actor.moved_tiles );
    data.read( "moves_total", actor.moves_total );
    data.read( "jump_direction", actor.jump_direction );
    data.read( "glide_distance", actor.glide_distance );
    return actor.clone();
}

void glide_activity_actor::finish( player_activity &act, Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime || !bind_operator( who ) ) {
        act.set_to_null();
        return;
    }
    who.add_msg_player_or_npc( m_good, _( "You come to a gentle landing." ),
                               _( "<npcname> comes to a gentle landing." ) );
    finish_gliding( act, who );
    if( lifetime && who.world() != nullptr && &who == who.world()->primary_avatar() ) {
        ccb::domains::game::update_map( *who.world(), who );
    }
}

void glide_activity_actor::canceled( player_activity &act, Character &who )
{
    if( bind_operator( who ) ) {
        finish_gliding( act, who );
    } else {
        act.set_to_null();
    }
}

void pull_creature_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void pull_creature_activity_actor::finish( player_activity &act, Character &who )
{
    ccb::domains::character::longpull_interactive( who, who.mutation_name( mutation_pulling ) );
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
    if( cs != nullptr && cs->has_pending_choice() ) {
        return;
    }
    act.set_to_null();
}

void pull_creature_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "mutation_pulling", mutation_pulling );
    jsout.end_object();
}

std::unique_ptr<activity_actor> pull_creature_activity_actor::deserialize( JsonValue &jsin )
{
    pull_creature_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "mutation_pulling", actor.mutation_pulling );
    return actor.clone();
}


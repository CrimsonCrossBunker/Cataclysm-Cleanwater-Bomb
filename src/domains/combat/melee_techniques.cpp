#include "domains/combat/melee.h"

#include "combat_internal.h"

#include "domains/creatures/mounted_charge.h"
#include <algorithm>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/map/map.h"
#include "domains/character/character.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_hit_by_player( "hit_by_player" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_martial_grapple( "martial_grapple" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_tied( "tied" );
static const efftype_id effect_webbed( "webbed" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_CANNOT_GAIN_EFFECTS( "CANNOT_GAIN_EFFECTS" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const skill_id skill_unarmed( "unarmed" );

std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id> ccb::domains::character::pick_technique(
    const Character &char_self,
    Creature const &t, const item_location &weap, bool crit,
    bool dodge_counter, bool block_counter, const std::vector<matec_id> &blacklist )
{
    const std::vector<matec_id> all = char_self.progression().martial_arts_data->get_all_techniques(
                                          weap, char_self );

    std::vector<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>> possible;

    for( const matec_id &tec_id : all ) {
        add_msg_debug( debugmode::DF_MELEE, "Evaluating technique %s", tec_id->name );

        // Manually activated techniques are selected through the active
        // technique menu and must never be chosen by an ordinary attack.
        if( tec_id->manual_activation ) {
            continue;
        }

        if( find( blacklist.begin(), blacklist.end(), tec_id ) != blacklist.end() ) {
            add_msg_debug( debugmode::DF_MELEE, "Technique is on the blacklist, discarded" );
            continue;
        }

        auto tec = ccb::domains::character::evaluate_technique( char_self,  tec_id, t, weap, crit,
                   dodge_counter, block_counter );
        if( tec ) {
            possible.push_back( tec.value() );
            if( tec_id->weighting > 1 ) {
                for( int i = 1; i < tec_id->weighting; i++ ) {
                    possible.push_back( tec.value() );
                    add_msg_debug( debugmode::DF_MELEE, "Adding technique %s to the tech list (%d)", tec_id->name, i );
                }
            }
        }
    }

    return random_entry( t.world(),  possible, std::make_tuple( tec_none, attack_vector_id::NULL_ID(),
                         sub_bodypart_str_id::NULL_ID() ) );
}

time_duration ccb::domains::character::technique_cooldown_remaining( const Character &char_self,
        const matec_id &technique )
{
    time_duration remaining = char_self.progression().martial_arts_data->technique_cooldown_remaining(
                                  technique, calendar::now( char_self.world() ) );
    if( technique.is_valid() && !technique->grapple_action.empty() &&
        char_self.has_effect( technique->grapple_cooldown_effect() ) ) {
        remaining = std::max( remaining,
                              char_self.get_effect( technique->grapple_cooldown_effect() ).get_duration() );
    }
    return remaining;
}

void ccb::domains::character::start_technique_cooldown( Character &char_self,
        const matec_id &technique )
{
    char_self.progression().martial_arts_data->start_technique_cooldown( technique,
            technique->activation_cooldown( char_self ), calendar::now( char_self.world() ) );
}

std::vector<std::pair<matec_id, time_duration>> ccb::domains::character::active_technique_cooldowns(
            const Character &char_self )
{
    std::vector<std::pair<matec_id, time_duration>> result;
    for( const ma_technique &technique : ma_technique::get_all() ) {
        const time_duration remaining = ccb::domains::character::technique_cooldown_remaining( char_self,
                                        technique.id );
        if( remaining > 0_turns ) {
            result.emplace_back( technique.id, remaining );
        }
    }
    return result;
}

std::vector<matec_id> ccb::domains::character::active_techniques( const Character &char_self,
        const bool include_unavailable )
{
    std::vector<matec_id> available;
    std::set<matec_id> seen;
    std::vector<matec_id> candidates = char_self.progression().martial_arts_data->get_all_techniques(
                                           char_self.used_weapon(), char_self );
    const item_location wielded = char_self.get_wielded_item();
    if( wielded && ccb::domains::items::has_technique( *( wielded ),  tec_mounted_charge ) ) {
        candidates.push_back( tec_mounted_charge );
    }
    if( char_self.is_mounted() ) {
        candidates.push_back( tec_wild_charge );
    }
    const time_point now = calendar::now( char_self.world() );
    for( const matec_id &id : candidates ) {
        if( !id.is_valid() || !id->can_activate() || !seen.insert( id ).second ) {
            continue;
        }
        if( !include_unavailable && ( !id->is_valid_character( char_self ) ||
                                      char_self.progression().martial_arts_data->technique_cooldown_remaining( id, now ) > 0_turns ||
                                      !id->activation_allowed( char_self, "menu" ) ) ) {
            continue;
        }
        if( id == tec_mounted_charge ) {
            if( !include_unavailable && ( !char_self.is_mounted() || !char_self.body_state().mounted_creature ||
                                          char_self.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) ) {
                continue;
            }
            // Mounted charge is an explicit weapon action; use the actual
            // wielded item even when the selected style suppresses weapon use.
            if( !wielded || !wielded->type->mounted_charge ||
                !wielded->type->mounted_charge->valid() ) {
                continue;
            }
        }
        available.push_back( id );
    }
    return available;
}

ret_val<void> ccb::domains::character::active_technique_availability( const Character &char_self,
        const matec_id &technique )
{
    const std::vector<matec_id> known = ccb::domains::character::active_techniques( char_self,  true );
    if( std::find( known.begin(), known.end(), technique ) == known.end() ) {
        return ret_val<void>::make_failure( _( "Technique not available with this style and weapon." ) );
    }
    if( char_self.has_flag( json_flag_CANNOT_ATTACK ) ||
        ( char_self.is_mounted() && char_self.body_state().mounted_creature &&
          char_self.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) ) {
        return ret_val<void>::make_failure( _( "You cannot attack right now." ) );
    }
    const time_point now = calendar::now( char_self.world() );
    time_duration remaining = char_self.progression().martial_arts_data->technique_cooldown_remaining(
                                  technique, now );
    if( technique == tec_mounted_charge || technique == tec_wild_charge ) {
        remaining = std::max( remaining,
                              char_self.progression().martial_arts_data->technique_cooldown_remaining(
                                  technique == tec_mounted_charge ? tec_wild_charge : tec_mounted_charge,
                                  now ) );
        if( !char_self.is_mounted() || !char_self.body_state().mounted_creature ||
            char_self.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            return ret_val<void>::make_failure( _( "Requires an animal mount." ) );
        }
        if( ccb::domains::creatures::get_load_weight( *char_self.body_state().mounted_creature ) >
            char_self.body_state().mounted_creature->weight_capacity() ) {
            return ret_val<void>::make_failure( _( "The mount is overloaded." ) );
        }
        if( technique == tec_wild_charge && !char_self.is_running() ) {
            return ret_val<void>::make_failure( _( "The mount must be trotting to charge." ) );
        }
    }
    if( remaining > 0_turns ) {
        return ret_val<void>::make_failure( _( "Cooldown: %s" ), to_string( char_self.world(),
                                            remaining ) );
    }
    if( !technique->is_valid_character( char_self ) ) {
        return ret_val<void>::make_failure( _( "Technique requirements are not met." ) );
    }
    if( !technique->activation_allowed( char_self, "menu" ) ) {
        return ret_val<void>::make_failure( _( "Activation conditions are not met." ) );
    }
    return ret_val<void>::make_success();
}

std::string ccb::domains::character::active_technique_cooldowns_text( const Character &char_self )
{
    const time_point now = calendar::now( char_self.world() );
    if( !char_self.progression().martial_arts_data->has_active_technique_cooldowns( now ) ) {
        return std::string();
    }
    // Pure HUD display query: must never consume or mutate the simulation RNG stream
    // via bodypart::get_limb_techs() during sidebar redraws or snapshot captures.
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( char_self.world() ) );
    std::string text;
    int shown = 0;
    int hidden = 0;
    for( const matec_id &technique : ccb::domains::character::active_techniques( char_self,  true ) ) {
        const time_duration remaining =
            char_self.progression().martial_arts_data->technique_cooldown_remaining( technique,
                    now );
        if( remaining <= 0_turns ) {
            continue;
        }
        if( shown >= 3 ) {
            ++hidden;
            continue;
        }
        if( !text.empty() ) {
            text += "; ";
        }
        text += string_format( _( "%1$s: %2$s" ), technique->name.translated(),
                               to_string( char_self.world(), remaining ) );
        ++shown;
    }
    if( hidden > 0 ) {
        text += string_format( _( "; +%d" ), hidden );
    }
    return text;
}

int ccb::domains::character::active_technique_range( const Character &char_self,
        const matec_id &technique )
{
    if( !technique.is_valid() || !technique->can_activate() ) {
        return 0;
    }
    if( technique->reach_ok || technique->reach_tec ) {
        const item_location weapon = char_self.used_weapon();
        return weapon ? ccb::domains::items::current_reach_range( *( weapon ),  char_self ).first : 1;
    }
    return 1;
}

static bool validate_grapple_target_and_state( Character &attacker, Creature &target,
        const ma_technique &technique, const monster *creature, const Character *person )
{
    if( ( attacker.world() != nullptr &&
          attacker.world()->controls() != nullptr ? attacker.world()->controls()->controlled(
              attacker ) : attacker.has_native_player_control() ) &&
        attacker.get_grab_type() != object_type::NONE ) {
        attacker.add_msg_if_player( m_info, _( "Release the object you are dragging before grappling." ) );
        return false;
    }
    if( target.is_hallucination() || target.has_flag( mon_flag_IMMOBILE ) ||
        target.has_flag( json_flag_CANNOT_MOVE ) || target.has_flag( mon_flag_PLASTIC ) ||
        ( creature && ( creature->type->bodytype == "blob" || creature->type->bodytype == "snake" ||
                        creature->type->bodytype == "fish" ) ) ||
        ( person && ( person->is_mounted() || person->body_state().in_vehicle ||
                      person->has_effect( effect_incorporeal ) ) ) ||
        target.has_effect( effect_ridden ) ||
        target.has_effect( effect_harnessed ) ||
        target.has_effect( effect_tied ) ) {
        attacker.add_msg_if_player( m_info, _( "You cannot get a safe grappling grip on this target." ) );
        return false;
    }
    if( target.is_immune_effect( effect_martial_grapple ) ||
        target.has_flag( json_flag_CANNOT_GAIN_EFFECTS ) ) {
        return false;
    }
    const bool holding = target.has_effect( effect_martial_grapple ) &&
                         target.get_effect( effect_martial_grapple ).get_source().get_character_id() == attacker.getID();
    if( technique.grapple_action != "hold" && !holding ) {
        attacker.add_msg_if_player( m_info, _( "You must first establish your own grappling grip." ) );
        return false;
    }
    if( technique.grapple_action == "hold" && target.has_effect( effect_martial_grapple ) &&
        !holding ) {
        return false;
    }
    return true;
}

static bool build_grapple_plan( Character &attacker, Creature &target,
                                const ma_technique &technique,
                                ccb::sim::scripting::GrapplePlan &plan )
{
    const int size_difference = static_cast<int>( target.get_size() ) -
                                static_cast<int>( attacker.get_size() );
    if( !technique.lua_platform_grapple_handler.empty() ) {
        const std::optional<ccb::sim::scripting::GrapplePlan> scripted =
            ccb::sim::scripting::domain_script_port( attacker.world() ).invoke_technique_grapple_handler(
                technique.id.str(), technique.lua_platform_mod, technique.lua_platform_grapple_handler,
                attacker, target, technique.grapple_power, technique.grapple_stamina );
        if( !scripted ) {
            return false;
        }
        plan = *scripted;
    } else {
        const float capacity = std::max( 1.0f, ( attacker.get_str() * 10.0f +
                                         attacker.get_skill_level( skill_unarmed ) * 5.0f ) *
                                         technique.grapple_power / 100.0f );
        const float load = units::to_kilogram( target.get_weight() ) / capacity;
        plan.allowed = size_difference <= 1 && load <= 1.0f;
        if( plan.allowed ) {
            plan.stamina_cost = technique.grapple_stamina +
                                static_cast<int>( technique.grapple_stamina * load );
            plan.move_cost = static_cast<int>( 100 + 100 * load + std::max( 0, size_difference ) * 25 );
            plan.duration_turns = technique.grapple_action == "hold" ?
                                  std::max( 2, static_cast<int>( 6 - 3 * load ) - std::max( 0, size_difference ) ) :
                                  std::max( 1, static_cast<int>( 4 - 2 * load ) - std::max( 0, size_difference ) );
            plan.damage = std::max( 1.0f, ( attacker.get_str() +
                                            attacker.get_skill_level( skill_unarmed ) ) *
                                    technique.grapple_power / 100.0f * ( 1.0f - load * 0.5f ) *
                                    technique.damage_multiplier( attacker, damage_bash ) /
                                    ( 1.0f + 0.5f * std::max( 0, size_difference ) ) );
        }
    }
    if( !plan.allowed ) {
        attacker.add_msg_if_player( m_info, _( "That target is too large or heavy for this technique." ) );
        return false;
    }
    if( attacker.get_stamina() < plan.stamina_cost ) {
        attacker.add_msg_if_player( m_info,
                                    _( "You lack the stamina to grapple a target of this weight." ) );
        return false;
    }
    return true;
}

static bool check_grapple_space_and_restraints( Character &attacker, Creature &target,
        const ma_technique &technique, const monster *creature, const Character *person,
        map &here, const tripoint_bub_ms &retreat )
{
    if( technique.grapple_action != "hold" ) {
        for( const efftype_id &restraint : {
                 effect_beartrap, effect_webbed,
                 effect_lightsnare, effect_heavysnare,
                 effect_crushed, effect_in_pit
             } ) {
            if( attacker.has_effect( restraint ) || target.has_effect( restraint ) ) {
                attacker.add_msg_if_player( m_info,
                                            _( "A restraint prevents you from completing the technique." ) );
                return false;
            }
        }
        if( attacker.has_effect_with_flag( flag_EFFECT_IMPEDING ) ||
            target.has_effect_with_flag( flag_EFFECT_IMPEDING ) ) {
            return false;
        }
        if( here.impassable( retreat ) || !ccb::domains::maps::has_floor_or_support( here, retreat ) ||
            ( attacker.world() != nullptr && attacker.world()->creatures() != nullptr &&
              attacker.world()->creatures()->creature_at( retreat, true ) ) ||
            !ccb::domains::maps::valid_move( here, attacker.pos_bub(), retreat, false, true ) ||
            here.veh_at( retreat ) || here.veh_at( attacker.pos_bub() ) ||
            here.veh_at( target.pos_bub() ) ||
            ( technique.grapple_action == "drag" &&
              ( ( creature && !creature->can_move_to( attacker.pos_bub() ) ) ||
                ( person && here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, attacker.pos_bub() ) ) ||
                here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, retreat ) ||
                attacker.has_effect( effect_grabbed ) ||
                attacker.has_effect( effect_beartrap ) ||
                attacker.has_effect( effect_tied ) ||
                attacker.has_flag( json_flag_CANNOT_MOVE ) ) ) ) {
            attacker.add_msg_if_player( m_info,
                                        _( "There is no safe, clear space behind you for this technique." ) );
            return false;
        }
    }
    if( technique.grapple_action == "throw" && target.is_immune_effect( effect_downed ) ) {
        attacker.add_msg_if_player( m_info, _( "This target cannot be thrown off its feet." ) );
        return false;
    }
    return true;
}

static void execute_grapple_action( Character &attacker, Creature &target,
                                    const ma_technique &technique,
                                    const ccb::sim::scripting::GrapplePlan &plan,
                                    map &here, const tripoint_bub_ms &retreat,
                                    const tripoint_abs_ms &previous_absolute )
{
    attacker.mod_stamina( -plan.stamina_cost );
    attacker.mod_moves( -plan.move_cost );
    attacker.add_effect( technique.grapple_cooldown_effect(), technique.grapple_cooldown );
    target.on_attacked( attacker );
    if( technique.grapple_action == "hold" &&
        attacker.world() != nullptr && attacker.world()->creatures() != nullptr ) {
        for( Creature &other : attacker.world()->creatures()->all_creatures() ) {
            if( other.has_effect( effect_martial_grapple ) &&
                other.get_effect( effect_martial_grapple ).get_source().get_character_id() == attacker.getID() ) {
                other.remove_effect( effect_martial_grapple );
            }
        }
        target.add_effect( effect_source( &attacker ), effect_martial_grapple,
                           time_duration::from_turns( plan.duration_turns ) );
        attacker.add_msg_player_or_npc( _( "You establish a grappling grip on %s!" ),
                                        _( "<npcname> establishes a grappling grip on %s!" ), target.disp_name() );
    } else if( technique.grapple_action == "drag" ) {
        const tripoint_bub_ms previous = attacker.pos_bub();
        attacker.setpos( here, retreat );
        ccb::domains::character::set_underwater( attacker, false );
        target.setpos( here, previous );
        ccb::domains::maps::creature_on_trap( here, attacker );
        ccb::domains::maps::creature_on_trap( here, target );
        attacker.add_msg_player_or_npc( _( "You step back, dragging %s with you!" ),
                                        _( "<npcname> steps back, dragging %s along!" ), target.disp_name() );
    } else {
        target.remove_effect( effect_martial_grapple );
        target.setpos( here, retreat );
        target.add_effect( effect_source( &attacker ), effect_downed,
                           time_duration::from_turns( plan.duration_turns ) );
        target.deal_damage( &attacker, bodypart_id( "torso" ), damage_instance( damage_bash,
                            plan.damage ) );
        target.check_dead_state( &here );
        ccb::domains::maps::creature_on_trap( here, target );
        attacker.add_msg_player_or_npc( _( "You throw %s to the ground!" ),
                                        _( "<npcname> throws %s to the ground!" ), target.disp_name() );
    }
    if( ( attacker.world() != nullptr &&
          attacker.world()->controls() != nullptr ? attacker.world()->controls()->controlled(
              attacker ) : attacker.has_native_player_control() ) ) {
        target.add_effect( effect_hit_by_player, 1_minutes );
    }
    attacker.practice( skill_unarmed, 3 );
    if( technique.grapple_action == "drag" &&
        attacker.world() != nullptr && attacker.world()->primary_character() == &attacker ) {
        ccb::domains::game::update_map( *attacker.world(), attacker );
        cata_event_dispatch::avatar_moves( previous_absolute, attacker, here );
    }
}

static bool use_grapple_technique( Character &attacker, Creature &target,
                                   const ma_technique &technique )
{
    const monster *const creature = target.as_monster();
    const Character *const person = target.as_character();
    if( !validate_grapple_target_and_state( attacker, target, technique, creature, person ) ) {
        return false;
    }
    ccb::sim::scripting::GrapplePlan plan;
    if( !build_grapple_plan( attacker, target, technique, plan ) ) {
        return false;
    }
    map &here = target_map( attacker );
    const tripoint_abs_ms previous_absolute = attacker.pos_abs();
    const tripoint_rel_ms direction = target.pos_bub() - attacker.pos_bub();
    const tripoint_bub_ms retreat = attacker.pos_bub() - direction;
    if( !check_grapple_space_and_restraints( attacker, target, technique, creature, person, here,
            retreat ) ) {
        return false;
    }
    execute_grapple_action( attacker, target, technique, plan, here, retreat, previous_absolute );
    return true;
}



static std::optional<ccb::sim::scripting::TechniquePositionPlan> prepare_position_technique(
    const map &here, const Character &actor, const tripoint_bub_ms &position,
    const matec_id &technique, const std::string_view phase )
{
    creature_tracker *const creatures = actor.world() != nullptr ? actor.world()->creatures() : nullptr;
    if( creatures == nullptr || !technique.is_valid() || !technique->targets_position() ||
        !technique->can_activate() || !technique->activation_allowed( actor, "start" ) ||
        !technique->is_valid_character( actor ) ||
        ccb::domains::character::technique_cooldown_remaining( actor,  technique ) > 0_turns ||
        actor.has_flag( json_flag_CANNOT_ATTACK ) || actor.is_mounted() ||
        actor.in_sleep_state() || actor.has_effect( effect_incorporeal ) ||
        !here.inbounds( position ) || position.z() != actor.pos_bub().z() ||
        rl_dist( actor.pos_bub(), position ) != 1 || !actor.sees( here, position ) ||
        creatures->creature_at( position, true ) || here.veh_at( position ) ) {
        return std::nullopt;
    }
    const std::vector<matec_id> granted = ccb::domains::character::active_techniques( actor );
    if( std::find( granted.begin(), granted.end(), technique ) == granted.end() ||
        !actor.progression().martial_arts_data->choose_attack_vector( actor, technique ) ) {
        return std::nullopt;
    }
    const auto plan = ccb::sim::scripting::domain_script_port(
                          here.world() ).invoke_technique_position_handler(
                          technique.str(), technique->lua_platform_mod,
                          technique->lua_platform_apply_handler, actor, ccb::sim::scripting::to_domain_point3( position ),
                          phase );
    if( !plan || !plan->allowed || plan->stamina_cost > actor.get_stamina() ||
        creatures->creature_at( position, true ) || here.veh_at( position ) ||
        rl_dist( actor.pos_bub(), position ) != 1 || actor.pos_bub().z() != position.z() ) {
        return std::nullopt;
    }
    return plan;
}

bool ccb::domains::character::can_use_active_technique_at( const Character &char_self,
        const tripoint_bub_ms &position,
        const matec_id &technique )
{
    return prepare_position_technique(
               target_map( char_self ), char_self, position, technique, "target" ).has_value();
}

bool ccb::domains::character::use_active_technique( Character &char_self,
        const tripoint_bub_ms &position,
        const matec_id &technique )
{
    map &here = target_map( char_self );
    const auto plan = prepare_position_technique( here, char_self, position, technique, "execute" );
    if( !plan ) {
        return false;
    }
    char_self.mod_stamina( -plan->stamina_cost );
    char_self.mod_moves( -plan->move_cost );
    ccb::domains::character::start_technique_cooldown( char_self,  technique );
    char_self.add_msg_if_player( m_info, _( "You perform %s." ), technique->name.translated() );
    if( plan->bash_power > 0 ) {
        ccb::domains::maps::bash( here, position, plan->bash_power );
    }
    return true;
}

static bool technique_path_clear( const Character &attacker, const Creature &target,
                                  const item_location &weapon )
{
    // Spears can pass through thin obstacles, but never through another creature.
    map &here = target_map( attacker );
    creature_tracker *const tracker = attacker.world() ? attacker.world()->creatures() : nullptr;
    std::vector<tripoint_bub_ms> path = line_to( attacker.pos_bub(), target.pos_bub() );
    path.pop_back();
    for( const tripoint_bub_ms &point : path ) {
        if( ( tracker && tracker->creature_at( point, true ) ) ||
            ( here.impassable( point ) && !( weapon && weapon->has_flag( flag_SPEAR ) &&
                                             here.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE, point ) ) ) ) {
            return false;
        }
    }
    return true;
}

bool ccb::domains::character::use_active_technique( Character &char_self,  Creature &target,
        const matec_id &technique )
{
    if( !technique.is_valid() || technique->targets_position() || technique == tec_mounted_charge ||
        technique == tec_wild_charge ||
        !technique->can_activate() || !technique->activation_allowed( char_self, "start" ) ||
        &target == ( &char_self ) || target.is_dead_state() ||
        !technique->activation_allowed( char_self, "target", &target ) ||
        char_self.has_flag( json_flag_CANNOT_ATTACK ) ||
        ( char_self.is_mounted() && char_self.body_state().mounted_creature &&
          char_self.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) ||
        char_self.pos_bub().z() != target.pos_bub().z() ) {
        return false;
    }
    // Limb techniques and attack vectors are sampled before the slow-weapon prompt.
    auto &rng = ccb::sim::random::engine( char_self.world() );
    restore_on_out_of_scope restore_rng( rng );
    if( !active_technique_availability( char_self, technique ).success() ||
        !technique->activation_allowed( char_self, "start" ) ) {
        return false;
    }
    const item_location weapon = char_self.used_weapon();
    const int distance = rl_dist( char_self.pos_bub(), target.pos_bub() );
    if( distance < 1 ||
        distance > ccb::domains::character::active_technique_range( char_self,  technique ) ||
        ( distance == 1 && !char_self.is_adjacent( &target, false ) ) ||
        ( technique->reach_tec && ( !weapon ||
                                    ccb::domains::items::current_reach_range( *( weapon ),  char_self ).first <= 1 ) ) ) {
        return false;
    }

    if( !technique_path_clear( char_self, target, weapon ) ) {
        return false;
    }

    const character_action_guard actor( char_self );
    restore_on_out_of_scope restore_reach( char_self.body_state().reach_attacking );
    char_self.body_state().reach_attacking = technique->reach_tec || distance > 1;
    const std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>> selected =
                ccb::domains::character::evaluate_technique( char_self,  technique, target, weapon, false, false,
                        false, true );
    if( !selected || ( distance > 1 && !std::get<1>( *selected )->weapon ) ) {
        return false;
    }
    const time_duration cooldown = technique->activation_cooldown( char_self );
    const auto before_attack = rng;
    const bool grapple = !technique->grapple_action.empty();
    const bool executed = grapple ?
                          use_grapple_technique( char_self, target, *technique ) :
                          char_self.melee_attack( target, false, technique, true, -1, selected );
    // Refusing a prompt rewinds selection, but a counterattack owns its rolls.
    if( executed || grapple || rng != before_attack ) {
        restore_rng.cancel();
    }
    if( !actor ) {
        restore_reach.cancel();
        return executed;
    }
    if( executed ) {
        char_self.progression().martial_arts_data->start_technique_cooldown( technique, cooldown,
                calendar::now( char_self.world() ) );
    }
    return executed;
}


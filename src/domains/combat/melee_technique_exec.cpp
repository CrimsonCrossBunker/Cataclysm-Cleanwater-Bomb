#include "domains/combat/melee.h"

#include "combat_internal.h"

#include "domains/creatures/mounted_charge.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/game/world_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    return who.active_map();
}
} // namespace

static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_amigara( "amigara" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_stunned( "stunned" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_GRAB_FILTER( "GRAB_FILTER" );
static const json_character_flag json_flag_NULL( "NULL" );
static const matec_id WBLOCK_1( "WBLOCK_1" );

std::optional<std::tuple<matec_id, attack_vector_id, sub_bodypart_str_id>>
ccb::domains::character::evaluate_technique( const Character &char_self,  const matec_id &tec_id, Creature const &t, const item_location &weap,
                               bool crit, bool dodge_counter, bool block_counter,
                               bool manual_activation )
{
    // this could be more robust but for now it should work fine
    bool is_loaded = weap && ccb::domains::items::is_magazine_full( *(weap) );

    if( tec_id->targets_position() ) {
        return std::nullopt;
    }
    if( !manual_activation && !tec_id->activation_allowed( char_self, "target", &t ) ) {
        return std::nullopt;
    }

    // ignore "dummy" techniques like WBLOCK_1
    if( tec_id->dummy ) {
        add_msg_debug( debugmode::DF_MELEE, "Dummy technique, attack discarded" );
        return std::nullopt;
    }

    // skip defensive techniques
    if( tec_id->defensive ) {
        add_msg_debug( debugmode::DF_MELEE, "Defensive technique, attack discarded" );
        return std::nullopt;
    }

    // Ignore this technique if we fail the dialog conditions
    if( tec_id->has_condition ) {
        const_dialogue d( get_const_talker_for( char_self ), get_const_talker_for( t ) );
        if( !tec_id->condition( d ) ) {
            add_msg_debug( debugmode::DF_MELEE, "Conditionals failed, attack discarded" );
            return std::nullopt;
        }
    }

    // skip wall adjacent techniques if not next to a wall
    if( tec_id->wall_adjacent &&
        !ccb::domains::maps::is_wall_adjacent( target_map( char_self ), char_self.pos_bub() ) ) {
        add_msg_debug( debugmode::DF_MELEE, "No adjacent walls found, attack discarded" );
        return std::nullopt;
    }

    // skip non reach ok techniques if reach attacking
    if( !( tec_id->reach_ok || tec_id->reach_tec ) && char_self.body_state().reach_attacking ) {
        add_msg_debug( debugmode::DF_MELEE, "Not usable with reach attack, attack discarded" );
        return std::nullopt;
    }

    // skip reach techniques if not reach attacking
    if( tec_id->reach_tec && !char_self.body_state().reach_attacking ) {
        add_msg_debug( debugmode::DF_MELEE, "Only usable with reach attack, attack discarded" );
        return std::nullopt;
    }

    // skip dodge counter techniques if it's not a dodge count, and vice versa
    if( dodge_counter != tec_id->dodge_counter ) {
        add_msg_debug( debugmode::DF_MELEE, "%s a dodge counter, discarded",
                       dodge_counter ? "Looking for" :
                       "Attack is" );
        return std::nullopt;
    }
    // likewise for block counters
    if( block_counter != tec_id->block_counter ) {
        add_msg_debug( debugmode::DF_MELEE, "%s a block counter, attack discarded",
                       block_counter ? "Looking for" : "Attack is" );
        return std::nullopt;
    }

    // Don't counter if it would exhaust moves.
    if( tec_id->block_counter || tec_id->dodge_counter ) {
        item &used_weap = char_self.used_weapon() ? *char_self.used_weapon() : null_item_reference();
        float move_cost = char_self.attack_speed( used_weap );
        move_cost *= tec_id->move_cost_multiplier( char_self );
        move_cost += tec_id->move_cost_penalty( char_self );
        float move_mult = ccb::domains::character::exertion_adjusted_move_multiplier( char_self,  EXTRA_EXERCISE );
        move_cost *= ( 1.0f / move_mult );
        if( char_self.get_moves() + char_self.get_speed() - move_cost < 0 ) {
            add_msg_debug( debugmode::DF_MELEE,
                           "Counter technique would exhaust remaining moves, attack discarded" );
            return std::nullopt;
        }
    }

    // if critical then select only from critical tecs
    // but allow the technique if its crit ok
    if( ( manual_activation && tec_id->crit_tec ) ||
        ( !manual_activation && !tec_id->crit_ok && ( crit != tec_id->crit_tec ) ) ) {
        add_msg_debug( debugmode::DF_MELEE, "Attack is%s critical, attack discarded", crit ? "" : "n't" );
        return std::nullopt;
    }

    // if the technique needs a loaded weapon and it isn't loaded skip it
    if( tec_id->needs_ammo && !is_loaded ) {
        add_msg_debug( debugmode::DF_MELEE, "No ammo, attack discarded" );
        return std::nullopt;
    }

    // don't apply disarming techniques to someone without a weapon
    // TODO: these are the stat requirements for tec_disarm
    // dice(   get_dex() +    get_skill_level("unarmed"),  8) >
    // dice(p->get_dex() + p->get_skill_level("melee"),   10))
    if( tec_id->disarms && !t.has_weapon() ) {
        add_msg_debug( debugmode::DF_MELEE,
                       "Disarming technique against unarmed opponent, attack discarded" );
        return std::nullopt;
    }

    if( tec_id->take_weapon && ( char_self.has_weapon() || !t.has_weapon() ) ) {
        add_msg_debug( debugmode::DF_MELEE, "Weapon-taking technique %s, attack discarded",
                       char_self.has_weapon() ? "while armed" : "against an unarmed opponent" );
        return std::nullopt;
    }

    // if aoe, check if there are valid targets
    if( !tec_id->aoe.empty() && !ccb::domains::character::valid_aoe_technique( char_self,  t, tec_id.obj() ) ) {
        add_msg_debug( debugmode::DF_MELEE, "AoE technique witout valid AoE targets, attack discarded" );
        return std::nullopt;
    }

    // If we have negative weighting then roll to see if it's valid this time
    if( !manual_activation && tec_id->weighting < 0 &&
        !ccb::sim::random::chance( char_self.world(),  std::abs( tec_id->weighting ) ) ) {
        add_msg_debug( debugmode::DF_MELEE,
                       "Negative technique weighting failed weight roll, attack discarded" );
        return std::nullopt;
    }

    std::optional<std::pair<attack_vector_id, sub_bodypart_str_id>> vector;

    if( tec_id->is_valid_character( char_self ) ) {
        // We made it this far, choose an actual vector if possible
        vector = char_self.progression().martial_arts_data->choose_attack_vector( char_self, tec_id );
        if( vector ) {
            return std::make_tuple( tec_id, vector->first, vector->second );
        } else {
            add_msg_debug( debugmode::DF_MELEE, "No valid attack vector found, attack discarded" );
            return std::nullopt;
        }
    }

    return std::nullopt;
}

bool ccb::domains::character::valid_aoe_technique( const Character &char_self,  Creature const &t, const ma_technique &technique )
{
    std::vector<Creature *> dummy_targets;
    return ccb::domains::character::valid_aoe_technique( char_self,  t, technique, dummy_targets );
}

bool ccb::domains::character::valid_aoe_technique( const Character &char_self,  Creature const &t, const ma_technique &technique,
                                     std::vector<Creature *> &targets )
{
    map &here = target_map( char_self );

    const tripoint_bub_ms pos = char_self.pos_bub( here );
    const tripoint_bub_ms t_pos = t.pos_bub( here );

    if( technique.aoe.empty() ) {
        return false;
    }

    // pre-computed matrix of adjacent squares
    std::array<int, 9> offset_a = {{0, -1, -1, 1, 0, -1, 1, 1, 0 }};
    std::array<int, 9> offset_b = {{-1, -1, 0, -1, 0, 1, 0, 1, 1 }};

    // filter the values to be between -1 and 1 to avoid indexing the array out of bounds
    int dy = std::max( -1, std::min( 1, t_pos.y() - pos.y() ) );
    int dx = std::max( -1, std::min( 1, t_pos.x() - pos.x() ) );
    int lookup = dy + 1 + 3 * ( dx + 1 );

    if( char_self.world() == nullptr || char_self.world()->creatures() == nullptr ) {
        return false;
    }
    creature_tracker &creatures = *char_self.world()->creatures();
    //wide hits all targets adjacent to the attacker and the target
    if( technique.aoe == "wide" ) {
        //check if either (or both) of the squares next to our target contain a possible victim
        //offsets are a pre-computed matrix allowing us to quickly lookup adjacent squares
        tripoint_bub_ms left = pos + tripoint_rel_ms( offset_a[lookup], offset_b[lookup], 0 );
        tripoint_bub_ms right = pos + tripoint_rel_ms( offset_b[lookup], -offset_a[lookup], 0 );

        monster *const mon_l = creatures.creature_at<monster>( left );
        if( mon_l && mon_l->friendly == 0 ) {
            targets.push_back( mon_l );
        }
        monster *const mon_r = creatures.creature_at<monster>( right );
        if( mon_r && mon_r->friendly == 0 ) {
            targets.push_back( mon_r );
        }

        npc *const npc_l = creatures.creature_at<npc>( left );
        npc *const npc_r = creatures.creature_at<npc>( right );
        if( npc_l && npc_l->is_enemy() ) {
            targets.push_back( npc_l );
        }
        if( npc_r && npc_r->is_enemy() ) {
            targets.push_back( npc_r );
        }
        if( !targets.empty() ) {
            return true;
        }
    }

    if( technique.aoe == "impale" ) {
        // Impale hits the target and a single target behind them
        // Check if the square cardinally behind our target, or to the left / right,
        // contains a possible target.
        tripoint_bub_ms left = t_pos + tripoint_rel_ms( offset_a[lookup], offset_b[lookup], 0 );
        tripoint_bub_ms target_pos = t_pos + ( t.pos_bub() - char_self.pos_bub() );
        tripoint_bub_ms right = t_pos + tripoint_rel_ms( offset_b[lookup], -offset_b[lookup], 0 );

        monster *const mon_l = creatures.creature_at<monster>( left );
        monster *const mon_t = creatures.creature_at<monster>( target_pos );
        monster *const mon_r = creatures.creature_at<monster>( right );
        if( mon_l && mon_l->friendly == 0 ) {
            targets.push_back( mon_l );
        }
        if( mon_t && mon_t->friendly == 0 ) {
            targets.push_back( mon_t );
        }
        if( mon_r && mon_r->friendly == 0 ) {
            targets.push_back( mon_r );
        }

        npc *const npc_l = creatures.creature_at<npc>( left );
        npc *const npc_t = creatures.creature_at<npc>( target_pos );
        npc *const npc_r = creatures.creature_at<npc>( right );
        if( npc_l && npc_l->is_enemy() ) {
            targets.push_back( npc_l );
        }
        if( npc_t && npc_t->is_enemy() ) {
            targets.push_back( npc_t );
        }
        if( npc_r && npc_r->is_enemy() ) {
            targets.push_back( npc_r );
        }
        if( !targets.empty() ) {
            return true;
        }
    }

    if( targets.empty() && technique.aoe == "spin" ) {
        for( const tripoint_bub_ms &tmp : here.points_in_radius( pos, 1 ) ) {
            if( tmp == t_pos ) {
                continue;
            }
            monster *const mon = creatures.creature_at<monster>( tmp );
            if( mon && mon->friendly == 0 ) {
                targets.push_back( mon );
            }
            npc *const np = creatures.creature_at<npc>( tmp );
            if( np && np->is_enemy() ) {
                targets.push_back( np );
            }
        }
        //don't trigger circle for fewer than 2 targets
        if( targets.size() < 2 ) {
            targets.clear();
        } else {
            return true;
        }
    }
    return false;
}

bool character_martial_arts::has_technique( const Character &guy, const matec_id &id,
        const item &weap ) const
{
    return ccb::domains::items::has_technique( weap,  id ) ||
           style_selected->has_technique( guy, id );
}

static damage_unit &get_damage_unit( std::vector<damage_unit> &di, const damage_type_id &dt )
{
    static damage_unit nullunit( damage_type_id::NULL_ID(), 0, 0, 0, 0 );
    for( damage_unit &du : di ) {
        if( du.type == dt && du.amount > 0 ) {
            return du;
        }
    }

    return nullunit;
}

static void print_damage_info( const damage_instance &di )
{
    if( !debug_mode ) {
        return;
    }

    int total = 0;
    std::string ss;
    for( const damage_unit &du : di.damage_units ) {
        int amount = di.type_damage( du.type );
        total += amount;
        ss += du.type->name.translated() + ":" + std::to_string( amount ) + ",";
    }

    add_msg_debug( debugmode::DF_MELEE, "%stotal: %d", ss, total );
}

static void apply_technique_damage_and_effects( Character &attacker, Creature &t,
        const ma_technique &technique, damage_instance &di, int &move_cost,
        item_location &cur_weapon )
{
    add_msg_debug( debugmode::DF_MELEE, "Chose technique %s\ndmg before tec:", technique.name );
    print_damage_info( di );
    int rep = ccb::sim::random::range( attacker.world(),  technique.repeat_min, technique.repeat_max );
    add_msg_debug( debugmode::DF_MELEE, "Tech repeats %d times", rep );

    for( const damage_type &dt : damage_type::get_all() ) {
        float dam = technique.damage_bonus( attacker, dt.id );
        float arpen = technique.armor_penetration( attacker, dt.id );
        float mult = technique.damage_multiplier( attacker, dt.id );

        if( mult != 1 ) {
            di.mult_type_damage( technique.damage_multiplier( attacker, dt.id ), dt.id );
        }
        if( dam != 0 || arpen != 0 ) {
            di.add_damage( dt.id, dam, arpen, 1.0f, rep );
        }
    }
    add_msg_debug( debugmode::DF_MELEE, "dmg after attack" );
    print_damage_info( di );

    move_cost *= technique.move_cost_multiplier( attacker );
    // Flat movecosts scale with repeating techs
    move_cost += technique.move_cost_penalty( attacker ) * rep;

    // Add effects for each repeat of the tech
    const_dialogue d( get_const_talker_for( attacker ), get_const_talker_for( t ) );
    for( int i = 0; i < rep; i++ ) {
        for( const tech_effect_data &eff : technique.tech_effects ) {
            // Add the tech's effects if it rolls the chance and either did damage or ignores it
            if( ccb::sim::random::ratio( attacker.world(),  eff.chance, 100 ) && ( di.total_damage() != 0 ||
                    !eff.on_damage ) ) {
                const bool flag_matches = eff.req_flag == json_flag_NULL || attacker.has_flag( eff.req_flag );
                const bool condition_matches = !eff.has_condition || eff.condition( d );
                if( flag_matches && condition_matches ) {
                    t.add_effect( eff.id, time_duration::from_turns( eff.duration ), eff.permanent );
                    attacker.add_msg_if_player( m_good, _( eff.message ), t.disp_name() );
                }
            }
        }

        if( technique.down_dur > 0 && t.get_throw_resist() == 0 ) {
            t.add_effect( effect_downed, ccb::sim::random::range( attacker.world(),  1_turns,
                          time_duration::from_turns( technique.down_dur ) ) );
            damage_unit &bash = get_damage_unit( di.damage_units, damage_bash );
            if( bash.amount > 0 ) {
                bash.amount += 3;
            }
        }

        if( technique.stun_dur > 0 ) {
            t.add_effect( effect_stunned, ccb::sim::random::range( attacker.world(),  1_turns,
                          time_duration::from_turns( technique.stun_dur ) ) );
        }

        ccb::sim::scripting::domain_script_port( attacker.world() ).invoke_technique_application_handler(
                    technique.id.str(), technique.lua_platform_apply_mod,
                    technique.lua_platform_apply_handler, attacker, t, i + 1, rep,
                    di.total_damage(), cur_weapon ? cur_weapon.get_item()->typeId().str() : std::string() );
    }
}

static void apply_technique_ammo_and_side_switch( Character &attacker, map &here,
        const tripoint_bub_ms &pos, const tripoint_bub_ms &t_pos, Creature &t,
        const ma_technique &technique, item_location &cur_weapon )
{
    if( technique.needs_ammo ) {
        const itype_id current_ammo = cur_weapon.get_item()->ammo_current();
        // if the weapon needs ammo we now expend it
        ccb::domains::items::consume_one_shot( *( cur_weapon.get_item() ), here, pos, &attacker );
        // thing going off should be as loud as the ammo
        sounds::sound( here.world(), pos, current_ammo->ammo->loudness, sounds::sound_t::combat,
                       _( "Crack!" ), true );
        const itype_id casing = *current_ammo->ammo->casing;
        if( cur_weapon.get_item()->has_flag( flag_RELOAD_EJECT ) ) {
            ccb::domains::items::force_insert_item( *( cur_weapon.get_item() ),
                                                    item( casing ).set_flag( flag_CASING ),
                                                    pocket_type::MAGAZINE );
            cur_weapon.get_item()->on_contents_changed();
        }
    }

    if( technique.side_switch && !( t.has_flag( mon_flag_IMMOBILE ) ||
                                    t.has_flag( json_flag_CANNOT_MOVE ) ) ) {
        const tripoint_bub_ms b = t_pos;
        point_bub_ms new_;
        new_.x() = b.x() > pos.x() ? pos.x() - 1 : ( b.x() < pos.x() ? pos.x() + 1 : b.x() );
        new_.y() = b.y() > pos.y() ? pos.y() - 1 : ( b.y() < pos.y() ? pos.y() + 1 : b.y() );

        const tripoint_bub_ms dest{ new_, b.z() };
        if( here.world() != nullptr && ccb::domains::game::is_empty( *here.world(), dest ) ) {
            t.setpos( here, dest );
        }
    }
}

static void apply_technique_knockback( Character &attacker, map &here,
                                       const tripoint_bub_ms &pos, const tripoint_bub_ms &t_pos,
                                       Creature &t, Character *target_char,
                                       const ma_technique &technique )
{
    if( !technique.knockback_dist || t.has_flag( mon_flag_IMMOBILE ) ||
        t.has_flag( json_flag_CANNOT_MOVE ) ) {
        return;
    }
    const tripoint_bub_ms prev_pos = t_pos; // track target startpoint for knockback_follow
    const point_rel_ms kb_offset( ccb::sim::random::range( attacker.world(),
                                  -technique.knockback_spread, technique.knockback_spread ),
                                  ccb::sim::random::range( attacker.world(),  -technique.knockback_spread,
                                          technique.knockback_spread ) );
    tripoint_bub_ms kb_point( pos.x() + kb_offset.x(), pos.y() + kb_offset.y(), pos.z() );
    for( int dist = ccb::sim::random::range( attacker.world(),  1, technique.knockback_dist ); dist > 0;
         dist-- ) {
        t.knock_back_from( kb_point );
    }

    if( target_char && target_char->body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here, prev_pos );
    }

    // This technique makes the player follow into the tile the target was knocked from
    if( technique.knockback_follow ) {
        const optional_vpart_position vp0 = here.veh_at( pos );
        vehicle *const veh0 = veh_pointer_or_null( vp0 );
        bool to_swimmable = here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, prev_pos );
        bool to_deepwater = here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, prev_pos );

        bool move_issue =
            ( here.world() != nullptr && ccb::domains::game::is_dangerous_tile( *here.world(), prev_pos ) ) ||
            // Tile contains fire, etc
            ( to_swimmable && to_deepwater ) || // Dive into deep water
            attacker.is_mounted() ||
            ( veh0 != nullptr && std::abs( veh0->velocity ) > 100 ) || // Diving from moving vehicle
            ( veh0 != nullptr && here.world() != nullptr &&
              here.world()->primary_character() != nullptr &&
              veh0->player_in_control( here, *here.world()->primary_character() ) ) || // Player is driving
            attacker.has_effect( effect_amigara ) ||
            attacker.has_flag( json_flag_GRAB );
        if( !move_issue && t_pos != prev_pos && here.world() != nullptr ) {
            ccb::domains::game::place_player( *here.world(), prev_pos );
            ccb::domains::game::on_move_effects( *here.world() );
        }
    }
    // Remove our grab if we knocked back our grabber (if we can do so is handled by tech conditions)
    if( attacker.has_flag( json_flag_GRAB ) && t.has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
        for( const effect &eff : attacker.get_effects_with_flag( json_flag_GRAB ) ) {
            if( monster *m = t.as_monster() ) {
                if( m->is_grabbing( eff.get_bp().id() ) ) {
                    m->remove_grab( eff.get_bp().id() );
                    const std::string released_body_part_name = eff.get_bp()->name.translated();
                    attacker.remove_effect( eff.get_id(), eff.get_bp() );
                    add_msg_debug( debugmode::DF_MELEE, "Grabber %s knocked back, grab on %s removed",
                                   t.get_name(), released_body_part_name );
                }
            }
        }
    }
}

static void apply_technique_disarm_and_aoe( Character &attacker, map &here, Creature &t,
        Character *target_char, const ma_technique &technique )
{
    if( technique.take_weapon && !attacker.has_weapon() && target_char != nullptr &&
        target_char->is_armed() && !target_char->is_hallucination() ) {
        if( target_char->world() != nullptr && target_char->world()->primary_character() == target_char ) {
            attacker.add_msg_if_npc( _( "<npcname> disarms you and takes your weapon!" ) );
        } else {
            attacker.add_msg_player_or_npc( _( "You disarm %s and take their weapon!" ),
                                            _( "<npcname> disarms %s and takes their weapon!" ),
                                            target_char->get_name() );
        }
        attacker.wield( target_char->get_wielded_item() );
    }

    if( technique.disarms && target_char != nullptr && target_char->is_armed() &&
        !target_char->is_hallucination() ) {
        item weap = target_char->remove_weapon();
        here.add_item_or_charges( target_char->pos_bub(), weap );
        if( target_char->world() != nullptr && target_char->world()->primary_character() == target_char ) {
            attacker.add_msg_if_npc( _( "<npcname> disarms you!" ) );
        } else {
            attacker.add_msg_player_or_npc( _( "You disarm %s!" ),
                                            _( "<npcname> disarms %s!" ),
                                            target_char->get_name() );
        }
    }

    if( !technique.aoe.empty() ) {
        // Remember our moves and stamina; we don't want to consume them for every attack!
        const int temp_moves = attacker.get_moves();
        const int temp_stamina = attacker.get_stamina();

        std::vector<Creature *> targets;
        ccb::domains::character::valid_aoe_technique( attacker, t, technique, targets );

        // hit only one valid target (pierce through doesn't spread out)
        if( technique.aoe == "impale" ) {
            // TODO: what if targets is empty
            Creature *const v = random_entry( attacker.world(),  targets );
            targets.clear();
            targets.push_back( v );
        }

        int count_hit = 0;
        for( Creature *const c : targets ) {
            attacker.melee_attack( *c, false );
        }

        t.add_msg_if_player( m_good, n_gettext( "%d enemy hit!", "%d enemies hit!", count_hit ),
                             count_hit );
        // Extra attacks are free of charge (otherwise AoE attacks would SUCK)
        attacker.set_moves( temp_moves );
        attacker.set_stamina( temp_stamina );
    }
}

void Character::perform_technique( const ma_technique &technique, Creature &t,
                                   damage_instance &di,
                                   int &move_cost, item_location &cur_weapon )
{
    map &here = target_map( *this );
    const tripoint_bub_ms pos = pos_bub( here );
    const tripoint_bub_ms t_pos = t.pos_bub( here );

    apply_technique_damage_and_effects( *this, t, technique, di, move_cost, cur_weapon );
    apply_technique_ammo_and_side_switch( *this, here, pos, t_pos, t, technique, cur_weapon );
    Character *const target_char = t.as_character();
    apply_technique_knockback( *this, here, pos, t_pos, t, target_char, technique );
    apply_technique_disarm_and_aoe( *this, here, t, target_char, technique );

    ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook(
    "on_creature_performed_technique", {
        { "creature", static_cast<const Character *>( this ) },
        { "target", static_cast<const Creature *>( &t ) },
        {
            "technique", ccb::sim::scripting::DomainCallbackId {
                "martial_art_technique", technique.id.str()
            }
        },
        {
            "weapon", cur_weapon ?
            static_cast<const item *>( cur_weapon.get_item() ) : nullptr
        },
        { "damage", static_cast<double>( di.total_damage() ) },
        { "move_cost", std::int64_t { move_cost } }
    } );
}


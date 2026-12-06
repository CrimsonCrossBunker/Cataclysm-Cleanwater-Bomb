#define MP_ENABLED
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
#include <item.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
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

#include "character_split_internal.h"
#include "character_action_guard.h"
#include "domains/character/player_session_state.h"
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
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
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
#include "game_constants.h"
#include "init.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "lightmap.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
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
#include "sim/prompts/prompt_port_registry.h"
#include "sim/world/world_runtime.h"
#ifdef MP_ENABLED
    #include "mp_client_conn.h"
    #include "mp_gamestate.h"
    #include "mp_inventory_activity.h"
#endif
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
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"


static const anatomy_id anatomy_human_anatomy( "human_anatomy" );
static const damage_type_id damage_bash( "bash" );
static const move_mode_id move_mode_walk( "walk" );
static const quality_id qual_HAMMER( "HAMMER" );
static const start_location_id start_location_sloc_shelter_safe( "sloc_shelter_safe" );

int character_max_str = 20;
int character_max_dex = 20;
int character_max_per = 20;
int character_max_int = 20;




object_type Character::get_grab_type() const
{
    return body_state_.grab_type;
}


// *INDENT-OFF*
Character::Character() : Character( no_player_session_tag{} )
{
    mind_.player_session = std::make_unique<ccb::domains::character::PlayerSessionState>();
}

Character::Character( no_player_session_tag )
{
    body_state_.my_blood_type = blood_type::blood_O;
    body_state_.blood_rh_factor = true;
    body_state_.cached_organic_size = 1.0f;
    body_state_.str_max = 8;
    body_state_.dex_max = 8;
    body_state_.int_max = 8;
    body_state_.per_max = 8;
    ccb::domains::character::set_dodges_left( *this, 1);
    ccb::domains::character::set_free_dodges_left( *this, 0);
    // NPC/proxy construction and old saves need a defined resting baseline.
    // Character creation can still randomize it without changing constructor RNG.
    body_state_.avg_nat_bpm = 80;
    body_state_.blocks_left = 1;
    body_state_.ppen_str = 0;
    body_state_.ppen_dex = 0;
    body_state_.ppen_int = 0;
    body_state_.ppen_per = 0;
    body_state_.ppen_spd = 0;
    metabolism_.lifestyle = 0;
    metabolism_.daily_health = 0;
    metabolism_.health_tally = 0;
    metabolism_.hunger = 0;
    metabolism_.thirst = 0;
    metabolism_.sleepiness = 0;
    metabolism_.sleep_deprivation = 0;
    metabolism_.daily_sleep = 0_turns;
    metabolism_.continuous_sleep = 0_turns;
    metabolism_.radiation = 0;
    metabolism_.slow_rad = 0;
    set_stim( 0 );
    body_state_.arms_power_use = 0;
    body_state_.legs_power_use = 0;
    body_state_.arms_stam_mult = 1.0f;
    body_state_.legs_stam_mult = 1.0f;
    set_stamina( 10000 ); //Temporary value for stamina. It will be reset later from external json option.
    metabolism_.cardio_acc = 1000; // Temporary cardio accumulator. It will be updated when reset_cardio_acc is called.
    set_anatomy( anatomy_human_anatomy );
    ccb::domains::character::update_type_of_scent( *this,  true );
    metabolism_.pkill = 0;
    // 55 Mcal or 55k kcal
    metabolism_.healthy_calories = 55000000;
    metabolism_.base_cardio_acc = 1000;
    // this makes sure characters start with normal bmi
    metabolism_.stored_calories = metabolism_.healthy_calories - 1000000;
    ccb::domains::character::initialize_stomach_contents( *this );

    identity_.name.clear();
    identity_.custom_profession.clear();

    *mind_.path_settings = pathfinding_settings{ {}, 1000, 1000, 0, true, true, true, true, false, true, creature_size::medium };

    body_state_.move_mode = move_mode_walk;
    body_state_.desired_move_mode = move_mode_walk;
    mind_.next_expected_position = std::nullopt;
    invalidate_crafting_inventory();

    set_power_level( 0_kJ );
    identity_.cash = 0;
    body_state_.scent = 500;
    identity_.male = true;
    identity_.prof = profession::has_initialized() ? profession::generic() :
           nullptr; //workaround for a potential structural limitation, see player::create
    identity_.start_location = start_location_sloc_shelter_safe;
    moves = 100;
    metabolism_.oxygen = 0;
    body_state_.in_vehicle = false;
    body_state_.controlling_vehicle = false;
    body_state_.grab_point = tripoint_rel_ms::zero;
    inventory_.hauling = false;
    ccb::domains::character::set_focus( *this,  100 );
    inventory_.last_item = itype_id::NULL_ID();
    body_state_.sight_max = 9999;
    inventory_.last_batch = 0;
    identity_.death_drops = true;
    body_state_.nv_cached = false;
    inventory_.leak_level = 0.0f;
    inventory_.leak_level_dirty = true;
    body_state_.volume = 0;
    set_value( "THIEF_MODE", "THIEF_ASK" );
    for( const vitamin &v : vitamin::all() ) {
        metabolism_.vitamin_levels[v.id] = 0;
        metabolism_.daily_vitamins[v.id] = { 0,0 };
    }
    // Only call these if game data is finalized
    if( DynamicDataLoader::get_instance().is_data_finalized() && json_flag::is_ready() ) {
        ccb::domains::character::recalc_sight_limits( *this );
        body_state_.trait_flag_cache.clear();
        body_state_.bio_flag_cache.clear();
        calc_encumbrance();
        inventory_.worn.recalc_ablative_blocking(this);
    }
}
// *INDENT-ON*

Character::~Character() = default;
Character::Character( Character && ) noexcept( map_is_noexcept ) = default;
Character &Character::operator=( Character && ) noexcept( list_is_noexcept ) = default;

void Character::bind_world( ccb::sim::WorldRuntime *const w ) noexcept
{
    Creature::bind_world( w );
    inventory_.inv->bind_world( w );
    if( w != nullptr ) {
        inventory_.inv->visit_items( [w]( item * const it, item * ) {
            if( it != nullptr ) {
                ccb::domains::items::bind_item_world( *it, w );
            }
            return VisitResponse::NEXT;
        } );
    }
    if( w == nullptr ) {
        return;
    }
    if( !inventory_.weapon.is_null() ) {
        ccb::domains::items::bind_item_world( inventory_.weapon, w );
    }
    for( item &worn_it : inventory_.worn.worn_items() ) {
        ccb::domains::items::bind_item_world( worn_it, w );
    }
}

void ccb::domains::character::setID( Character &char_self,  character_id i, bool force )
{
    if( char_self.identity().id.is_valid() && !force ) {
        debugmsg( "tried to set id of an npc/player, but has already a id: %d", char_self.identity().id.get_value() );
    } else if( !i.is_valid() && !force ) {
        debugmsg( "tried to set invalid id of an npc/player: %d", i.get_value() );
    } else {
        char_self.identity().id = i;
    }
}

character_id Character::getID() const
{
    return this->identity().id;
}

void Character::swap_character( Character &other )
{
    std::unique_ptr<ccb::domains::character::PlayerSessionState> self_ps =
        std::move( mind_.player_session );
    std::unique_ptr<ccb::domains::character::PlayerSessionState> other_ps =
        std::move( other.mind_.player_session );
    npc tmp_npc;
    Character &tmp = tmp_npc;
    tmp = std::move( other );
    other = std::move( *this );
    *this = std::move( tmp );
    mind_.player_session = std::move( self_ps );
    other.mind_.player_session = std::move( other_ps );
}



std::list < item > Character::use_amount( const itype_id &it, int quantity,
        const std::function < bool( const item & ) > &filter, bool select_ind )
{
    std::list < item > ret;
    if( select_ind && !it->count_by_charges() ) {
        std::vector < item * > tmp = items_with( [&it, &filter]( const item & itm ) -> bool {
            return filter( itm ) && itm.typeId() == it;
        } );
        while( quantity != static_cast < int >( tmp.size() ) && quantity > 0 && !tmp.empty() ) {
            //~ Select components from inventory to consume. %d = number of components left to consume.
            const std::string title = string_format( _( "Select which component to use (%d left)" ), quantity );
            std::vector<std::string> labels;
            labels.reserve( tmp.size() );
            for( const item *itm : tmp ) {
                labels.push_back( itm->display_name() );
            }
            const int choice = ccb::sim::prompts::choose_gameplay_label(
                                   "character::use_amount", title, labels );
            if( choice < 0 || static_cast < size_t>( choice ) >= tmp.size() ) {
                break;
            }
            if( tmp[choice]->use_amount( it, quantity, ret, filter ) ) {
                remove_item( *tmp[choice] );
            }
            tmp.erase( tmp.begin() + choice );
        }
    }
    if( quantity > 0 && !craft_reservation::contains_reserved( world(), inventory_.weapon ) &&
        inventory_.weapon.use_amount( it, quantity, ret, filter ) ) {
        remove_weapon();
    }
    ret = inventory_.worn.use_amount( it, quantity, ret, filter, *this );

    if( quantity <= 0 ) {
        return ret;
    }
    std::list < item > tmp = inventory_.inv->use_amount( it, quantity, filter );
    ret.splice( ret.end(), tmp );
    return ret;
}

bool ccb::domains::character::use_charges_if_avail( Character &char_self,  const itype_id &it, int quantity )
{
    if( char_self.has_charges( it, quantity ) ) {
        char_self.use_charges( it, quantity );
        return true;
    }
    return false;
}



bool query_crush_frozen_liquid( Character &who, item_location loc )
{
    if( !loc ) {
        return false;
    }
    const auto tool = ccb::domains::character::can_crush_frozen_liquid( who,  loc );
    if( !tool.success() ) {
        std::string need = _( "somethings" );
        if( tool.value() == CRUSH_HAMMER ) {
            need = _( "a hammering tool" );
        } else if( tool.value() == CRUSH_DRILL_OR_HAMMER_AND_SCREW ) {
            need = _( "a drill or both hammering tool and screwdriver" );
        }
        who.add_msg_if_player( string_format(
                                   _( "You need %s to crush up frozen liquids in rigid container!" ), need ) );
        return false;
    }
    if( tool.value() != CRUSH_HAMMER ) {
        return true;
    }
    const std::string msg = string_format(
                                _( "Do you want to crush up %1$s with your %2$s?\n"
                                   "<color_red>Be wary of fragile items nearby!</color>" ),
                                loc->display_name(), ccb::domains::character::best_item_with_quality( who,  qual_HAMMER ).tname() );
    return ccb::sim::prompts::confirm_gameplay_yn(
               "character::crush_frozen_liquid", msg );
}

bool execute_crush_frozen_liquid( Character &who, item_location loc, bool allow_hammer )
{
    if( !loc ) {
        return false;
    }
    const auto tool = ccb::domains::character::can_crush_frozen_liquid( who,  loc );
    if( !tool.success() || ( tool.value() == CRUSH_HAMMER && !allow_hammer ) ) {
        return false;
    }
    const std::string name = loc->display_name();
    if( tool.value() == CRUSH_HAMMER &&
        ccb::sim::random::chance( who.world(),  1 + who.get_dex() / 4 ) ) {
        const item &hammer = ccb::domains::character::best_item_with_quality( who,  qual_HAMMER );
        who.add_msg_if_player( colorize( _( "You swing your %s wildly!" ), c_red ), hammer.tname() );
        const int smashskill = ccb::domains::character::get_arm_str( who ) + ccb::domains::items::damage_melee( hammer,  damage_bash );
        ccb::sim::WorldRuntime *const wr = who.world();
        cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
        map &here = wr->current_map();
        ccb::domains::maps::bash( here, loc.pos_bub( here ), smashskill );
    }
    // Bashing may destroy the source or its container.
    if( !loc ) {
        return false;
    }
    who.add_msg_if_player( _( "You crush up %s." ), name );
    return true;
}

bool ccb::domains::character::crush_frozen_liquid( Character &char_self,  item_location loc )
{
    return query_crush_frozen_liquid( char_self, loc ) &&
           execute_crush_frozen_liquid( char_self, std::move( loc ), true );
}

const kill_statistics &ccb::domains::character::get_kill_statistics( const Character &char_self )
{
    return char_self.identity().kill_statistics_;
}

kill_statistics &ccb::domains::character::get_kill_statistics( Character &char_self )
{
    return char_self.identity().kill_statistics_;
}

uint64_t ccb::domains::character::grab_generation( const Character &char_self )
{
    return char_self.body_state().grab_generation_;
}

const ccb::sim::ModifierStack &ccb::domains::character::get_stat_modifiers( const Character &char_self )
{
    return char_self.body_state().stat_modifiers;
}

int Character::worn_position_to_index( int position )
{
    return -2 - position;
}

bool Character::is_worn( const item &thing ) const
{
    return inventory_.worn.is_worn( thing );
}

bool ccb::domains::character::is_worn_module( const Character &char_self,  const item &thing )
{
    return char_self.inventory_state().worn.is_worn_module( thing );
}

time_point ccb::domains::character::get_time_died( const Character &char_self )
{
    return char_self.identity().time_died;
}

void ccb::domains::character::set_time_died( Character &char_self,  const time_point &time )
{
    if( char_self.identity().time_died != calendar::before_time_starts ) {
        char_self.identity().time_died = time;
    }
}

const std::bitset<NUM_VISION_MODES> &ccb::domains::character::get_vision_modes( const Character &char_self )
{
    return char_self.body_state().vision_mode_cache;
}

int Character::get_focus() const
{
    return std::max( 1, mind_.focus_pool / 1000 );
}

int ccb::domains::character::get_focus_pool( const Character &char_self )
{
    return char_self.mind().focus_pool;
}

void ccb::domains::character::set_focus_pool( Character &char_self,  int amount )
{
    char_self.mind().focus_pool = std::max( 0, amount );
}

void Character::mod_focus( int amount )
{
    mind_.focus_pool += amount * 1000;
    mind_.focus_pool = std::max( mind_.focus_pool, 0 );
}

void ccb::domains::character::set_focus( Character &char_self,  int amount )
{
    char_self.mind().focus_pool = amount * 1000;
}

const std::set<mtype_id> &ccb::domains::character::get_known_monsters( const Character &char_self )
{
    return char_self.progression().known_monsters;
}

bool ccb::domains::character::get_check_encumbrance( const Character &char_self )
{
    return char_self.body_state().check_encumbrance;
}

void ccb::domains::character::set_check_encumbrance( Character &char_self,  bool new_check )
{
    char_self.body_state().check_encumbrance = new_check;
}

std::optional<int> Character::character_stable_id() const
{
    const character_id id = getID();
    return id.is_valid() ? std::optional<int>( id.get_value() ) : std::nullopt;
}

void Character::hurt_all_parts( const int dam, Creature *const source )
{
    hurtall( dam, source );
}

units::volume Character::get_volume() const
{
    return get_total_volume();
}

bool Character::wields_gun_item() const
{
    const item_location weapon = get_wielded_item();
    return weapon && weapon->is_gun();
}

bool Character::is_boarded_in_vehicle() const
{
    return body_state_.in_vehicle;
}

bool Character::is_npc_dead_state() const
{
    return is_dead_state();
}

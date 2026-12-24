#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/movement/grab.h"
#include <item.h>
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "activities/player_activity.h"
#include "domains/combat/ranged.h"
#include "domains/character/sleep.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"

#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/player_session_state.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/character/morale.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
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
    set_gender( true, false );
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

bool Character::get_gender() const
{
    return identity_.male;
}

void Character::set_gender( const bool is_male, const bool notify )
{
    const bool previous_gender = get_gender();
    identity_.male = is_male;
    if( notify ) {
        ccb::domains::character::notify_gender_change( *this,  previous_gender );
    }
}

void ccb::domains::character::notify_gender_change( Character &char_self,
        const bool previous_gender )
{
    const ccb::sim::WorldRuntime *const rt = char_self.world();
    if( previous_gender == char_self.get_gender() || rt == nullptr ) {
        return;
    }
    const bool in_world = ( !char_self.is_npc() && rt->primary_character() == ( &char_self ) ) ||
                          ( rt->creatures() != nullptr && rt->creatures()->shared_from( char_self ) );
    if( !in_world ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( rt ).dispatch_character_gender_changed(
        char_self, previous_gender, char_self.get_gender() );
}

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
    for( bionic &bio : *body_state_.my_bionics ) {
        bio.bind_world( w );
    }
}

void ccb::domains::character::setID( Character &char_self,  character_id i, bool force )
{
    if( char_self.identity().id.is_valid() && !force ) {
        debugmsg( "tried to set id of an npc/player, but has already a id: %d",
                  char_self.identity().id.get_value() );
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

void ccb::domains::character::swap_character( Character &char_self,  Character &other )
{
    std::unique_ptr<ccb::domains::character::PlayerSessionState> self_ps =
        std::move( char_self.mind().player_session );
    std::unique_ptr<ccb::domains::character::PlayerSessionState> other_ps =
        std::move( other.mind().player_session );
    npc tmp_npc;
    Character &tmp = tmp_npc;
    tmp = std::move( other );
    other = std::move( char_self );
    char_self = std::move( tmp );
    char_self.mind().player_session = std::move( self_ps );
    other.mind().player_session = std::move( other_ps );
}



std::list < item > Character::use_amount( const itype_id &it, int quantity,
        const std::function < bool( const item & ) > &filter, bool select_ind )
{
    std::list < item > ret;
    if( select_ind && !it->count_by_charges() ) {
        std::vector<item *> tmp = items_with( [&it, &filter]( const item & itm ) -> bool {
            return filter( itm ) && itm.typeId() == it;
        } );
        std::vector<item *> picked;
        int remaining = quantity;
        size_t step = 0;
        while( remaining != static_cast<int>( tmp.size() ) && remaining > 0 && !tmp.empty() ) {
            //~ Select components from inventory to consume. %d = number of components left to consume.
            const std::string title = string_format( _( "Select which component to use (%d left)" ),
                                      remaining );
            std::vector<ccb::protocol::ChoiceOption> opts;
            opts.reserve( tmp.size() );
            for( size_t i = 0; i < tmp.size(); ++i ) {
                opts.push_back( { std::to_string( i ), tmp[i]->display_name(), true } );
            }
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        world(),
                        ccb::protocol::ChoiceSpec::select_one(
                            "character::use_amount_" + std::to_string( step++ ), title,
                            std::move( opts ), true ) );
            if( ans == nullptr ) {
                if( ccb::sim::active_choice_session( world() ) != nullptr &&
                    ccb::sim::active_choice_session( world() )->has_pending_choice() ) {
                    return ret;
                }
                break;
            }
            if( ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
                static_cast<size_t>( *ans->selected_index ) >= tmp.size() ) {
                break;
            }
            item *const chosen = tmp[*ans->selected_index];
            picked.push_back( chosen );
            item sim_copy = *chosen;
            std::list<item> sim_ret;
            sim_copy.use_amount( it, remaining, sim_ret, filter );
            tmp.erase( tmp.begin() + *ans->selected_index );
        }
        for( item *chosen : picked ) {
            if( chosen->use_amount( it, quantity, ret, filter ) ) {
                remove_item( *chosen );
            }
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

bool ccb::domains::character::use_charges_if_avail( Character &char_self,  const itype_id &it,
        int quantity )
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
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                who.world(),
                ccb::protocol::ChoiceSpec::confirm( "character::crush_frozen_liquid", msg, false ) );
    return ans != nullptr && ans->confirmed;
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
        const int smashskill = ccb::domains::character::get_arm_str( who ) +
                               ccb::domains::items::damage_melee( hammer,  damage_bash );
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

const ccb::sim::ModifierStack &ccb::domains::character::get_stat_modifiers(
    const Character &char_self )
{
    return char_self.body_state().stat_modifiers;
}

int ccb::domains::character::worn_position_to_index( int position )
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

const std::bitset<NUM_VISION_MODES> &ccb::domains::character::get_vision_modes(
    const Character &char_self )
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
    return ccb::domains::character::get_total_volume( *this );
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

bool Character::simulates_stamina_and_cardio() const
{
    return true;
}

bool Character::respects_npc_needs_option() const
{
    return false;
}

bool Character::tracks_activity_output_items() const
{
    return false;
}

bool Character::uses_zone_npc_rules() const
{
    return false;
}

bool Character::rejects_marloss_food() const
{
    return false;
}

bool Character::allows_ai_molotov_fire_source() const
{
    return false;
}

bool Character::uses_npc_chargen_tables() const
{
    return false;
}

bool Character::counts_as_npc_for_missions() const
{
    return false;
}

bool Character::uses_npc_activity_catchup() const
{
    return false;
}

bool Character::allows_unwitnessed_vehicle_theft() const
{
    return false;
}

bool Character::is_player_ally_character() const
{
    return true;
}

const faction_price_rule *Character::find_trade_price_rules(
    const item &, const Character * ) const
{
    return nullptr;
}

std::string Character::get_zeus_faction_id() const
{
    return std::string();
}

bool Character::has_npc_class_title() const
{
    return false;
}

bool Character::can_provide_npc_trade_services() const
{
    return false;
}

std::string_view Character::trade_party_kind() const
{
    return "character";
}

uint64_t Character::platform_identity_gen() const
{
    return 0;
}

bool Character::is_in_safe_space() const
{
    return true;
}

bool Character::is_mp_player_proxy() const
{
    return false;
}

bool Character::is_harvest_self_care_goal() const
{
    return false;
}

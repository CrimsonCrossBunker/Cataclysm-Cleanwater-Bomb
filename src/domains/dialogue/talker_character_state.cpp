#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/systems/enums.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>

#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/game/world_ops.h"

#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "core/map_fwd.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/dialogue/talker_character.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle.h"

struct bionic;

#include "domains/dialogue/talker_character_internal.h"
#include "domains/character/char_bionics_ops.h"

static const flag_id json_flag_FIT( "FIT" );
static const json_character_flag json_flag_SEESLEEP( "SEESLEEP" );

bool talker_character_const::knows_proficiency( const proficiency_id &proficiency ) const
{
    return me_chr_const->has_proficiency( proficiency );
}

time_duration talker_character_const::proficiency_practiced_time( const proficiency_id &prof ) const
{
    return ccb::domains::character::get_proficiency_practiced_time( *me_chr_const,  prof );
}

void talker_character::set_proficiency_practiced_time( const proficiency_id &prof, int turns )
{
    ccb::domains::character::set_proficiency_practiced_time( *me_chr,  prof, turns );
}

void talker_character::train_proficiency_for( const proficiency_id &prof, int turns )
{
    me_chr->practice_proficiency( prof, time_duration::from_seconds<int>( turns ) );
}

bool talker_character_const::has_effect( const efftype_id &effect_id, const bodypart_id &bp ) const
{
    return me_chr_const->has_effect( effect_id, bp );
}

effect talker_character_const::get_effect( const efftype_id &effect_id,
        const bodypart_id &bp ) const
{
    return me_chr_const->get_effect( effect_id, bp );
}

float talker_character_const::get_limb_score( const limb_score_id &score, const bp_type &bp ) const
{
    return me_chr_const->get_limb_score( score, bp );
}

void talker_character::add_effect( const efftype_id &new_effect, const time_duration &dur,
                                   const std::string &bp, bool permanent, bool force,
                                   int intensity )
{
    bodypart_id target_part = bodypart_str_id::NULL_ID();
    if( "RANDOM" == bp ) {
        target_part = me_chr->random_body_part( true );
    } else if( !bp.empty() ) {
        target_part = bodypart_str_id( bp );
    }

    me_chr->add_effect( new_effect, dur, target_part, permanent, intensity, force );
}

void talker_character::remove_effect( const efftype_id &old_effect, const std::string &bp )
{
    bodypart_id target_part = bodypart_str_id::NULL_ID();
    if( "RANDOM" == bp ) {
        target_part = me_chr->random_body_part( true );
    } else if( !bp.empty() ) {
        target_part = bodypart_str_id( bp );
    }
    me_chr->remove_effect( old_effect, target_part );
}

diag_value const *talker_character_const::maybe_get_value( const std::string &var_name ) const
{
    return me_chr_const->maybe_get_value( var_name );
}

void talker_character::set_value( const std::string &var_name, diag_value const &value )
{
    me_chr->set_value( var_name, value );
}

void talker_character::remove_value( const std::string &var_name )
{
    me_chr->remove_value( var_name );
}

bool talker_character_const::is_wearing( const itype_id &item_id ) const
{
    return me_chr_const->is_wearing( item_id );
}

int talker_character_const::charges_of( const itype_id &item_id ) const
{
    return me_chr_const->charges_of( item_id );
}

bool talker_character_const::has_charges( const itype_id &item_id, int count ) const
{
    return me_chr_const->has_charges( item_id, count );
}

bool talker_character_const::has_charges( const itype_id &item_id, int count, bool in_tools ) const
{
    if( !in_tools ) {
        return me_chr_const->has_charges( item_id, count );
    } else {
        return me_chr_const->charges_of( item_id, count, return_true<item>, nullptr, in_tools ) >= count;
    }
}

std::list<item> talker_character::use_charges( const itype_id &item_name, const int count )
{
    return me_chr->use_charges( item_name, count );
}

std::list<item> talker_character::use_charges( const itype_id &item_name, const int count,
        bool in_tools )
{
    if( !in_tools ) {
        return me_chr->use_charges( item_name, count );
    } else {
        return me_chr->use_charges( item_name, count, -1, return_true<item>, in_tools );
    }
}

std::list<item> talker_character::use_amount( const itype_id &item_name, const int count )
{
    return me_chr->use_amount( item_name, count );
}

bool talker_character_const::has_amount( const itype_id &item_id, int count ) const
{
    return me_chr_const->has_amount( item_id, count );
}

int talker_character_const::get_amount( const itype_id &item_id ) const
{
    return me_chr_const->amount_of( item_id );
}

int talker_character_const::cash() const
{
    return me_chr_const->identity().cash;
}

std::vector<const item *> talker_character_const::const_items_with( const
        std::function<bool( const item & )>
        &filter ) const
{
    return me_chr_const->items_with( filter );
}

std::vector<item *> talker_character::items_with( const std::function<bool( const item & )>
        &filter )
{
    return me_chr->items_with( filter );
}

void talker_character::i_add( const item &new_item )
{
    me_chr->i_add( new_item );
}

void talker_character::i_add_or_drop( item &new_item, bool force_equip )
{
    if( force_equip ) {
        if( me_chr->can_wear( new_item ).success() ) {
            new_item.set_flag( json_flag_FIT );
            me_chr->wear_item( new_item, false );
            return;
        } else if( !me_chr->has_wield_conflicts( new_item ) &&
                   !me_chr->progression().martial_arts_data->keep_hands_free && //No wield if hands free
                   me_chr->wield( new_item ) ) {
            return;
        }
    }
    me_chr->i_add_or_drop( new_item );
}

void talker_character::remove_items_with( const std::function<bool( const item & )> &filter )
{
    me_chr->remove_items_with( filter );
}

bool talker_character_const::unarmed_attack() const
{
    return me_chr_const->unarmed_attack();
}

bool talker_character_const::can_stash_weapon() const
{
    std::optional<bionic *> bionic_weapon = me_chr_const->find_bionic_by_uid(
            ccb::domains::character::get_weapon_bionic_uid( *me_chr_const ) );
    if( bionic_weapon &&
        ccb::domains::character::can_deactivate_bionic( *me_chr_const,  **bionic_weapon ).success() ) {
        return true;
    }

    return me_chr_const->can_pickVolume( *me_chr_const->get_wielded_item() );
}

bool talker_character_const::has_stolen_item( const_talker const &guy ) const
{
    const Character *owner = guy.get_const_character();
    if( owner ) {
        for( const item *&elem : me_chr_const->inv_dump() ) {
            if( ccb::domains::items::is_old_owner( *( elem ),  *owner, true ) ) {
                return true;
            }
        }
    }
    return false;
}

bool talker_character_const::has_software( const itype_id &software_id, int min_charges,
        const itype_id &device_id ) const
{
    return ccb::domains::character::has_software( *me_chr_const,  software_id, min_charges, device_id );
}

faction *talker_character_const::get_faction() const
{
    return me_chr_const->get_faction();
}

std::string talker_character_const::short_description() const
{
    return ccb::domains::character::short_description( *( me_chr_const ) );
}

bool talker_character_const::has_activity() const
{
    return !me_chr_const->mind().activity.is_null();
}

bool talker_character_const::is_mounted() const
{
    return me_chr_const->is_mounted();
}

int talker_character_const::get_activity_level() const
{
    return ccb::domains::character::activity_level_index( *me_chr_const );
}

int talker_character_const::get_sleepiness() const
{
    return me_chr_const->get_sleepiness();
}

int talker_character_const::get_hunger() const
{
    return me_chr_const->get_hunger();
}

int talker_character_const::get_thirst() const
{
    return me_chr_const->get_thirst();
}

int talker_character_const::get_instant_thirst() const
{
    return me_chr_const->get_instant_thirst();
}

int talker_character_const::get_oxygen() const
{
    return me_chr_const->metabolism().oxygen;
}

int talker_character_const::get_oxygen_max() const
{
    return ccb::domains::character::get_oxygen_max( *me_chr_const );
}

int talker_character_const::get_stored_kcal() const
{
    return me_chr_const->get_stored_kcal();
}

int talker_character_const::get_healthy_kcal() const
{
    return me_chr_const->get_healthy_kcal();
}

int talker_character_const::get_size() const
{
    add_msg_debug( debugmode::DF_TALKER, "Size category of character %s = %d",
                   me_chr_const->identity().name,
                   me_chr_const->get_size() - 0 );
    return me_chr_const->get_size() - 0;
}

void talker_character::set_stored_kcal( int value )
{
    me_chr->set_stored_kcal( value );
}
void talker_character::mod_stored_kcal( int value, bool ignore_weariness )
{
    me_chr->mod_stored_kcal( value, ignore_weariness );
}
void talker_character::set_thirst( int value )
{
    me_chr->set_thirst( value );
}

bool talker_character_const::is_in_control_of( const vehicle &veh ) const
{
    map &here = talker_character_target_map( *me_chr_const );

    return veh.player_in_control( here, *me_chr_const );
}

void talker_character::shout( const std::string &speech, bool order )
{
    ccb::domains::character::shout( *( me_chr ),  speech, order );
}

int talker_character_const::pain_cur() const
{
    return me_chr_const->get_pain();
}

int talker_character_const::perceived_pain_cur() const
{
    return me_chr_const->get_perceived_pain();
}

double talker_character_const::armor_at( damage_type_id &dt, bodypart_id &bp ) const
{
    return me_chr_const->inventory_state().worn.damage_resist( dt, bp );
}

int talker_character_const::coverage_at( bodypart_id &id ) const
{
    return me_chr_const->inventory_state().worn.get_coverage( id );
}

int talker_character_const::encumbrance_at( bodypart_id &id ) const
{
    return ccb::domains::character::encumb( *( me_chr_const ),  id );
}

void talker_character::mod_pain( int amount )
{
    me_chr->mod_pain( amount );
}

void talker_character::set_pain( int amount )
{
    me_chr->set_pain( amount );
}

bool talker_character_const::worn_with_flag( const flag_id &flag, const bodypart_id &bp ) const
{
    return me_chr_const->worn_with_flag( flag, bp );
}

bool talker_character_const::wielded_with_flag( const flag_id &flag ) const
{
    return me_chr_const->get_wielded_item() && me_chr_const->get_wielded_item()->has_flag( flag );
}

bool talker_character_const::wielded_with_weapon_category( const weapon_category_id &w_cat ) const
{
    return me_chr_const->get_wielded_item() &&
           me_chr_const->get_wielded_item()->typeId()->weapon_category.count( w_cat ) > 0;
}

bool talker_character_const::wielded_with_weapon_skill( const skill_id &w_skill ) const
{
    if( me_chr_const->get_wielded_item() ) {
        item *it = me_chr_const->get_wielded_item().get_item();
        skill_id it_skill = it->is_gun() ? ccb::domains::items::gun_skill( *( it ) ) :
                            ccb::domains::items::melee_skill( *( it ) );
        return it_skill == w_skill;
    } else {
        return false;
    }
}

bool talker_character_const::wielded_with_item_ammotype( const ammotype &w_ammotype ) const
{
    if( !me_chr_const->get_wielded_item() ) {
        return false;
    }
    item *it = me_chr_const->get_wielded_item().get_item();
    if( it->ammo_types().empty() ) {
        return false;
    }
    std::set<ammotype> it_ammotype = it->ammo_types();
    bool match = false;

    for( ammotype ammo : it_ammotype ) {
        if( ammo == w_ammotype ) {
            match = true;
        }
    }
    return match;
}

bool talker_character_const::has_item_with_flag( const flag_id &flag ) const
{
    return me_chr_const->cache_has_item_with( flag );
}

int talker_character_const::item_rads( const flag_id &flag, aggregate_type agg_func ) const
{
    std::vector<int> rad_vals;
    ccb::domains::character::cache_visit_items_with( *( me_chr_const ),
    flag, [&]( const item_location & it ) {
        if( me_chr_const->is_worn( *it ) || me_chr_const->is_wielding( *it ) ) {
            rad_vals.emplace_back( it->irradiation );
        }
    } );
    return aggregate( rad_vals, agg_func );
}

units::energy talker_character_const::power_cur() const
{
    return me_chr_const->get_power_level();
}

units::energy talker_character_const::power_max() const
{
    return me_chr_const->get_max_power_level();
}

int talker_character_const::mana_cur() const
{
    return me_chr_const->progression().magic->available_mana();
}

int talker_character_const::mana_max() const
{
    return me_chr_const->progression().magic->max_mana( *me_chr_const );
}

void talker_character::set_mana_cur( int value )
{
    me_chr->progression().magic->set_mana( value );
}

bool talker_character_const::can_see() const
{
    return !me_chr_const->is_blind() && ( !me_chr_const->in_sleep_state() ||
                                          me_chr_const->has_flag( json_flag_SEESLEEP ) );
}

bool talker_character_const::can_see_location( const tripoint_bub_ms &pos ) const
{
    const map &here = talker_character_target_map( *me_chr_const );

    return me_chr_const->sees( here, pos );
}

void talker_character::set_sleepiness( int amount )
{
    me_chr->set_sleepiness( amount );
}

void talker_character::mod_daily_health( int amount, int cap )
{
    me_chr->mod_daily_health( amount, cap );
}

void talker_character::set_hunger( int amount )
{
    me_chr->set_hunger( amount );
}

void talker_character::mod_livestyle( int amount )
{
    ccb::domains::character::mod_livestyle( *me_chr,  amount );
}

int talker_character_const::morale_cur() const
{
    return me_chr_const->get_morale_level();
}

void talker_character::set_oxygen( int value )
{
    me_chr->metabolism().oxygen = std::clamp( value, 0, get_oxygen_max() );
}

void talker_character::set_fac_relation( const Character *guy, npc_factions::relationship rule,
        bool should_set_value )
{
    if( !guy || !me_chr ) {
        debugmsg( "Missing character to set new faction relationship" );
        return;
    }

    faction *u_fac = me_chr->get_faction();
    faction *npc_fac = guy->get_faction();

    npc_fac->relations[u_fac->id.c_str()].set( static_cast<size_t>( rule ), should_set_value );

}

void talker_character::add_morale( const morale_type &new_morale, int bonus, int max_bonus,
                                   time_duration duration, time_duration decay_start, bool capped )
{
    me_chr->add_morale( new_morale, bonus, max_bonus, duration, decay_start, capped );
}

void talker_character::remove_morale( const morale_type &old_morale )
{
    ccb::domains::character::rem_morale( *me_chr,  old_morale );
}

int talker_character_const::focus_cur() const
{
    return me_chr_const->get_focus();
}

int talker_character_const::focus_effective_cur() const
{
    return me_chr_const->get_effective_focus();
}

void talker_character::mod_focus( int amount )
{
    me_chr->mod_focus( amount );
}

void talker_character::set_rad( int amount )
{
    me_chr->set_rad( amount );
}

int talker_character_const::get_rad() const
{
    return me_chr_const->get_rad();
}

int talker_character_const::get_stim() const
{
    return me_chr_const->get_stim();
}

int talker_character_const::get_addiction_intensity( const addiction_id &add_id ) const
{
    return ccb::domains::character::addiction_level( *( me_chr_const ),  add_id );
}

int talker_character_const::get_addiction_turns( const addiction_id &add_id ) const
{
    for( const addiction &add : me_chr_const->metabolism().addictions ) {
        if( add.type == add_id ) {
            return to_turns<int>( add.sated );
        }
    }
    return 0;
}

void talker_character::set_addiction_turns( const addiction_id &add_id, int amount )
{
    for( addiction &add : me_chr->metabolism().addictions ) {
        if( add.type == add_id ) {
            add.sated += time_duration::from_turns( amount );
        }
    }
}

void talker_character::set_stim( int amount )
{
    me_chr->set_stim( amount );
}

int talker_character_const::get_sensitive() const
{
    return ccb::domains::character::get_sensitive( *( me_chr_const ) );
}

int talker_character_const::get_sensitive_mod() const
{
    return ccb::domains::character::get_sensitive_mod( *( me_chr_const ) );
}

void talker_character::set_sensitive( int amount )
{
    ccb::domains::character::set_sensitive( *( me_chr ),  amount );
}

void talker_character::set_sensitive_mod( int amount )
{
    ccb::domains::character::set_sensitive_mod( *( me_chr ),  amount );
}


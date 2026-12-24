#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/systems/enums.h"
#include "item.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <memory>
#include <unordered_set>

#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"

#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "core/map_fwd.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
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

struct bionic;

talker_character_const::talker_character_const( const Character *new_me ) : me_chr_const( new_me )
{
    if( new_me ) {
        lifetime.emplace( *const_cast<Character *>( new_me ), true );
    }
}

#include "domains/dialogue/talker_character_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_mutations_ops.h"

map &talker_character_target_map( const Character &who )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}

std::string talker_character_const::disp_name() const
{
    return me_chr_const->disp_name();
}

std::string talker_character_const::get_name() const
{
    return me_chr_const->get_name();
}

character_id talker_character_const::getID() const
{
    return me_chr_const->getID();
}

bool talker_character_const::is_male() const
{
    return me_chr_const->get_gender();
}

std::vector<std::string> talker_character_const::get_grammatical_genders() const
{
    return me_chr_const->get_grammatical_genders();
}

int talker_character_const::posx( const map &here ) const
{
    return me_chr_const->posx( here );
}

int talker_character_const::posy( const map &here ) const
{
    return me_chr_const->posy( here );
}

int talker_character_const::posz() const
{
    return me_chr_const->posz();
}

tripoint_bub_ms talker_character_const::pos_bub( const map &here ) const
{
    return me_chr_const->pos_bub( here );
}

tripoint_abs_ms talker_character_const::pos_abs() const
{
    return me_chr_const->pos_abs();
}

tripoint_abs_omt talker_character_const::pos_abs_omt() const
{
    return me_chr_const->pos_abs_omt();
}

int talker_character_const::get_cur_hp( const bodypart_id &bp ) const
{
    return me_chr_const->get_hp( bp );
}

int talker_character_const::get_hp_max( const bodypart_id &bp ) const
{
    return me_chr_const->get_hp_max( bp );
}

units::temperature talker_character_const::get_cur_part_temp( const bodypart_id &bp ) const
{
    return me_chr_const->get_part_temp_conv( bp );
}

int talker_character_const::get_artifact_resonance() const
{
    return me_chr_const->enchantment_cache->get_value_add( enchant_vals::mod::ARTIFACT_RESONANCE );
}

double talker_character_const::get_enchant_custom_value( const std::string &value,
        double base ) const
{
    return me_chr_const->enchantment_cache->modify_value( value, base );
}

int talker_character_const::str_cur() const
{
    return me_chr_const->get_str();
}

int talker_character_const::dex_cur() const
{
    return me_chr_const->get_dex();
}

int talker_character_const::int_cur() const
{
    return me_chr_const->get_int();
}

int talker_character_const::per_cur() const
{
    return me_chr_const->get_per();
}

int talker_character_const::attack_speed() const
{
    item_location cur_weapon = me_chr_const->used_weapon();
    item cur_weap = cur_weapon ? *cur_weapon : null_item_reference();
    return me_chr_const->attack_speed( cur_weap );
}

int talker_character_const::get_speed() const
{
    return me_chr_const->get_speed();
}

dealt_damage_instance talker_character_const::deal_damage( Creature *source, bodypart_id bp,
        const damage_instance &dam ) const
{
    return source->deal_damage( source, bp, dam );
}

void talker_character::set_pos( tripoint_bub_ms new_pos )
{
    map &here = talker_character_target_map( *me_chr );

    me_chr->setpos( here, new_pos );
}

void talker_character::set_pos( tripoint_abs_ms new_pos )
{
    me_chr->setpos( new_pos );
}

void talker_character::set_str_max( int value )
{
    me_chr->set_str_base( value );
}

void talker_character::set_dex_max( int value )
{
    me_chr->set_dex_base( value );
}

void talker_character::set_int_max( int value )
{
    me_chr->set_int_base( value );
}

void talker_character::set_per_max( int value )
{
    me_chr->set_per_base( value );
}

void talker_character::set_str_bonus( int value )
{
    ccb::domains::character::mod_str_bonus( *( me_chr ),  value );
}

void talker_character::set_dex_bonus( int value )
{
    ccb::domains::character::mod_dex_bonus( *( me_chr ),  value );
}

void talker_character::set_int_bonus( int value )
{
    ccb::domains::character::mod_int_bonus( *( me_chr ),  value );
}

void talker_character::set_per_bonus( int value )
{
    ccb::domains::character::mod_per_bonus( *( me_chr ),  value );
}

void talker_character::set_cash( int value )
{
    me_chr->identity().cash = value;
}

int talker_character_const::get_str_max() const
{
    return me_chr_const->get_str_base();
}

int talker_character_const::get_dex_max() const
{
    return me_chr_const->get_dex_base();
}

int talker_character_const::get_int_max() const
{
    return me_chr_const->get_int_base();
}

int talker_character_const::get_per_max() const
{
    return me_chr_const->get_per_base();
}

int talker_character_const::get_str_bonus() const
{
    return me_chr_const->get_str_bonus();
}

int talker_character_const::get_dex_bonus() const
{
    return me_chr_const->get_dex_bonus();
}

int talker_character_const::get_int_bonus() const
{
    return me_chr_const->get_int_bonus();
}

int talker_character_const::get_per_bonus() const
{
    return me_chr_const->get_per_bonus();
}

bool talker_character_const::has_trait( const trait_id &trait_to_check ) const
{
    return me_chr_const->has_trait( trait_to_check );
}

int talker_character_const::get_total_in_category( const mutation_category_id &categ,
        mut_count_type count_type ) const
{
    return ccb::domains::character::get_total_in_category( *me_chr_const,  categ, count_type );
}

int talker_character_const::get_total_in_category_char_has( const mutation_category_id &categ,
        mut_count_type count_type ) const
{
    return ccb::domains::character::get_total_in_category_char_has( *me_chr_const,  categ, count_type );
}

bool talker_character_const::is_trait_purifiable( const trait_id &trait_to_check ) const
{
    return me_chr_const->purifiable( trait_to_check );
}

bool talker_character_const::has_recipe( const recipe_id &recipe_to_check ) const
{
    return me_chr_const->knows_recipe( &*recipe_to_check );
}

void talker_character::learn_recipe( const recipe_id &recipe_to_learn )
{
    me_chr->learn_recipe( &*recipe_to_learn );
}

void talker_character::forget_recipe( const recipe_id &recipe_to_forget )
{
    ccb::domains::character::forget_recipe( *me_chr,  &*recipe_to_forget );
}

bool talker_character_const::is_deaf() const
{
    return me_chr_const->is_deaf();
}

bool talker_character_const::is_mute() const
{
    return ccb::domains::character::is_mute( *( me_chr_const ) );
}

void talker_character::mutate( const int &highest_cat_chance, const bool &use_vitamins )
{
    me_chr->mutate( highest_cat_chance, use_vitamins );
}

void talker_character::mutate_category( const mutation_category_id &mut_cat,
                                        const bool &use_vitamins, const bool &true_random )
{
    ccb::domains::character::mutate_category( *me_chr,  mut_cat, use_vitamins, true_random );
}

void talker_character::mutate_towards( const trait_id &trait, const mutation_category_id &mut_cat,
                                       const bool &use_vitamins )
{
    me_chr->mutate_towards( trait, mut_cat, nullptr, use_vitamins );
}

void talker_character::set_trait_purifiability( const trait_id &trait, const bool &purifiable )
{
    // If we want to set it non-purifiable and we didn't already do that and we really do have the trait
    if( me_chr->has_trait( trait ) ) {
        if( !purifiable && !me_chr->body_state().my_intrinsic_mutations.count( trait ) ) {
            me_chr->body_state().my_intrinsic_mutations.insert( trait );
            add_msg_debug( debugmode::DF_MUTATION, "Setting trait %s unpurifiable", trait.c_str() );
        };
        // If we want to set it purifiable
        if( purifiable && me_chr->body_state().my_intrinsic_mutations.count( trait ) ) {
            me_chr->body_state().my_intrinsic_mutations.erase( trait );
            add_msg_debug( debugmode::DF_MUTATION, "Setting trait %s purifiable", trait.c_str() );
        }
    }
}

void talker_character::set_mutation( const trait_id &new_trait, const mutation_variant *variant )
{
    me_chr->set_mutation( new_trait, variant );
}

void talker_character::unset_mutation( const trait_id &old_trait )
{
    me_chr->unset_mutation( old_trait );
}

void talker_character::activate_mutation( const trait_id &trait )
{
    me_chr->activate_mutation( trait );
}

void talker_character::deactivate_mutation( const trait_id &trait )
{
    me_chr->deactivate_mutation( trait );
}

bool talker_character_const::has_flag( const json_character_flag &trait_flag_to_check ) const
{
    return me_chr_const->has_flag( trait_flag_to_check );
}

bool talker_character_const::has_species( const species_id &species ) const
{
    add_msg_debug( debugmode::DF_TALKER, "Character %s checked for species %s",
                   me_chr_const->identity().name,
                   species.c_str() );
    return me_chr_const->in_species( species );
}

bool talker_character_const::bodytype( const bodytype_id &bt ) const
{
    add_msg_debug( debugmode::DF_TALKER, "Character %s checked for bodytype %s",
                   me_chr_const->identity().name,
                   bt );
    // All characters are human-bodytyped for now
    // TODO: Change that for very limby characters
    return bt == "human";
}

bool talker_character_const::crossed_threshold() const
{
    return me_chr_const->crossed_threshold();
}

int talker_character_const::num_bionics() const
{
    return me_chr_const->num_bionics();
}

bool talker_character_const::has_max_power() const
{
    return ccb::domains::character::has_max_power( *me_chr_const );
}

void talker_character::set_power_cur( units::energy value )
{
    me_chr->set_power_level( value );
}

bool talker_character_const::has_bionic( const bionic_id &bionics_id ) const
{
    return me_chr_const->has_bionic( bionics_id );
}

bool talker_character_const::knows_spell( const spell_id &sp ) const
{
    return me_chr_const->progression().magic->knows_spell( sp );
}

int talker_character_const::get_skill_level( const skill_id &skill ) const
{
    return me_chr_const->get_skill_level( skill );
}

void talker_character::set_skill_level( const skill_id &skill, int value )
{
    me_chr->set_skill_level( skill, value );
}

int talker_character_const::get_skill_exp( const skill_id &skill, bool raw ) const
{
    return me_chr_const->get_skill_level_object( skill ).exercise( raw );
}

void talker_character::set_skill_exp( const skill_id &skill, int value, bool raw )
{
    me_chr->get_skill_level_object( skill ).set_exercise( value, raw );
}

int talker_character_const::get_spell_level( const trait_id &spell_school ) const
{
    int spell_level = -1;
    const ccb::sim::WorldRuntime *const world = me_chr_const->world();
    for( const spell &sp : ccb::domains::character::spells_known_of_class( *( me_chr_const ),
            spell_school ) ) {
        spell_level = std::max( sp.get_effective_level( world ), spell_level );
    }
    return spell_level;
}

int talker_character_const::get_spell_level( const spell_id &spell_name ) const
{
    if( !me_chr_const->progression().magic->knows_spell( spell_name ) ) {
        return -1;
    }
    return me_chr_const->progression().magic->get_spell( spell_name ).get_effective_level(
               me_chr_const->world() );
}

int talker_character_const::get_highest_spell_level() const
{
    int spell_level = -1;
    const ccb::sim::WorldRuntime *const world = me_chr_const->world();
    for( const spell *sp : me_chr_const->progression().magic->get_spells() ) {
        spell_level = std::max( sp->get_effective_level( world ), spell_level );
    }
    return spell_level;
}

int talker_character_const::get_spell_exp( const spell_id &spell_name ) const
{
    if( !me_chr_const->progression().magic->knows_spell( spell_name ) ) {
        return -1;
    }
    return me_chr_const->progression().magic->get_spell( spell_name ).xp();
}

int talker_character_const::get_spell_difficulty( const spell_id &spell_name,
        bool ignore_modifiers = false ) const
{
    if( ignore_modifiers || !me_chr_const->progression().magic->knows_spell( spell_name ) ) {
        return spell_name->get_difficulty( *me_chr_const );
    }
    return me_chr_const->progression().magic->get_spell( spell_name ).get_difficulty( *me_chr_const );
}

int talker_character_const::get_spell_count( const trait_id &school ) const
{
    int count = 0;
    for( const spell *sp : me_chr_const->progression().magic->get_spells() ) {
        if( school.is_null() || sp->spell_class() == school ) {
            count++;
        }
    }
    return count;
}

int talker_character_const::get_spell_sum( const trait_id &school, int min_level ) const
{
    int count = 0;
    const ccb::sim::WorldRuntime *const world = me_chr_const->world();

    for( const spell *sp : me_chr_const->progression().magic->get_spells() ) {
        if( school.is_null() || ( sp->spell_class() == school &&
                                  sp->get_effective_level( world ) >= min_level ) ) {
            count = count + sp->get_effective_level( world );
        }
    }
    return count;
}

void talker_character::set_spell_level( const spell_id &sp, int new_level )
{
    me_chr->progression().magic->set_spell_level( sp, new_level, me_chr );
}

std::list<item> talker::use_charges( const itype_id &, int )
{
    return {};
}

std::list<item> talker::use_charges( const itype_id &, int, bool )
{
    return {};
}

std::list<item> talker::use_amount( const itype_id &, int )
{
    return {};
}

void talker_character::set_spell_exp( const spell_id &sp, int new_level )
{
    me_chr->progression().magic->set_spell_exp( sp, new_level, me_chr );
}

Creature const *talker_character_const::get_const_creature() const
{
    return is_valid() ? me_chr_const : nullptr;
}

Creature *talker_character::get_creature()
{
    return is_valid() ? me_chr : nullptr;
}


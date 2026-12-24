#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/systems/enums.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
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
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/npc/npctrade.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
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
#include "domains/map/map.h"
#include "domains/npc/npc.h"

struct bionic;

#include "domains/dialogue/talker_character_internal.h"

static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );

int talker_character_const::get_pkill() const
{
    return me_chr_const->get_painkiller();
}

void talker_character::set_pkill( int amount )
{
    me_chr->set_painkiller( amount );
}

int talker_character_const::get_stamina() const
{
    return me_chr_const->get_stamina();
}

int talker_character_const::get_stamina_max() const
{
    return me_chr_const->get_stamina_max();
}

void talker_character::set_stamina( int amount )
{
    me_chr->set_stamina( amount );
}

int talker_character_const::get_sleep_deprivation() const
{
    return me_chr_const->get_sleep_deprivation();
}

void talker_character::set_sleep_deprivation( int amount )
{
    me_chr->set_sleep_deprivation( amount );
}

void talker_character::set_kill_xp( int amount )
{
    me_chr->identity().kill_xp = amount;
}

int talker_character_const::get_kill_xp() const
{
    return me_chr_const->identity().kill_xp;
}

void talker_character::set_age( int amount )
{
    int years_since_cataclysm = to_turns<int>( calendar::now( me_chr->world() ) -
                                calendar::turn_zero ) /
                                to_turns<int>( calendar::year_length( me_chr->world() ) );
    ccb::domains::character::set_base_age( *( me_chr ),  amount + years_since_cataclysm );
}

int talker_character_const::get_age() const
{
    return me_chr_const->age();
}

int talker_character_const::get_ugliness() const
{
    return me_chr_const->ugliness();
}

int talker_character_const::get_bmi_permil() const
{
    return std::round( me_chr_const->get_bmi_fat() * 1000.0f );
}

int talker_character_const::get_weight() const
{
    return units::to_milligram( me_chr_const->get_weight() );
}

int talker_character_const::get_volume() const
{
    return units::to_milliliter( ccb::domains::character::get_total_volume( *me_chr_const ) );
}

void talker_character::set_height( int amount )
{
    ccb::domains::character::set_base_height( *me_chr,  amount );
}

int talker_character_const::get_height() const
{
    return me_chr_const->height();
}

const move_mode_id &talker_character_const::get_move_mode() const
{
    return me_chr_const->body_state().move_mode;
}

int talker_character_const::get_fine_detail_vision_mod() const
{
    return std::ceil( me_chr_const->fine_detail_vision_mod() );
}

int talker_character_const::get_health() const
{
    return me_chr_const->get_lifestyle();
}

int talker_character_const::get_daily_health() const
{
    return ccb::domains::character::get_daily_health( *me_chr_const );
}

static std::pair<bodypart_id, bodypart_id> temp_delta( const Character *u )
{
    bodypart_id current_bp_extreme = u->get_all_body_parts().front();
    bodypart_id conv_bp_extreme = current_bp_extreme;
    for( const bodypart_id &bp : u->get_all_body_parts() ) {
        if( units::abs( u->get_part_temp_cur( bp ) - BODYTEMP_NORM ) >
            units::abs( u->get_part_temp_cur( current_bp_extreme ) - BODYTEMP_NORM ) ) {
            current_bp_extreme = bp;
        }
        if( units::abs( u->get_part_temp_conv( bp ) - BODYTEMP_NORM ) >
            units::abs( u->get_part_temp_conv( conv_bp_extreme ) - BODYTEMP_NORM ) ) {
            conv_bp_extreme = bp;
        }
    }
    return std::make_pair( current_bp_extreme, conv_bp_extreme );
}

units::temperature talker_character_const::get_body_temp() const
{
    return me_chr_const->get_part_temp_cur( temp_delta( me_chr_const ).first );
}

units::temperature_delta talker_character_const::get_body_temp_delta() const
{
    return me_chr_const->get_part_temp_conv( temp_delta( me_chr_const ).second ) -
           me_chr_const->get_part_temp_cur( temp_delta( me_chr_const ).first );
}

bool talker_character_const::knows_martial_art( const matype_id &id ) const
{
    return me_chr_const->progression().martial_arts_data->has_martialart( id );
}

bool talker_character_const::using_martial_art( const matype_id &id ) const
{
    return me_chr_const->progression().martial_arts_data->selected_style() == id;
}

void talker_character::add_bionic( const bionic_id &new_bionic )
{
    me_chr->add_bionic( new_bionic );
}

void talker_character::remove_bionic( const bionic_id &old_bionic )
{
    if( std::optional<bionic *> bio = me_chr->find_bionic_by_type( old_bionic ) ) {
        me_chr->remove_bionic( **bio );
    }
}

std::vector<skill_id> talker_character_const::skills_teacheable() const
{
    return ccb::domains::character::skills_offered_to( *me_chr_const,  nullptr );
}

std::vector<proficiency_id> talker_character_const::proficiencies_teacheable() const
{
    return ccb::domains::character::proficiencies_offered_to( *me_chr_const,  nullptr );
}

std::vector<matype_id> talker_character_const::styles_teacheable() const
{
    return ccb::domains::character::styles_offered_to( *me_chr_const,  nullptr );
}

std::vector<spell_id> talker_character_const::spells_teacheable() const
{
    return ccb::domains::character::spells_offered_to( *me_chr_const,  nullptr );
}

std::vector<skill_id> talker_character_const::skills_offered_to( const_talker const &student ) const
{
    if( student.get_const_character() ) {
        return ccb::domains::character::skills_offered_to( *me_chr_const,  student.get_const_character() );
    } else {
        return {};
    }
}

std::string talker_character_const::skill_training_text( const_talker const &student,
        const skill_id &skill ) const
{
    Character const *pupil = student.get_const_character();
    if( !pupil ) {
        return "";
    }
    const int cost = calc_skill_training_cost_char( *me_chr_const, *pupil, skill );
    SkillLevel skill_level_obj = pupil->get_skill_level_object( skill );
    SkillLevel teacher_skill_level = me_chr_const->get_skill_level_object( skill );
    const int cur_level = skill_level_obj.knowledgeLevel();
    const int cur_level_exercise = skill_level_obj.knowledgeExperience();
    // knowledge_train will adjust level xp based on the difference between your understanding and the NPC's.
    skill_level_obj.knowledge_train( 10000, teacher_skill_level.knowledgeLevel() );
    const int next_level = skill_level_obj.knowledgeLevel();
    const int next_level_exercise = skill_level_obj.knowledgeExperience();

    //~Skill name: current level (experience) -> next level (experience) (cost in dollars)
    return string_format( cost > 0 ?  _( "%s: %d (%d%%) -> %d (%d%%) (cost $%d)" ) :
                          _( "%s: %d (%d%%) -> %d (%d%%)" ), skill.obj().name(), cur_level,
                          cur_level_exercise, next_level, next_level_exercise, cost / 100 );
}

std::vector<proficiency_id> talker_character_const::proficiencies_offered_to(
    const_talker const &student ) const
{
    if( student.get_const_character() ) {
        return ccb::domains::character::proficiencies_offered_to( *me_chr_const,
                student.get_const_character() );
    } else {
        return {};
    }
}

std::string talker_character_const::proficiency_training_text( const_talker const &student,
        const proficiency_id &proficiency ) const
{
    Character const *pupil = student.get_const_character();
    if( !pupil ) {
        return "";
    }
    const time_duration time_needed = proficiency->time_to_learn();
    const time_duration current_time = time_needed -
                                       ccb::domains::character::proficiency_training_needed( *pupil,  proficiency );

    const int cost = calc_proficiency_training_cost( *me_chr_const, *pupil, proficiency );
    const std::string name = proficiency->name();
    const float pct_before = current_time * 100.0f / time_needed;
    const float pct_after = ( current_time + 15_minutes ) * 100.0f / time_needed;
    const std::string after_str = pct_after >= 100.0f ? pgettext( "NPC training: proficiency learned",
                                  "done" ) : string_format( "%2.0f%%", pct_after );

    if( cost > 0 ) {
        //~ Proficiency name: (current_practice) -> (next_practice) (cost in dollars)
        return string_format( _( "%s: (%2.0f%%) -> (%s) (cost $%d)" ), name, pct_before, after_str,
                              cost / 100 );
    }
    //~ Proficiency name: (current_practice) -> (next_practice)
    return string_format( _( "%s: (%2.0f%%) -> (%s)" ), name, pct_before, after_str );
}

std::vector<matype_id> talker_character_const::styles_offered_to( const_talker const &student )
const
{
    if( student.get_const_character() ) {
        return ccb::domains::character::styles_offered_to( *me_chr_const,  student.get_const_character() );
    } else {
        return {};
    }
}

std::string talker_character_const::style_training_text( const_talker const &student,
        const matype_id &style ) const
{
    const npc *me_npc = me_chr_const->as_npc();
    if( !student.get_const_character() ) {
        return "";
    } else if( me_npc == nullptr ||
               me_npc->is_ally( *student.get_const_character() ) ) {
        return string_format( "%s", style.obj().name );
    } else {
        return string_format( _( "%s ( cost $%d )" ), style.obj().name, 8 );
    }
}

std::vector<spell_id> talker_character_const::spells_offered_to( const_talker const &student ) const
{
    if( student.get_const_character() ) {
        return ccb::domains::character::spells_offered_to( *me_chr_const,  student.get_const_character() );
    } else {
        return {};
    }
}

std::string talker_character_const::spell_training_text( const_talker const &student,
        const spell_id &sp ) const
{
    Character const *pupil = student.get_const_character();
    if( !pupil ) {
        return "";
    }
    const spell &temp_spell = me_chr_const->progression().magic->get_spell( sp );
    const bool knows = pupil->progression().magic->knows_spell( sp );
    const int cost = ccb::domains::character::calc_spell_training_cost( *( me_chr_const ),  knows,
                     temp_spell.get_difficulty( *pupil ),
                     temp_spell.get_level( me_chr_const->world() ) );
    const npc *me_npc = me_chr_const->as_npc();
    std::string text;
    if( cost == 0 && ( me_npc == nullptr || me_npc->is_ally( *pupil ) ) ) {
        text = temp_spell.name();
    } else if( knows ) {
        text = string_format( _( "%s: 1 hour lesson (cost %s)" ), temp_spell.name(),
                              format_money( cost ) );
    } else {
        text = string_format( _( "%s: teaching spell knowledge (cost %s)" ),
                              temp_spell.name(), format_money( cost ) );
    }
    return text;
}

std::string talker_character_const::skill_seminar_text( const skill_id &s ) const
{
    int lvl = me_chr_const->get_skill_level( s );
    return string_format( "%s (%d)", s.obj().name(), lvl );
}

std::string talker_character_const::proficiency_seminar_text( const proficiency_id &p ) const
{
    return p->name();
}

std::string talker_character_const::style_seminar_text( const matype_id &m ) const
{
    return m->name.translated();
}

std::string talker_character_const::spell_seminar_text( const spell_id &s ) const
{
    return s->name.translated();
}

std::vector<bodypart_id> talker_character_const::get_all_body_parts( get_body_part_flags flags )
const
{
    return me_chr_const->get_all_body_parts( flags );
}

int talker_character_const::get_part_hp_cur( const bodypart_id &id ) const
{
    return me_chr_const->get_part_hp_cur( id );
}

int talker_character_const::get_part_hp_max( const bodypart_id &id ) const
{
    return me_chr_const->get_part_hp_max( id );
}

void talker_character::set_part_hp_cur( const bodypart_id &id, int set )
{
    me_chr->set_part_hp_cur( id, set );
}

void talker_character::set_all_parts_hp_cur( int set )
{
    me_chr->set_all_parts_hp_cur( set );
}

bool talker_character_const::get_is_alive() const
{
    return !me_chr_const->is_dead_state();
}

bool talker_character_const::is_warm() const
{
    return me_chr_const->is_warm();
}

void talker_character::die( map *here )
{
    me_chr->die( here, nullptr );
}

matec_id talker_character_const::get_random_technique( Creature const &t, bool crit,
        bool dodge_counter, bool block_counter, const std::vector<matec_id> &blacklist ) const
{
    return std::get<0>( ccb::domains::character::pick_technique( *me_chr_const,  t,
                        me_chr_const->used_weapon(), crit,
                        dodge_counter,
                        block_counter,
                        blacklist ) );
}

bool talker_character_const::is_in_vehicle() const
{
    return talker_character_target_map( *me_chr_const ).veh_at( me_chr_const->pos_bub() ).has_value();
}

void talker_character::attack_target( Creature &t, bool allow_special,
                                      const matec_id &force_technique, bool allow_unarmed, int forced_movecost )
{
    me_chr->melee_attack( t, allow_special, force_technique, allow_unarmed, forced_movecost );
}

void talker_character::learn_martial_art( const matype_id &id )
{
    me_chr->progression().martial_arts_data->add_martialart( id );
}

void talker_character::forget_martial_art( const matype_id &id )
{
    me_chr->progression().martial_arts_data->clear_style( id );
}

int talker_character_const::climate_control_str_heat() const
{
    return ccb::domains::character::climate_control_strength( *me_chr_const ).first;
}

int talker_character_const::climate_control_str_chill() const
{
    return ccb::domains::character::climate_control_strength( *me_chr_const ).second;
}

bool talker_character::buy_monster( talker &seller, const mtype_id &mtype, int cost,
                                    int count, bool pacified, const translation &name )
{
    static const efftype_id effect_pacified( "pacified" );
    static const efftype_id effect_pet( "pet" );

    if( !is_valid() ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = me_chr->world();
    const bool local_avatar = wr != nullptr && wr->primary_avatar() != nullptr &&
                              me_chr == &wr->u();
    npc *seller_guy = seller.get_npc();
    if( !seller_guy ) {
        if( local_avatar ) {
            ccb::sim::messages::push(
                wr, m_info, "%s",
                string_format( _( "%s can't sell you any %s" ), seller.disp_name(), mtype.obj().nname( 2 ) ) );
        }
        return false;
    }
    const bool paid = cost <= 0 ||
                      ( local_avatar ? npc_trading::pay_npc( *seller_guy, cost )
                        : npc_trading::pay_npc( *seller_guy, *me_chr, cost ) );
    if( !paid ) {
        if( local_avatar ) {
            ccb::sim::messages::push( wr, m_info, "%s", _( "You can't afford it!" ) );
        }
        return false;
    }

    for( int i = 0; i < count; i++ ) {
        monster *const mon_ptr = wr != nullptr ?
                                 ccb::domains::game::place_critter_around( *wr, mtype, me_chr->pos_bub(), 3 ) : nullptr;
        if( !mon_ptr ) {
            add_msg_debug( debugmode::DF_TALKER,
                           "Cannot place u_buy_monster, no valid placement locations." );
            break;
        }
        monster &tmp = *mon_ptr;
        // Our monster is always a pet.
        tmp.friendly = -1;
        tmp.add_effect( effect_pet, 1_turns, true );

        if( pacified ) {
            tmp.add_effect( effect_pacified, 1_turns, true );
        }

        if( !name.empty() ) {
            tmp.unique_name = name.translated();
        }
    }

    if( local_avatar ) {
        if( name.empty() ) {
            ccb::sim::messages::push(
                wr, m_info, "%s",
                string_format( _( "%1$s gives you %2$d %3$s." ), seller_guy->get_name(),
                               count, mtype.obj().nname( count ) ) );
        } else {
            ccb::sim::messages::push(
                wr, m_info, "%s",
                string_format( _( "%1$s gives you %2$s." ), seller_guy->get_name(), name ) );
        }
    }
    return true;
}

ccb::sim::WorldRuntime *talker_character_const::world() const noexcept
{
    return me_chr_const != nullptr ? me_chr_const->world() : nullptr;
}

std::vector<std::string> talker_character_const::get_topics( bool ) const
{
    std::vector<std::string> add_topics;
    if( me_chr_const == nullptr || !ccb::domains::character::has_player_session( *me_chr_const ) ) {
        return add_topics;
    }
    if( has_trait( trait_PROF_FOODP ) &&
        !( is_wearing( itype_foodperson_mask ) ||
           is_wearing( itype_foodperson_mask_on ) ) ) {
        add_topics.emplace_back( "TALK_NOFACE" );
    }
    return add_topics;
}

int talker_character_const::parse_mod( const std::string &attribute, const int factor ) const
{
    if( me_chr_const == nullptr || !ccb::domains::character::has_player_session( *me_chr_const ) ) {
        return 0;
    }
    int modifier = 0;
    if( attribute == "U_INTIMIDATE" ) {
        modifier = ccb::domains::character::intimidation( *me_chr_const );
    } else if( attribute.find( "u_has_trait" ) != std::string::npos ) {
        const std::string after = "u_has_trait: ";
        const trait_id checked_trait = trait_id( attribute.substr( after.size() ) );
        modifier = me_chr_const->has_trait( checked_trait ) ? 1 : 0;
    } else if( attribute == "LOWFUNC_PSYCHOPATH" ) {
        modifier = me_chr_const->has_flag( json_flag_PSYCHOPATH ) &&
                   me_chr_const->get_int() <= 8 ? 1 : 0;
    } else if( attribute == "HIGHFUNC_PSYCHOPATH" ) {
        modifier = me_chr_const->has_flag( json_flag_PSYCHOPATH ) &&
                   me_chr_const->get_int() >= 16 ? 1 : 0;
    }

    modifier *= factor;
    return modifier;
}

int talker_character_const::trial_chance_mod( const std::string &trial_type ) const
{
    if( me_chr_const == nullptr || !ccb::domains::character::has_player_session( *me_chr_const ) ) {
        return 0;
    }
    int chance = 0;
    const social_modifiers &me_mods =
        ccb::domains::character::get_mutation_bionic_social_mods( *me_chr_const );
    if( trial_type == "lie" ) {
        chance += ccb::domains::character::lie_skill( *me_chr_const ) + me_mods.lie;
    } else if( trial_type == "persuade" ) {
        chance += ccb::domains::character::persuade_skill( *me_chr_const ) + me_mods.persuade;
    } else if( trial_type == "intimidate" ) {
        chance += ccb::domains::character::intimidation( *me_chr_const ) + me_mods.intimidate;
    }
    return chance;
}

int talker_character_const::get_daily_calories( int day, std::string const &type ) const
{
    if( me_chr_const == nullptr || !ccb::domains::character::has_player_session( *me_chr_const ) ) {
        return 0;
    }
    return me_chr_const->get_daily_calories( day, type );
}

std::unique_ptr<talker> talker::create( Character &me )
{
    return me.make_talker();
}

std::unique_ptr<talker> talker::create( Character *me )
{
    return me ? me->make_talker() : std::make_unique<talker_character>( nullptr );
}

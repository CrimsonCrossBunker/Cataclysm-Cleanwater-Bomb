#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/character/pimpl.h"
#include "domains/character/skill.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"

bool Character::has_proficiency( const proficiency_id &prof ) const
{
    return progression_._proficiencies->has_learned( prof );
}

float Character::get_proficiency_practice( const proficiency_id &prof ) const
{
    return progression_._proficiencies->pct_practiced( prof );
}

time_duration ccb::domains::character::get_proficiency_practiced_time( const Character &char_self,
        const proficiency_id &prof )
{
    return char_self.progression()._proficiencies->pct_practiced_time( prof );
}

void ccb::domains::character::set_proficiency_practiced_time( Character &char_self,
        const proficiency_id &prof, int turns )
{
    if( turns < 0 ) {
        char_self.progression()._proficiencies->remove( prof );
        return;
    }
    char_self.progression()._proficiencies->set_time_practiced( prof,
            time_duration::from_turns( turns ) );
}

bool ccb::domains::character::has_prof_prereqs( const Character &char_self,
        const proficiency_id &prof )
{
    return char_self.progression()._proficiencies->has_prereqs( prof );
}

void Character::add_proficiency( const proficiency_id &prof, bool ignore_requirements,
                                 bool recursive )
{
    if( ignore_requirements ) {
        progression_._proficiencies->direct_learn( prof );
        return;
    }
    progression_._proficiencies->learn( prof, recursive );
}

void ccb::domains::character::lose_proficiency( Character &char_self,  const proficiency_id &prof,
        bool ignore_requirements )
{
    if( ignore_requirements ) {
        char_self.progression()._proficiencies->direct_remove( prof );
        return;
    }
    char_self.progression()._proficiencies->remove( prof );
}

std::vector<display_proficiency> ccb::domains::character::display_proficiencies(
    const Character &char_self )
{
    return char_self.progression()._proficiencies->display();
}

bool Character::practice_proficiency( const proficiency_id &prof, const time_duration &amount,
                                      const std::optional<time_duration> &max )
{
    // Proficiencies can ignore focus using the `ignore_focus` JSON property
    const bool ignore_focus = prof->ignore_focus();
    float focus_adjusted = ccb::domains::character::adjust_for_focus( *this,
                           to_seconds<float>( amount ) );
    const time_duration &focused_amount = ignore_focus ? amount : time_duration::from_seconds(
            focus_adjusted );

    const float pct_before = progression_._proficiencies->pct_practiced( prof );
    const bool learned = progression_._proficiencies->practice( prof, focused_amount,
                         ignore_focus ? 0.f : std::fmod( focus_adjusted, 1.f ), max );
    const float pct_after = progression_._proficiencies->pct_practiced( prof );

    // Drain focus if necessary
    if( !ignore_focus && pct_after > pct_before ) {
        mind_.focus_pool -= mind_.focus_pool / 100;
    }

    if( learned ) {
        const character_action_guard lifetime( *this );
        if( world() != nullptr && world()->events() != nullptr ) {
            world()->events()->send<event_type::gains_proficiency>( getID(), prof );
        }
        if( !lifetime ) {
            return learned;
        }
        add_msg_if_player( m_good, _( "You are now proficient in %s!" ), prof->name() );
    }
    return learned;
}

time_duration ccb::domains::character::proficiency_training_needed( const Character &char_self,
        const proficiency_id &prof )
{
    return char_self.progression()._proficiencies->training_time_needed( prof );
}

std::vector<proficiency_id> ccb::domains::character::known_proficiencies(
    const Character &char_self )
{
    return char_self.progression()._proficiencies->known_profs();
}

std::vector<proficiency_id> ccb::domains::character::learning_proficiencies(
    const Character &char_self )
{
    return char_self.progression()._proficiencies->learning_profs();
}

int ccb::domains::character::get_proficiency_bonus( const Character &char_self,
        const std::string &category,
        proficiency_bonus_type prof_bonus )
{
    return char_self.progression()._proficiencies->get_proficiency_bonus( category, prof_bonus );
}

void ccb::domains::character::set_proficiency_practice( Character &char_self,
        const proficiency_id &id, const time_duration &amount )
{
    if( !test_mode ) {
        return;
    }

    char_self.progression()._proficiencies->set_time_practiced( id, amount );
}

std::vector<proficiency_id> ccb::domains::character::proficiencies_offered_to(
    const Character &char_self,  const Character *guy )
{
    std::vector<proficiency_id> ret;
    for( const proficiency_id &known : ccb::domains::character::known_proficiencies( char_self ) ) {
        if( known->is_teachable() && ( !guy || !guy->has_proficiency( known ) ) ) {
            ret.push_back( known );
        }
    }
    return ret;
}

void ccb::domains::character::store_practice_state( const Character &char_self,  JsonOut &out,
        bool include_recipes )
{
    out.start_object();
    out.member( "skills" );
    out.start_object();
    for( const auto &entry : ccb::domains::character::get_all_skills( char_self ) ) {
        out.member( entry.first.str(), entry.second );
    }
    out.end_object();
    out.member( "proficiencies", *char_self.progression()._proficiencies );
    if( include_recipes ) {
        out.member( "recipes", *char_self.progression().learned_recipes );
        out.member( "items_identified", char_self.inventory_state().items_identified );
        out.member( "book_chapters", char_self.progression().book_chapters );
    }
    out.end_object();
}

void ccb::domains::character::load_practice_state( Character &char_self,  const JsonObject &data )
{
    if( char_self.world() != nullptr ) {
        data.bind_world( char_self.world() );
    }
    SkillLevelMap skills;
    for( const JsonMember &entry : data.get_object( "skills" ) ) {
        const skill_id id( entry.name() );
        if( !id.is_valid() ) {
            data.throw_error_at( "skills", "Unknown skill in activity result" );
        }
        skills[id].deserialize( entry.get_object() );
    }
    proficiency_set proficiencies;
    proficiencies.deserialize( data.get_object( "proficiencies" ) );
    *char_self.progression()._skills = std::move( skills );
    *char_self.progression()._proficiencies = std::move( proficiencies );
    data.read( "recipes", *char_self.progression().learned_recipes );
    data.read( "items_identified", char_self.inventory_state().items_identified );
    data.read( "book_chapters", char_self.progression().book_chapters );
}

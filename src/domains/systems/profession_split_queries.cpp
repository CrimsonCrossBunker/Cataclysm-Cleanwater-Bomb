#include "domains/systems/profession.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <ostream>
#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/missions/mission.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/past_achievements_info.h"
#include "domains/character/pimpl.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "sim/world/world_runtime.h"

static const achievement_id achievement_achievement_arcade_mode( "achievement_arcade_mode" );

const string_id<profession> &profession::ident() const
{
    return id;
}

std::string profession::gender_appropriate_name( bool male ) const
{
    if( male ) {
        return _name_male.translated();
    } else {
        return _name_female.translated();
    }
}

std::string profession::description( bool male ) const
{
    if( male ) {
        return _description_male.translated();
    } else {
        return _description_female.translated();
    }
}

signed int profession::point_cost() const
{
    return _point_cost;
}

std::optional<int> profession::starting_cash() const
{
    return _starting_cash;
}

vproto_id profession::vehicle() const
{
    return _starting_vehicle;
}

std::vector<mtype_id> profession::pets() const
{
    return _starting_pets;
}

std::vector<addiction> profession::addictions() const
{
    return _starting_addictions;
}

std::vector<bionic_id> profession::CBMs() const
{
    return _starting_CBMs;
}

std::vector<proficiency_id> profession::proficiencies() const
{
    return _starting_proficiencies;
}

std::vector<recipe_id> profession::recipes() const
{
    return _starting_recipes;
}

std::vector<matype_id> profession::ma_known() const
{
    return _starting_martialarts;
}

std::vector<matype_id> profession::ma_choices() const
{
    return _starting_martialarts_choices;
}

bool profession::allows_hobby( const string_id<profession> &hobby ) const
{
    if( hobbies_whitelist && !_hobby_exclusion.empty() ) {
        return _hobby_exclusion.count( hobby ) == 1;
    }
    return _hobby_exclusion.count( hobby ) == 0;
}

std::vector<trait_and_var> profession::get_locked_traits() const
{
    return _starting_traits;
}

std::set<trait_id> profession::get_forbidden_traits() const
{
    return _forbidden_traits;
}

trait_id profession::pick_background( const ccb::sim::WorldRuntime *const world ) const
{
    if( mutation_branch::get_group( _starting_npc_background ) == nullptr ) {
        debugmsg( "invalid trait group ID for profession: " + id.str() );
        return trait_id();
    }
    const trait_group::Trait_list &background =
        trait_group::traits_from( _starting_npc_background, world );
    if( !background.empty() ) {
        return background.front().trait;
    }
    return trait_id();
}

profession::StartingSkillList profession::skills() const
{
    return _starting_skills;
}

bool profession::has_flag( const std::string &flag ) const
{
    return flags.count( flag ) != 0;
}

ret_val<void> profession::can_afford( const Character &you, const int points ) const
{
    if( point_cost() - you.identity().prof->point_cost() <= points ) {
        return ret_val<void>::make_success();
    }

    return ret_val<void>::make_failure( _( "You don't have enough points" ) );
}

ret_val<void> profession::can_pick() const
{
    const bool meta_progression = options_manager::get_option<bool>(
                                      DynamicDataLoader::get_instance().options(), "META_PROGRESS" );
    // if meta progression is disabled then skip this
    if( get_past_achievements().is_completed( achievement_achievement_arcade_mode ) ||
        ( !meta_progression && !has_hard_requirement() ) ) {
        return ret_val<void>::make_success();
    }

    if( !_requirements.empty() ) {
        bool has_all_req = true;
        std::vector<std::string> req_names;
        for( const auto req : _requirements ) {
            bool has_this_req = get_past_achievements().is_completed( req->id );
            has_all_req &= has_this_req;
            req_names.emplace_back( colorize( req->name().translated(), has_this_req ? c_green : c_red ) );
        }
        std::string fail_msg = n_gettext(
                                   _( "You must complete the achievement \"%s\" to unlock this profession." ),
                                   _( "You must complete these achievements to unlock this profession: %s" ), _requirements.size() );
        if( !meta_progression ) {
            fail_msg += _( "\nThis profession can only be unlocked through achievements." );
        }
        if( !has_all_req ) {
            return ret_val<void>::make_failure(
                       fail_msg,
                       enumerate_as_string( req_names ) );
        }
    }

    return ret_val<void>::make_success();
}

bool profession::is_locked_trait( const trait_id &trait ) const
{
    auto pred = [&trait]( const trait_and_var & query ) {
        return query.trait == trait;
    };
    return std::find_if( _starting_traits.begin(), _starting_traits.end(),
                         pred ) != _starting_traits.end();
}

bool profession::is_forbidden_trait( const trait_id &trait ) const
{
    return _forbidden_traits.count( trait ) != 0;
}

bool profession::chargen_allow_npc() const
{
    return _chargen_allow_npc;
}

std::map<spell_id, int> profession::spells() const
{
    return _starting_spells;
}

void profession::learn_spells( Character &you ) const
{
    for( const auto &[spell_id, level] : spells() ) {
        you.progression().magic->learn_spell( spell_id, you, true );
        spell &sp = you.progression().magic->get_spell( spell_id );
        while( sp.get_level( you.world() ) < level && !sp.is_max_level( you ) ) {
            sp.gain_level( you );
        }
    }
}

std::vector<effect_on_condition_id> profession::get_eocs() const
{
    return effect_on_conditions;
}

bool profession::has_platform_start_handler() const noexcept
{
    return !lua_platform_mod.empty() && !lua_platform_start_handler.empty();
}

const std::string &profession::platform_start_mod() const noexcept
{
    return lua_platform_mod;
}

const std::string &profession::platform_start_handler() const noexcept
{
    return lua_platform_start_handler;
}

bool profession_sorter::operator()( const string_id<profession> &a,
                                    const string_id<profession> &b ) const
{
    // The generic ("Unemployed") profession should be listed first.
    const profession *gen = profession::generic();
    if( &b.obj() == gen ) {
        return false;
    } else if( &a.obj() == gen ) {
        return true;
    }

    if( !a->can_pick().success() && b->can_pick().success() ) {
        return false;
    }

    if( a->can_pick().success() && !b->can_pick().success() ) {
        return true;
    }

    if( sort_by_points ) {
        return a->point_cost() < b->point_cost();
    } else {
        return localized_compare( a->gender_appropriate_name( male ),
                                  b->gender_appropriate_name( male ) );
    }
}

profession_id profession::get_profession_id() const
{
    return id;
}

bool profession::has_hard_requirement() const
{
    return hard_requirement;
}

bool profession::is_hobby() const
{
    return _subtype == "hobby";
}

const std::vector<mission_type_id> &profession::missions() const
{
    return _missions;
}

std::vector<achievement_id> profession::get_requirements() const
{
    return _requirements;
}

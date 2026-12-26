#include "domains/character/character_components.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/crafting/craft_command.h"
#include "domains/items/inventory.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/systems/profession_group.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

static const profession_group_id
profession_group_adult_basic_background( "adult_basic_background" );

consumption_event::consumption_event( const item &food, const time_point &now ) : time( now )
{
    type_id = food.typeId();
    component_hash = ccb::domains::items::make_component_hash( food );
}

namespace ccb::domains::character
{

namespace
{

ccb::sim::body::body_part_tag map_body_part_tag( const body_part_type &bpt ) noexcept
{
    const bp_type limb_type = bpt.primary_limb_type();
    if( limb_type == bp_type::leg || limb_type == bp_type::foot || limb_type == bp_type::wing ) {
        return ccb::sim::body::body_part_tag::locomotion;
    }
    if( limb_type == bp_type::arm || limb_type == bp_type::hand || limb_type == bp_type::tail ) {
        return ccb::sim::body::body_part_tag::manipulator;
    }
    if( limb_type == bp_type::sensor ) {
        return ccb::sim::body::body_part_tag::sensor;
    }
    return ( limb_type == bp_type::head || limb_type == bp_type::torso || bpt.is_vital )
           ? ccb::sim::body::body_part_tag::vital
           : ccb::sim::body::body_part_tag::organ;
}

} // namespace

CharacterIdentity::CharacterIdentity() = default;
CharacterIdentity::~CharacterIdentity() = default;
CharacterIdentity::CharacterIdentity( CharacterIdentity && ) noexcept( map_is_noexcept ) = default;
CharacterIdentity &CharacterIdentity::operator=( CharacterIdentity && )
noexcept( list_is_noexcept ) = default;

CharacterBody::CharacterBody() : size_class( creature_size::medium ) {}
CharacterBody::~CharacterBody() = default;
CharacterBody::CharacterBody( CharacterBody && ) noexcept( map_is_noexcept ) = default;
CharacterBody &CharacterBody::operator=( CharacterBody && ) noexcept( list_is_noexcept ) = default;

std::vector<ccb::sim::body::body_part_state> CharacterBody::read_sim_parts( const Character &actor )
{
    std::vector<ccb::sim::body::body_part_state> out;
    const std::vector<bodypart_id> parts = actor.get_all_body_parts();
    out.reserve( parts.size() );
    for( const bodypart_id &bp : parts ) {
        const body_part_type &bpt = bp.obj();
        out.push_back( {
            bp.id().str(),
            map_body_part_tag( bpt ),
            actor.get_part_hp_cur( bp ),
            actor.get_part_hp_max( bp ),
            std::max( 0.1f, bpt.hit_size ),
        } );
    }
    return out;
}

float CharacterBody::capability_factor( const Character &actor,
                                        const ccb::sim::body::body_part_tag tag )
{
    return ccb::sim::body::compute_capability_factor( read_sim_parts( actor ), tag );
}

CharacterMetabolism::CharacterMetabolism() = default;
CharacterMetabolism::~CharacterMetabolism() = default;
CharacterMetabolism::CharacterMetabolism( CharacterMetabolism && )
noexcept( map_is_noexcept ) = default;
CharacterMetabolism &CharacterMetabolism::operator=( CharacterMetabolism && )
noexcept( list_is_noexcept ) = default;

CharacterInventoryAndWorn::CharacterInventoryAndWorn() = default;
CharacterInventoryAndWorn::~CharacterInventoryAndWorn() = default;
CharacterInventoryAndWorn::CharacterInventoryAndWorn( CharacterInventoryAndWorn && )
noexcept( map_is_noexcept ) = default;
CharacterInventoryAndWorn &CharacterInventoryAndWorn::operator=(
    CharacterInventoryAndWorn && ) noexcept( list_is_noexcept ) = default;

CharacterCraftingCache::CharacterCraftingCache() = default;
CharacterCraftingCache::~CharacterCraftingCache() = default;
CharacterCraftingCache::CharacterCraftingCache( CharacterCraftingCache && ) noexcept = default;
CharacterCraftingCache &CharacterCraftingCache::operator=(
    CharacterCraftingCache && ) noexcept = default;

CharacterProgression::CharacterProgression() = default;
CharacterProgression::~CharacterProgression() = default;
CharacterProgression::CharacterProgression( CharacterProgression && )
noexcept( map_is_noexcept ) = default;
CharacterProgression &CharacterProgression::operator=( CharacterProgression && )
noexcept( list_is_noexcept ) = default;

CharacterMind::CharacterMind() = default;
CharacterMind::~CharacterMind() = default;
CharacterMind::CharacterMind( CharacterMind && ) noexcept( map_is_noexcept ) = default;
CharacterMind &CharacterMind::operator=( CharacterMind && ) noexcept( list_is_noexcept ) = default;

PlayerSessionState &CharacterMind::ensure_player_session()
{
    if( !player_session ) {
        player_session = std::make_unique<PlayerSessionState>();
    }
    return *player_session;
}

bool CharacterHasMissionItemFilter::operator()( const item &it ) const
{
    return it.mission_id == mission_id ||
    ccb::domains::items::has_any_with( it,  [&]( const item & sub ) {
        return sub.mission_id == mission_id;
    }, pocket_type::E_FILE_STORAGE );
}

} // namespace ccb::domains::character

void ccb::domains::character::set_skills_from_hobbies( Character &char_self,  bool no_override )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const profession::StartingSkill &e : profession->skills() ) {
            if( no_override ) {
                continue;
            }
            if( char_self.get_skill_level( e.first ) < e.second ) {
                char_self.set_skill_level( e.first, e.second );
            }
        }
    }
}

void ccb::domains::character::set_recipes_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const recipe_id &recipeID : profession->recipes() ) {
            const recipe &r = recipe_dictionary::get_craft( recipeID->result() );
            char_self.learn_recipe( &r );
        }
    }
}

void ccb::domains::character::set_proficiencies_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const proficiency_id &proficiency : profession->proficiencies() ) {
            // Do not duplicate proficiencies
            if( !char_self.progression()._proficiencies->has_learned( proficiency ) ) {
                char_self.add_proficiency( proficiency );
            }
        }
    }
}

void ccb::domains::character::set_bionics_from_hobbies( Character &char_self )
{
    for( const profession *profession : char_self.identity().hobbies ) {
        for( const bionic_id &bio : profession->CBMs() ) {
            if( char_self.has_bionic( bio ) && !bio->dupes_allowed ) {
                return;
            } else {
                char_self.add_bionic( bio );
            }
        }
    }
}

std::vector<trait_id> Character::get_mutations( bool include_hidden,
        bool ignore_enchantments, const std::function<bool( const mutation_branch & )> &filter ) const
{
    std::vector<trait_id> result;
    result.reserve( body_state_.my_mutations.size() +
                    body_state_.old_mutation_cache->get_mutations().size() );
    for( const std::pair<const trait_id, trait_data> &t : body_state_.my_mutations ) {
        const mutation_branch &mut = t.first.obj();
        if( include_hidden || mut.player_display ) {
            if( filter == nullptr || filter( mut ) ) {
                result.push_back( t.first );
            }
        }
    }
    if( !ignore_enchantments ) {
        for( const trait_id &ench_trait : body_state_.old_mutation_cache->get_mutations() ) {
            if( include_hidden || ench_trait->player_display ) {
                bool found = false;
                for( const trait_id &exist : result ) {
                    if( exist == ench_trait ) {
                        found = true;
                        break;
                    }
                }
                if( !found ) {
                    if( filter == nullptr || filter( ench_trait.obj() ) ) {
                        result.push_back( ench_trait );
                    }
                }
            }
        }
    }
    return result;
}

std::vector<trait_id> ccb::domains::character::get_functioning_mutations(
    const Character &char_self,  bool include_hidden,
    bool ignore_enchantments, const std::function<bool( const mutation_branch & )> &filter )
{
    std::vector<trait_id> result;
    const auto &test = ignore_enchantments ? char_self.body_state().my_mutations :
                       char_self.body_state().cached_mutations;
    result.reserve( test.size() );
    for( const std::pair<const trait_id, Character::trait_data> &t : test ) {
        if( t.second.corrupted == 0 ) {
            const mutation_branch &mut = t.first.obj();
            if( include_hidden || mut.player_display ) {
                if( filter == nullptr || filter( mut ) ) {
                    result.push_back( t.first );
                }
            }
        }
    }
    return result;
}

std::vector<trait_and_var> ccb::domains::character::get_mutations_variants(
    const Character &char_self,  bool include_hidden,
    bool ignore_enchantments )
{
    std::vector<trait_and_var> result;
    const auto &test = ignore_enchantments ? char_self.body_state().my_mutations :
                       char_self.body_state().cached_mutations;
    result.reserve( test.size() );
    for( const std::pair<const trait_id, Character::trait_data> &t : test ) {
        if( t.second.corrupted == 0 ) {
            if( include_hidden || t.first.obj().player_display ) {
                const std::string &variant = t.second.variant != nullptr ? t.second.variant->id : "";
                result.emplace_back( t.first, variant );
            }
        }
    }
    return result;
}

void ccb::domains::character::clear_mutations( Character &char_self )
{
    while( !char_self.body_state().my_traits.empty() ) {
        char_self.body_state().my_traits.erase( *char_self.body_state().my_traits.begin() );
    }
    while( !char_self.body_state().my_mutations.empty() ) {
        char_self.body_state().my_mutations.erase( char_self.body_state().my_mutations.begin() );
    }
    while( !char_self.body_state().my_mutations_dirty.empty() ) {
        char_self.body_state().my_mutations_dirty.erase(
            char_self.body_state().my_mutations_dirty.begin() );
    }
    while( !char_self.body_state().cached_mutations.empty() ) {
        const trait_id trait = char_self.body_state().cached_mutations.begin()->first;
        char_self.body_state().cached_mutations.erase( char_self.body_state().cached_mutations.begin() );
        ccb::domains::character::mutation_loss_effect( char_self,  trait );
    }
    char_self.body_state().old_mutation_cache->clear();
    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}

void ccb::domains::character::empty_skills( Character &char_self )
{
    for( auto &sk : *char_self.progression()._skills ) {
        sk.second = SkillLevel();
    }
}

void ccb::domains::character::randomize_cosmetic_trait( Character &char_self,
        const std::string &mutation_type )
{
    trait_id trait = ccb::domains::character::get_random_trait( char_self,  [mutation_type](
    const mutation_branch & mb ) {
        return mb.points == 0 && mb.types.count( mutation_type );
    } );

    if( !ccb::domains::character::has_conflicting_trait( char_self,  trait ) ) {
        char_self.toggle_trait( trait );
    }
}

void ccb::domains::character::add_default_background( Character &char_self )
{
    for( const profession_group &prof_grp : profession_group::get_all() ) {
        if( prof_grp.get_id() == profession_group_adult_basic_background ) {
            for( const profession_id &hobb : prof_grp.get_professions() ) {
                char_self.identity().hobbies.insert( &hobb.obj() );
            }
        }
    }
}

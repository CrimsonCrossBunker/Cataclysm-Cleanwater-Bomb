#include "domains/character/mutation.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/omdata.h"
#include "domains/map/pathfinding.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const flag_id json_flag_INTEGRATED( "INTEGRATED" );
static const json_character_flag json_flag_ROBUST_GENETIC( "ROBUST_GENETIC" );
static const mutation_category_id mutation_category_ANY( "ANY" );

namespace io
{

template<>
std::string enum_to_string<mutagen_technique>( mutagen_technique data )
{
    switch( data ) {
        // *INDENT-OFF*
        case mutagen_technique::consumed_mutagen: return "consumed_mutagen";
        case mutagen_technique::injected_mutagen: return "injected_mutagen";
        case mutagen_technique::consumed_purifier: return "consumed_purifier";
        case mutagen_technique::injected_purifier: return "injected_purifier";
        case mutagen_technique::injected_smart_purifier: return "injected_smart_purifier";
        // *INDENT-ON*
        case mutagen_technique::num_mutagen_techniques:
            break;
    }
    cata_fatal( "Invalid mutagen_technique" );
}

} // namespace io

bool Character::has_trait( const trait_id &b ) const
{
    auto mutit = body_state_.cached_mutations.find( b );
    if( mutit != body_state_.cached_mutations.end() ) {
        return mutit->second.corrupted == 0;
    }
    return false;
}

bool ccb::domains::character::has_permanent_trait( const Character &char_self,  const trait_id &b )
{
    return char_self.body_state().my_mutations.count( b );
}

bool ccb::domains::character::has_trait_variant( const Character &char_self,
        const trait_and_var &test )
{
    auto mutit = char_self.body_state().cached_mutations.find( test.trait );
    if( mutit != char_self.body_state().cached_mutations.end() ) {
        if( mutit->second.variant != nullptr ) {
            return mutit->second.variant->id == test.variant;
        } else {
            return test.variant.empty();
        }
    }

    return false;
}

bool ccb::domains::character::has_trait_flag( const Character &char_self,
        const json_character_flag &b )
{
    const auto &mutations = char_self.body_state().cached_mutations;
    if( mutations.empty() ) {
        return false;
    }
    auto &cache = char_self.body_state().trait_flag_cache;
    const auto iter = cache.find( b );
    if( iter != cache.end() ) {
        return iter->second;
    }

    for( const std::pair<const trait_id, Character::trait_data> &entry : mutations ) {
        if( entry.second.corrupted != 0 ) {
            continue;
        }
        const mutation_branch &mut_data = entry.first.obj();
        if( mut_data.flags.count( b ) > 0 ) {
            cache[b] = true;
            return true;
        }
        if( mut_data.activated ) {
            if( ( mut_data.active_flags.count( b ) > 0 && entry.second.powered ) ||
                ( mut_data.inactive_flags.count( b ) > 0 && !entry.second.powered ) ) {
                cache[b] = true;
                return true;
            }
        }
    }

    cache[b] = false;
    return false;
}

int ccb::domains::character::count_trait_flag( const Character &char_self,
        const json_character_flag &b )
{
    int ret = 0;
    // UGLY, SLOW, should be cached as my_mutation_flags or something
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const mutation_branch &mut_data = mut.obj();
        if( mut_data.flags.count( b ) > 0 ) {
            ret++;
        } else if( mut_data.activated ) {
            if( ( mut_data.active_flags.count( b ) > 0 && char_self.has_active_mutation( mut ) ) ||
                ( mut_data.inactive_flags.count( b ) > 0 && !char_self.has_active_mutation( mut ) ) ) {
                ret++;
            }
        }
    }

    return ret;
}

bool Character::has_base_trait( const trait_id &b ) const
{
    // Look only at base traits
    return body_state_.my_traits.find( b ) != body_state_.my_traits.end();
}

int ccb::domains::character::get_instability_per_category( const Character &char_self,
        const mutation_category_id &categ )
{
    int mut_count = 0;
    bool robust = char_self.has_flag( json_flag_ROBUST_GENETIC );
    // For each and every trait we have...
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        // only count muts that have 0 or more points, aren't a threshold, have a category, and aren't a base trait.
        if( mut.obj().points > -1 && !mut.obj().threshold && !mut.obj().category.empty() &&
            !char_self.has_base_trait( mut ) ) {
            bool in_categ = false;
            // If among all allowed categories the mutation has, the input category is one of them.
            for( const mutation_category_id &Ch_cat : mut.obj().category ) {
                if( Ch_cat == categ ) {
                    in_categ = true;
                }
            }

            const int height = ccb::domains::character::mutation_height( char_self,  mut );

            // Thus add 1 point if it's in the tree we mutate into, otherwise add 2 points
            // or, if we have Robust Genetics, treat all mutations as in-tree.
            if( in_categ || robust ) {
                mut_count += height * 1;
            } else {
                mut_count += height * 2;
            }
        }
    }
    mut_count = char_self.enchantment_cache->modify_value( enchant_vals::mod::MUT_INSTABILITY_MOD,
                mut_count );
    mut_count = std::max( mut_count, 0 );
    return mut_count;
}

int ccb::domains::character::get_total_in_category( const Character &char_self,
        const mutation_category_id &categ,
        enum mut_count_type count_type )
{
    std::vector<trait_id> list = ccb::domains::character::get_in_category( char_self,  categ,
                                 count_type );
    return list.size();

}

int ccb::domains::character::get_total_in_category_char_has( const Character &char_self,
        const mutation_category_id &categ,
        enum mut_count_type count_type )
{
    int mut_count = 0;
    std::vector<trait_id> list = ccb::domains::character::get_in_category( char_self,  categ,
                                 count_type );
    for( const trait_id mut : list ) {
        if( ccb::domains::character::has_permanent_trait( char_self, mut ) ) {
            mut_count++;
        }
    }
    return mut_count;
}

std::vector<trait_id> ccb::domains::character::get_in_category( const Character & /*char_self*/,
        const mutation_category_id &categ,
        enum mut_count_type count_type )
{
    std::vector<trait_id> list;
    bool is_type = false;

    // Iterate through all available traits in this category and count every one that match our count_type.
    for( const trait_id &traits_iter : mutations_category[categ] ) {
        const mutation_branch &mdata = traits_iter.obj();
        switch( count_type ) {
            case mut_count_type::POSITIVE:
                is_type = ( mdata.points >= 0 );
                break;
            case mut_count_type::NEGATIVE:
                is_type = ( mdata.points <= 0 );
                break;
            default:
                is_type = true; // all traits
                break;
        }
        if( is_type && !mdata.threshold ) {
            list.push_back( mdata.id );
        }
    }
    return list;
}

void Character::toggle_trait( const trait_id &trait_, const std::string &var_ )
{
    // Take copy of argument because it might be a reference into a container
    // we're about to erase from.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const trait_id trait = trait_;
    const auto titer = body_state_.my_traits.find( trait );
    const auto miter = body_state_.my_mutations.find( trait );
    const bool not_found_in_traits = titer == body_state_.my_traits.end();
    const bool not_found_in_mutations = miter == body_state_.my_mutations.end();
    if( not_found_in_traits ) {
        body_state_.my_traits.insert( trait );
    } else {
        body_state_.my_traits.erase( titer );
    }
    // Checking this after toggling my_traits, if we exit the two are now consistent.
    if( not_found_in_traits != not_found_in_mutations ) {
        debugmsg( "my_traits and my_mutations were out of sync for %s\n", trait.str() );
        return;
    }
    if( not_found_in_mutations ) {
        set_mutation( trait, trait->variant( var_ ) );
    } else {
        if( world() != nullptr && world()->events() != nullptr ) {
            world()->events()->send<event_type::loses_mutation>( getID(), trait );
        }
        unset_mutation( trait );
    }
}

void ccb::domains::character::set_mutation_unsafe( Character &char_self,  const trait_id &trait,
        const mutation_variant *variant )
{
    const auto iter = char_self.body_state().my_mutations.find( trait );
    if( iter != char_self.body_state().my_mutations.end() ) {
        return;
    }
    if( variant == nullptr ) {
        variant = trait->pick_variant();
    }
    char_self.body_state().my_mutations.emplace( trait, Character::trait_data{variant} );
    char_self.body_state().my_mutations_dirty.emplace( trait, Character::trait_data{variant} );
    if( !trait.obj().enchantments.empty() ) {
        char_self.recalculate_enchantment_cache();
    } else {
        ccb::domains::character::update_cached_mutations( char_self );
    }
    char_self.reset();
    char_self.enchantment_cache->activate_passive( char_self );
}

void ccb::domains::character::do_mutation_updates( Character &char_self )
{
    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}

void ccb::domains::character::set_mutations( Character &char_self,
        const std::vector<trait_id> &traits )
{
    for( const trait_id &trait : traits ) {
        ccb::domains::character::set_mutation_unsafe( char_self,  trait );
    }
}

void Character::set_mutation( const trait_id &trait, const mutation_variant *variant )
{
    ccb::domains::character::set_mutation_unsafe( *this,  trait, variant );
}

void ccb::domains::character::set_mut_variant( Character &char_self,  const trait_id &trait,
        const mutation_variant *variant )
{
    auto mutit = char_self.body_state().cached_mutations.find( trait );
    if( mutit != char_self.body_state().cached_mutations.end() ) {
        mutit->second.variant = variant;
        if( char_self.body_state().my_mutations.count( trait ) ) {
            char_self.body_state().my_mutations[trait].variant = variant;
        }
        char_self.body_state().trait_flag_cache.clear();
    }
}

void Character::unset_mutation( const trait_id &trait_ )
{
    // Take copy of argument because it might be a reference into a container
    // we're about to erase from.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    add_msg_debug( debugmode::DF_MUTATION, "unset_mutation: attempting to unset trait %s",
                   trait_.c_str() );
    const trait_id trait = trait_;
    const auto iter = body_state_.my_mutations.find( trait );
    if( iter == body_state_.my_mutations.end() ) {
        add_msg_debug( debugmode::DF_MUTATION, "unset_mutation: didn't find trait %s", trait.c_str() );
        return;
    }
    const mutation_branch &mut = *trait;
    body_state_.my_mutations.erase( iter );
    auto exists = find( body_state_.old_mutation_cache->mutations.begin(),
                        body_state_.old_mutation_cache->mutations.end(),
                        trait_ );
    if( exists == body_state_.old_mutation_cache->mutations.end() ) {
        body_state_.cached_mutations.erase( trait_ );
        if( !mut.enchantments.empty() ) {
            recalculate_enchantment_cache();
        } else {
            ccb::domains::character::update_cached_mutations( *this );
        }
        ccb::domains::character::mutation_loss_effect( *this,  trait );
        reset();
        enchantment_cache->activate_passive( *this );
    }
}

void ccb::domains::character::switch_mutations( Character &char_self,  const trait_id &switched,
        const trait_id &target,
        bool start_powered, bool safe )
{
    // Always lose the transformed trait
    char_self.unset_mutation( switched );
    if( safe ) {
        char_self.mutate_towards( target, mutation_category_ANY, nullptr, false );
    } else {
        char_self.set_mutation( target );
    }
    if( char_self.has_trait( target ) ) {
        char_self.body_state().cached_mutations[target].powered = start_powered;
    }
    char_self.body_state().trait_flag_cache.clear();
}

bool ccb::domains::character::can_power_mutation( const Character &char_self,  const trait_id &mut )
{
    bool hunger = mut->hunger && char_self.get_kcal_percent() < 0.5f;
    bool thirst = mut->thirst && char_self.get_thirst() >= 260;
    bool sleepiness = mut->sleepiness && char_self.get_sleepiness() >= sleepiness_levels::EXHAUSTED;
    bool mana = mut->mana && char_self.progression().magic->available_mana() <= mut->cost;
    bool stamina = mut->stamina && char_self.get_stamina() <= mut->cost;

    return !hunger && !sleepiness && !thirst && !mana && !stamina;
}

void ccb::domains::character::mutation_reflex_trigger( Character &char_self,  const trait_id &mut )
{
    if( mut->trigger_list.empty() || !ccb::domains::character::can_power_mutation( char_self,  mut ) ) {
        return;
    }

    bool activate = false;

    std::pair<translation, game_message_type> msg_on;
    std::pair<translation, game_message_type> msg_off;

    for( const std::vector<reflex_activation_data> &vect_rdata : mut->trigger_list ) {
        activate = false;
        // OR conditions: if any trigger is true then this condition is true
        for( const reflex_activation_data &rdata : vect_rdata ) {
            if( rdata.is_trigger_true( char_self ) ) {
                activate = true;
                msg_on = rdata.msg_on;
                break;
            }
            msg_off = rdata.msg_off;
        }
        // AND conditions: if any OR condition is false then this is false
        if( !activate ) {
            break;
        }
    }

    if( activate && !char_self.has_active_mutation( mut ) ) {
        char_self.activate_mutation( mut );
        if( !msg_on.first.empty() ) {
            char_self.add_msg_if_player( msg_on.second, msg_on.first );
        }
    } else if( !activate && char_self.has_active_mutation( mut ) ) {
        char_self.deactivate_mutation( mut );
        if( !msg_off.first.empty() ) {
            char_self.add_msg_if_player( msg_off.second, msg_off.first );
        }
    }
}

bool reflex_activation_data::is_trigger_true( Character &guy ) const
{
    dialogue d( talker::create( guy ), nullptr );
    return trigger( d );
}

bool mutation_branch::conflicts_with_item( const item &it ) const
{
    if( allow_soft_gear && ccb::domains::items::is_soft( it ) ) {
        return false;
    }

    for( const flag_id &allowed : allowed_items ) {
        if( it.has_flag( allowed ) ) {
            return false;
        }
    }

    for( const bodypart_str_id &bp : restricts_gear ) {
        if( ccb::domains::items::covers( it,  bp.id() ) &&
            ( ccb::domains::items::is_bp_rigid( it,  bp.id() ) || !allow_soft_gear ) ) {
            return true;
        }
    }

    for( const sub_bodypart_str_id &bp : restricts_gear_subparts ) {
        if( ccb::domains::items::covers( it,  bp.id() ) &&
            ( ccb::domains::items::is_bp_rigid( it,  bp.id() ) || !allow_soft_gear ) ) {
            return true;
        }
    }

    return false;
}

bool mutation_branch::conflicts_with_item_rigid( const item &it ) const
{
    for( const bodypart_str_id &bp : remove_rigid ) {
        if( ccb::domains::items::covers( it,  bp.id() ) &&
            ccb::domains::items::is_bp_rigid( it,  bp.id() ) ) {
            return true;
        }
    }

    for( const sub_bodypart_str_id &bp : remove_rigid_subparts ) {
        if( ccb::domains::items::covers( it,  bp.id() ) &&
            ccb::domains::items::is_bp_rigid( it,  bp.id() ) ) {
            return true;
        }
    }

    // check integrated armor against the character's worn armor directly in case it wasn't specified in JSON
    // this also seems to check the armor against itself, logic should be skipped by the integrated check
    for( const itype_id &integrated : integrated_armor ) {
        if( it.has_flag( json_flag_INTEGRATED ) ) {
            // skip other integrated armor, that should be handled with other rules
            continue;
        }

        item tmparmor = item( integrated );
        for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( tmparmor ) ) {
            if( ccb::domains::items::is_bp_rigid( tmparmor,  sbp ) && ccb::domains::items::covers( it,  sbp ) &&
                ccb::domains::items::is_bp_rigid( it,  sbp ) ) {
                return true;
            }
        }
    }

    return false;
}

const resistances &mutation_branch::damage_resistance( const bodypart_id &bp ) const
{
    const auto iter = armor.find( bp.id() );
    if( iter == armor.end() ) {
        static const resistances nulres;
        return nulres;
    }

    return iter->second;
}

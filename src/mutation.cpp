#include "mutation.h"

#include <bodypart.h>
#include <calendar.h>
#include <damage.h>
#include <translation.h>
#include <type_id.h>
#include <value_ptr.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>

#include "activity_actor_definitions.h"
#include "avatar_action.h"
#include "bionics.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "debug.h"
#include "dialogue.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field_type.h"
#include "item.h"
#include "itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "lua_platform_hooks.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "relic.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "subbodypart.h"
#include "talker.h"
#include "text_snippets.h"
#include "translations.h"
#include "weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

static const efftype_id effect_mutation_internal_damage( "mutation_internal_damage" );

static const flag_id json_flag_CANT_HEAL_EVERYONE( "CANT_HEAL_EVERYONE" );
static const flag_id json_flag_INTEGRATED( "INTEGRATED" );
static const flag_id json_flag_OVERSIZE( "OVERSIZE" );
static const flag_id json_flag_UNRESTRICTED( "UNRESTRICTED" );

static const itype_id itype_fake_burrowing( "fake_burrowing" );

static const json_character_flag json_flag_CHLOROMORPH( "CHLOROMORPH" );
static const json_character_flag json_flag_HUGE( "HUGE" );
static const json_character_flag json_flag_LARGE( "LARGE" );
static const json_character_flag json_flag_ROBUST_GENETIC( "ROBUST_GENETIC" );
static const json_character_flag json_flag_ROOTS2( "ROOTS2" );
static const json_character_flag json_flag_ROOTS3( "ROOTS3" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_HUGE( "SHAPESHIFT_SIZE_HUGE" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_LARGE( "SHAPESHIFT_SIZE_LARGE" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_SMALL( "SHAPESHIFT_SIZE_SMALL" );
static const json_character_flag json_flag_SHAPESHIFT_SIZE_TINY( "SHAPESHIFT_SIZE_TINY" );
static const json_character_flag json_flag_SMALL( "SMALL" );
static const json_character_flag json_flag_TEMPORARY_SHAPESHIFT( "TEMPORARY_SHAPESHIFT" );
static const json_character_flag json_flag_TINY( "TINY" );
static const json_character_flag json_flag_TREE_COMMUNION_PLUS( "TREE_COMMUNION_PLUS" );

static const move_mode_id move_mode_prone( "prone" );

static const mtype_id mon_player_blob( "mon_player_blob" );

static const mutation_category_id mutation_category_ANY( "ANY" );

static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_ARVORE_FOREST_MAPPING( "ARVORE_FOREST_MAPPING" );
static const trait_id trait_BURROW( "BURROW" );
static const trait_id trait_BURROWLARGE( "BURROWLARGE" );
static const trait_id trait_CHAOTIC( "CHAOTIC" );
static const trait_id trait_CHAOTIC_BAD( "CHAOTIC_BAD" );
static const trait_id trait_ECHOLOCATION( "ECHOLOCATION" );
static const trait_id trait_GASTROPOD_EXTREMITY2( "GASTROPOD_EXTREMITY2" );
static const trait_id trait_GASTROPOD_EXTREMITY3( "GASTROPOD_EXTREMITY3" );
static const trait_id trait_GLASSJAW( "GLASSJAW" );
static const trait_id trait_LONG_TONGUE2( "LONG_TONGUE2" );
static const trait_id trait_M_BLOOM( "M_BLOOM" );
static const trait_id trait_M_FERTILE( "M_FERTILE" );
static const trait_id trait_M_PROVENANCE( "M_PROVENANCE" );
static const trait_id trait_NAUSEA( "NAUSEA" );
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );
static const trait_id trait_SNAIL_TRAIL( "SNAIL_TRAIL" );
static const trait_id trait_TREE_COMMUNION( "TREE_COMMUNION" );
static const trait_id trait_VOMITOUS( "VOMITOUS" );
static const trait_id trait_WEB_WEAVER( "WEB_WEAVER" );

static const std::string trait_type_eye_color( "eye_color" );
static const std::string trait_type_facial_hair( "facial_hair" );
static const std::string trait_type_hair_style( "hair_style" );
static const std::string trait_type_skin_tone( "skin_tone" );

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

bool Character::has_permanent_trait( const trait_id &b ) const
{
    return body_state_.my_mutations.count( b );
}

bool ccb::domains::character::has_trait_variant( const Character &char_self,  const trait_and_var &test )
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

bool ccb::domains::character::has_trait_flag( const Character &char_self,  const json_character_flag &b )
{
    auto iter = char_self.body_state().trait_flag_cache.find( b );
    if( iter != char_self.body_state().trait_flag_cache.end() ) {
        return iter->second;
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const mutation_branch &mut_data = mut.obj();
        if( mut_data.flags.count( b ) > 0 ) {
            char_self.body_state().trait_flag_cache[b] = true;
            return true;
        } else if( mut_data.activated ) {
            if( ( mut_data.active_flags.count( b ) > 0 && char_self.has_active_mutation( mut ) ) ||
                ( mut_data.inactive_flags.count( b ) > 0 && !char_self.has_active_mutation( mut ) ) ) {
                char_self.body_state().trait_flag_cache[b] = true;
                return true;
            }
        }
    }

    char_self.body_state().trait_flag_cache[b] = false;
    return false;
}

int ccb::domains::character::count_trait_flag( const Character &char_self,  const json_character_flag &b )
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

int ccb::domains::character::get_instability_per_category( const Character &char_self,  const mutation_category_id &categ )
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
    mut_count = char_self.enchantment_cache->modify_value( enchant_vals::mod::MUT_INSTABILITY_MOD, mut_count );
    mut_count = std::max( mut_count, 0 );
    return mut_count;
}

int Character::get_total_in_category( const mutation_category_id &categ,
                                      enum mut_count_type count_type ) const
{
    std::vector<trait_id> list = ccb::domains::character::get_in_category( *this,  categ, count_type );
    return list.size();

}

int Character::get_total_in_category_char_has( const mutation_category_id &categ,
        enum mut_count_type count_type ) const
{
    int mut_count = 0;
    std::vector<trait_id> list = ccb::domains::character::get_in_category( *this,  categ, count_type );
    for( const trait_id mut : list ) {
        if( has_permanent_trait( mut ) ) {
            mut_count++;
        }
    }
    return mut_count;
}

std::vector<trait_id> ccb::domains::character::get_in_category( const Character & /*char_self*/, const mutation_category_id &categ,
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

void ccb::domains::character::set_mutation_unsafe( Character &char_self,  const trait_id &trait, const mutation_variant *variant )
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

void ccb::domains::character::set_mutations( Character &char_self,  const std::vector<trait_id> &traits )
{
    for( const trait_id &trait : traits ) {
        ccb::domains::character::set_mutation_unsafe( char_self,  trait );
    }
}

void Character::set_mutation( const trait_id &trait, const mutation_variant *variant )
{
    ccb::domains::character::set_mutation_unsafe( *this,  trait, variant );
}

void Character::set_mut_variant( const trait_id &trait, const mutation_variant *variant )
{
    auto mutit = body_state_.cached_mutations.find( trait );
    if( mutit != body_state_.cached_mutations.end() ) {
        mutit->second.variant = variant;
        if( body_state_.my_mutations.count( trait ) ) {
            body_state_.my_mutations[trait].variant = variant;
        }
        body_state_.trait_flag_cache.clear();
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
    auto exists = find( body_state_.old_mutation_cache->mutations.begin(), body_state_.old_mutation_cache->mutations.end(),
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

void ccb::domains::character::switch_mutations( Character &char_self,  const trait_id &switched, const trait_id &target,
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

bool Character::can_power_mutation( const trait_id &mut ) const
{
    bool hunger = mut->hunger && get_kcal_percent() < 0.5f;
    bool thirst = mut->thirst && get_thirst() >= 260;
    bool sleepiness = mut->sleepiness && get_sleepiness() >= sleepiness_levels::EXHAUSTED;
    bool mana = mut->mana && progression_.magic->available_mana() <= mut->cost;
    bool stamina = mut->stamina && get_stamina() <= mut->cost;

    return !hunger && !sleepiness && !thirst && !mana && !stamina;
}

void ccb::domains::character::mutation_reflex_trigger( Character &char_self,  const trait_id &mut )
{
    if( mut->trigger_list.empty() || !char_self.can_power_mutation( mut ) ) {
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
        if( ccb::domains::items::covers( it,  bp.id() ) && ( ccb::domains::items::is_bp_rigid( it,  bp.id() ) || !allow_soft_gear ) ) {
            return true;
        }
    }

    for( const sub_bodypart_str_id &bp : restricts_gear_subparts ) {
        if( ccb::domains::items::covers( it,  bp.id() ) && ( ccb::domains::items::is_bp_rigid( it,  bp.id() ) || !allow_soft_gear ) ) {
            return true;
        }
    }

    return false;
}

bool mutation_branch::conflicts_with_item_rigid( const item &it ) const
{
    for( const bodypart_str_id &bp : remove_rigid ) {
        if( ccb::domains::items::covers( it,  bp.id() ) && ccb::domains::items::is_bp_rigid( it,  bp.id() ) ) {
            return true;
        }
    }

    for( const sub_bodypart_str_id &bp : remove_rigid_subparts ) {
        if( ccb::domains::items::covers( it,  bp.id() ) && ccb::domains::items::is_bp_rigid( it,  bp.id() ) ) {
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
            if( ccb::domains::items::is_bp_rigid( tmparmor,  sbp ) && ccb::domains::items::covers( it,  sbp ) && ccb::domains::items::is_bp_rigid( it,  sbp ) ) {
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

void ccb::domains::character::recalculate_size( Character &char_self )
{
    if( char_self.has_flag( json_flag_TEMPORARY_SHAPESHIFT ) ) {
        if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_TINY ) ) {
            char_self.body_state().size_class = creature_size::tiny;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_SMALL ) ) {
            char_self.body_state().size_class = creature_size::small;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_LARGE ) ) {
            char_self.body_state().size_class = creature_size::large;
        } else if( char_self.has_flag( json_flag_SHAPESHIFT_SIZE_HUGE ) ) {
            char_self.body_state().size_class = creature_size::huge;
        } else {
            char_self.body_state().size_class = creature_size::medium;
        }
    } else {
        if( char_self.has_flag( json_flag_TINY ) ) {
            char_self.body_state().size_class = creature_size::tiny;
        } else if( char_self.has_flag( json_flag_SMALL ) ) {
            char_self.body_state().size_class = creature_size::small;
        } else if( char_self.has_flag( json_flag_LARGE ) ) {
            char_self.body_state().size_class = creature_size::large;
        } else if( char_self.has_flag( json_flag_HUGE ) ) {
            char_self.body_state().size_class = creature_size::huge;
        } else {
            char_self.body_state().size_class = creature_size::medium;
        }
    }
    char_self.mind().path_settings->size = char_self.body_state().size_class;
}

void ccb::domains::character::mutation_effect( Character &char_self,  const trait_id &mut, const bool worn_destroyed_override )
{
    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.active_map()
                      : nullptr;

    if( mut.obj().vanity ) {
        return;
    }

    if( mut == trait_ACIDBLOOD ) {
        char_self.body_state().my_blood_type = blood_type::blood_acid;
    }

    if( mut == trait_GLASSJAW ) {
        ccb::domains::character::recalc_hp( char_self );
    }
    char_self.body_state().trait_flag_cache.clear();
    ccb::domains::character::recalculate_size( char_self );

    const mutation_branch &branch = mut.obj();

    for( const itype_id &armor : branch.integrated_armor ) {
        if( char_self.is_wearing( armor ) ) {
            continue;
        }
        item tmparmor( armor );
        char_self.wear_item( tmparmor, false, true, true, true );
    }

    ccb::domains::character::remove_worn_items_with( char_self,  [&]( item & armor ) {
        // Check for exceptions first
        if( armor.has_flag( json_flag_OVERSIZE ) ) {
            return false;
        }
        if( armor.has_flag( json_flag_INTEGRATED ) ) {
            return false;
        }
        if( armor.has_flag( json_flag_UNRESTRICTED ) ) {
            return false;
        }
        // initial check for rigid items to pull off, doesn't matter what else the item has you can only wear one rigid item
        if( branch.conflicts_with_item_rigid( armor ) ) {
            char_self.add_msg_player_or_npc( m_bad,
                                   _( "Your %s is pushed off!" ),
                                   _( "<npcname>'s %s is pushed off!" ),
                                   armor.tname() );
            if( here != nullptr ) {
                here->add_item_or_charges( char_self.pos_bub(), armor );
            }
            return true;
        }
        if( !branch.conflicts_with_item( armor ) ) {
            return false;
        }
        // if an item gives an enchantment it shouldn't break or be shoved off
        for( const enchant_cache &ench : ccb::domains::items::get_proc_enchantments( armor ) ) {
            for( const trait_id &inner_mut : ench.get_mutations() ) {
                if( mut == inner_mut ) {
                    return false;
                }
            }
        }
        if( armor.type->relic_data ) {
            for( const enchantment &ench : armor.type->relic_data->get_defined_enchantments() ) {
                for( const trait_id &inner_mut : ench.get_mutations() ) {
                    if( mut == inner_mut ) {
                        return false;
                    }
                }
            }
        }
        if( !worn_destroyed_override && branch.destroys_gear ) {
            char_self.add_msg_player_or_npc( m_bad,
                                   _( "Your %s is destroyed!" ),
                                   _( "<npcname>'s %s is destroyed!" ),
                                   armor.tname() );
            if( here != nullptr ) {
                ccb::domains::items::spill_contents( armor, here, char_self.pos_bub() );
            }
        } else {
            char_self.add_msg_player_or_npc( m_bad,
                                   _( "Your %s is pushed off!" ),
                                   _( "<npcname>'s %s is pushed off!" ),
                                   armor.tname() );
            if( here != nullptr ) {
                here->add_item_or_charges( char_self.pos_bub(), armor );
            }
        }
        return true;
    } );

    for( const std::pair<const mtype_id, int> &moncam : branch.moncams ) {
        ccb::domains::character::add_moncam( char_self,  moncam );
    }

    if( branch.starts_active ) {
        char_self.body_state().cached_mutations[mut].powered = true;
        if( char_self.body_state().my_mutations.count( mut ) ) {
            char_self.body_state().my_mutations[mut].powered = true;
        }
    }
    ccb::domains::character::on_mutation_gain( char_self,  mut );
}

void ccb::domains::character::mutation_loss_effect( Character &char_self,  const trait_id &mut )
{
    if( mut.obj().vanity ) {
        return;
    }

    // give the player a random new blood type, regardless of what it was before
    if( mut == trait_ACIDBLOOD ) {
        ccb::domains::character::randomize_blood( char_self );
    }

    if( mut == trait_GLASSJAW ) {
        ccb::domains::character::recalc_hp( char_self );
    }
    char_self.body_state().trait_flag_cache.clear();
    ccb::domains::character::recalculate_size( char_self );

    const mutation_branch &branch = mut.obj();

    for( const itype_id &popped_armor : branch.integrated_armor ) {
        ccb::domains::character::remove_worn_items_with( char_self,  [&]( item & armor ) {
            return armor.typeId() == popped_armor;
        } );
    }

    if( !branch.enchantments.empty() ) {
        char_self.recalculate_bodyparts();
    }

    for( const std::pair<const mtype_id, int> &moncam : branch.moncams ) {
        ccb::domains::character::remove_moncam( char_self,  moncam.first );
    }

    ccb::domains::character::on_mutation_loss( char_self,  mut );
}

bool Character::has_active_mutation( const trait_id &b ) const
{
    const auto iter = body_state_.cached_mutations.find( b );
    return iter != body_state_.cached_mutations.end() && iter->second.powered;
}

time_duration Character::get_cost_timer( const trait_id &mut ) const
{
    const auto iter = body_state_.cached_mutations.find( mut );
    const std::vector<trait_id> &all_mut = ccb::domains::character::get_functioning_mutations( *this );
    const auto all_iter = std::find( all_mut.begin(), all_mut.end(), mut );
    if( iter != body_state_.cached_mutations.end() ) {
        return iter->second.charge;
    } else if( all_iter == all_mut.end() ) {
        // dont have the mutation personally and can't find it in enchantments (this shouldn't happen)
        debugmsg( "Tried to get cost timer of %s but doesn't have this mutation.", mut.c_str() );
    }
    // if we have the mutation from an item or something non character skip the warning and just process every turn
    return 0_turns;
}

void ccb::domains::character::set_cost_timer( Character &char_self,  const trait_id &mut, time_duration set )
{
    const auto iter = char_self.body_state().cached_mutations.find( mut );
    const std::vector<trait_id> &all_mut = ccb::domains::character::get_functioning_mutations( char_self );
    const auto all_iter = std::find( all_mut.begin(), all_mut.end(), mut );
    if( iter != char_self.body_state().cached_mutations.end() ) {
        iter->second.charge = set;
        char_self.body_state().trait_flag_cache.clear();
    } else if( all_iter == all_mut.end() ) {
        // don't have the mutation and don't have it from an item
        debugmsg( "Tried to set cost timer of %s but doesn't have this mutation.", mut.c_str() );
    }
}

void ccb::domains::character::mod_cost_timer( Character &char_self,  const trait_id &mut, time_duration mod )
{
    ccb::domains::character::set_cost_timer( char_self,  mut, char_self.get_cost_timer( mut ) + mod );
}

bool ccb::domains::character::is_category_allowed( const Character &char_self,  const std::vector<mutation_category_id> &category )
{
    bool allowed = false;
    bool restricted = false;
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        if( !mut.obj().allowed_category.empty() ) {
            restricted = true;
        }
        for( const mutation_category_id &Mu_cat : category ) {
            if( mut.obj().allowed_category.count( Mu_cat ) ) {
                allowed = true;
                break;
            }
        }

    }
    if( !restricted ) {
        allowed = true;
    }
    return allowed;

}

bool ccb::domains::character::is_category_allowed( const Character &char_self,  const mutation_category_id &category )
{
    bool allowed = false;
    bool restricted = false;
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        for( const mutation_category_id &Ch_cat : mut.obj().allowed_category ) {
            restricted = true;
            if( Ch_cat == category ) {
                allowed = true;
            }
        }
    }
    if( !restricted ) {
        allowed = true;
    }
    return allowed;
}

bool ccb::domains::character::can_use_heal_item( const Character &char_self,  const item &med )
{
    const itype_id heal_id = med.typeId();

    bool can_use = false;
    bool got_restriction = false;

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( !mut.obj().can_only_heal_with.empty() ) {
            got_restriction = true;
        }
        if( mut.obj().can_only_heal_with.count( heal_id ) ) {
            can_use = true;
            break;
        }
    }
    if( !got_restriction ) {
        can_use = !med.has_flag( json_flag_CANT_HEAL_EVERYONE );
    }

    if( !can_use ) {
        for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
            if( mut.obj().can_heal_with.count( heal_id ) ) {
                can_use = true;
                break;
            }
        }
    }

    return can_use;
}

bool ccb::domains::character::can_install_cbm_on_bp( const Character &char_self,  const std::vector<bodypart_id> &bps )
{
    bool can_install = true;
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        for( const bodypart_id &bp : bps ) {
            if( mut.obj().no_cbm_on_bp.count( bp.id() ) ) {
                can_install = false;
                break;
            }
        }
    }
    return can_install;
}

void Character::activate_mutation( const trait_id &mut )
{
    ccb::domains::character::activate_cached_mutation( *this,  mut );
    if( body_state_.my_mutations.count( mut ) ) {
        body_state_.my_mutations[mut] = body_state_.cached_mutations[mut];
    }
}

namespace {

void activate_tree_communion_mutation( Character &char_self, map &here,
                                       Character::trait_data &tdata )
{
    tdata.powered = false;
    if( char_self.world() == nullptr || char_self.world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *char_self.world()->overmaps();
    if( !omb.ter( char_self.pos_abs_omt() ).obj().is_wooded() ) {
        char_self.add_msg_if_player( m_info, _( "You can only do that in a wooded area." ) );
        return;
    }        // Check for adjacent trees.
    bool adjacent_tree = false;
    for( const tripoint_bub_ms &p2 : here.points_in_radius( char_self.pos_bub(), 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_TREE, p2 ) ) {
            adjacent_tree = true;
        }
    }

    if( !adjacent_tree ) {
        char_self.add_msg_if_player( m_info, _( "You can only do that next to a tree." ) );
        return;
    }

    if( char_self.has_flag( json_flag_TREE_COMMUNION_PLUS ) ) {
        char_self.add_msg_if_player( _( "You close your eyes and reach out to the spirits of the forest." ) );
    } else if( char_self.has_flag( json_flag_ROOTS2 ) || char_self.has_flag( json_flag_ROOTS3 ) ||
               char_self.has_flag( json_flag_CHLOROMORPH ) ) {
        char_self.add_msg_if_player( _( "You reach out to the trees with your roots." ) );
    } else {
        char_self.set_movement_mode( move_mode_prone );
        char_self.add_msg_if_player(
            _( "You lay next to the trees letting your hair roots tangle with the trees." ) );
    }

    time_duration startup_time;
    if( char_self.has_flag( json_flag_TREE_COMMUNION_PLUS ) ) {
        startup_time = ccb::sim::random::range( char_self.world(),  10_minutes, 20_minutes );
    } else if( char_self.has_flag( json_flag_ROOTS2 ) || char_self.has_flag( json_flag_ROOTS3 ) ||
               char_self.has_flag( json_flag_CHLOROMORPH ) ) {
        startup_time = ( char_self.has_flag( json_flag_ROOTS3 ) ||
                         char_self.has_flag( json_flag_CHLOROMORPH ) ) ? ccb::sim::random::range( char_self.world(),
                                 15_minutes,
                                 30_minutes ) : ccb::sim::random::range( char_self.world(),  60_minutes, 90_minutes );
    } else {
        startup_time = ccb::sim::random::range( char_self.world(),  120_minutes, 180_minutes );
    }
    char_self.assign_activity( tree_communion_activity_actor( to_turns<int>( startup_time ) ) );
}

void trigger_activated_mutation_effect( Character &char_self, map *here, const trait_id &mut,
                                        const mutation_branch &mdata, Character::trait_data &tdata )
{
    if( mut == trait_WEB_WEAVER ) {
        if( here != nullptr ) {
            here->add_field( char_self.pos_bub(), fd_web, 1 );
        }
        char_self.add_msg_if_player( _( "You start spinning web with your spinnerets!" ) );
    } else if( mut == trait_LONG_TONGUE2 ||
               mut == trait_GASTROPOD_EXTREMITY2 ||
               mut == trait_GASTROPOD_EXTREMITY3 ) {
        tdata.powered = false;
        char_self.assign_activity( pull_creature_activity_actor( 1_seconds, mut ) );
    } else if( mut == trait_SNAIL_TRAIL ) {
        if( here != nullptr ) {
            here->add_field( char_self.pos_bub(), fd_sludge, 1 );
        }
        char_self.add_msg_if_player( _( "You start leaving a trail of sludge as you go." ) );
    } else if( mut == trait_BURROW || mut == trait_BURROWLARGE ) {
        tdata.powered = false;
        item burrowing_item( itype_fake_burrowing );
        char_self.invoke_item( &burrowing_item );
        // handled when the activity finishes
    } else if( mut == trait_SLIMESPAWNER ) {
        monster *const slime = char_self.world() != nullptr
                               ? ccb::domains::game::place_critter_around( *char_self.world(), mon_player_blob,
                                       char_self.pos_bub(), 1 )
                               : nullptr;
        if( !slime ) {
            // Oops, no room to divide!
            char_self.add_msg_if_player( m_bad, _( "You focus, but are too hemmed in to birth a new slime microbian!" ) );
            tdata.powered = false;
            return;
        }
        char_self.add_msg_if_player( m_good,
                           _( "You focus, and with a pleasant splitting feeling, birth a new slime microbian!" ) );
        slime->friendly = -1;
        char_self.add_msg_if_player( m_good, SNIPPET.random_from_category( "slime_generate",
                                     char_self.world() ).value_or(
                                         translation() ).translated() );
        tdata.powered = false;
    } else if( mut == trait_NAUSEA || mut == trait_VOMITOUS ) {
        char_self.vomit();
        tdata.powered = false;
    } else if( mut == trait_M_FERTILE ) {
        ccb::domains::character::spores( char_self );
        tdata.powered = false;
    } else if( mut == trait_M_BLOOM ) {
        ccb::domains::character::blossoms( char_self );
        tdata.powered = false;
    } else if( mut == trait_M_PROVENANCE ) {
        ccb::domains::character::spores( char_self ); // double trouble!
        ccb::domains::character::blossoms( char_self );
        tdata.powered = false;
    } else if( mut == trait_ECHOLOCATION ) {
        ccb::domains::character::echo_pulse( char_self );
        char_self.deactivate_mutation( mut );
    } else if( mut == trait_TREE_COMMUNION || mut == trait_ARVORE_FOREST_MAPPING ) {
        if( here != nullptr ) {
            activate_tree_communion_mutation( char_self, *here, tdata );
        }
    } else if( !mdata.spawn_item.is_empty() ) {
        item tmpitem( mdata.spawn_item );
        char_self.i_add_or_drop( tmpitem );
        char_self.add_msg_if_player( mdata.spawn_item_message() );
        tdata.powered = false;
    } else if( !mdata.ranged_mutation.is_empty() ) {
        char_self.add_msg_if_player( mdata.ranged_mutation_message() );
        avatar_action::fire_ranged_mutation( char_self, item( mdata.ranged_mutation ) );
        tdata.powered = false;
    }
}

} // namespace

void ccb::domains::character::activate_cached_mutation( Character &char_self,  const trait_id &mut )
{
    const mutation_branch &mdata = mut.obj();
    Character::trait_data &initial = char_self.body_state().cached_mutations[mut];
    int cost = mdata.cost;
    // You can take yourself halfway to Near Death levels of hunger/thirst.
    // Sleepiness can go to Exhausted.
    if( !char_self.can_power_mutation( mut ) ) {
        // Insufficient Foo to *maintain* operation is handled in player::suffer
        char_self.add_msg_if_player( m_warning, _( "You feel like using your %s would kill you!" ),
                           char_self.mutation_name( mut ) );
        return;
    }

    char_self.body_state().trait_flag_cache.clear();
    if( initial.powered && initial.charge > 0_turns ) {
        // Already-on units just lose a bit of charge
        initial.charge -= 1_turns;
    } else {
        // Not-on units, or those with zero charge, have to pay the power cost
        if( mdata.cooldown > 0_turns ) {
            initial.charge = mdata.cooldown - 1_turns;
        }
        if( mdata.hunger ) {
            // burn some energy
            char_self.mod_stored_kcal( -cost );
        }
        if( mdata.thirst ) {
            char_self.mod_thirst( cost );
        }
        if( mdata.sleepiness ) {
            char_self.mod_sleepiness( cost );
        }
        if( mdata.mana ) {
            char_self.progression().magic->mod_mana( char_self, -cost );
        }
        if( mdata.stamina ) {
            char_self.mod_stamina( -cost );
        }
        initial.powered = true;
        ccb::domains::character::recalc_sight_limits( char_self );
    }

    if( !mut->enchantments.empty() ) {
        char_self.recalculate_enchantment_cache();
    }

    if( mdata.platform_on_activate ) {
        mdata.platform_on_activate( char_self, mut );
        const auto current = char_self.body_state().cached_mutations.find( mut );
        if( current == char_self.body_state().cached_mutations.end() ) {
            return;
        }
        current->second.powered = mdata.activated_is_setup;
    }
    cata::lua_platform::dispatch_native_hook( "on_mutation_activated", {
        { "character", static_cast<const Character *>( (&char_self) ) },
        { "mutation", cata::lua_platform::native_callback_id{ "mutation", mut.str() } }
    } );
    const auto current = char_self.body_state().cached_mutations.find( mut );
    if( current == char_self.body_state().cached_mutations.end() ) {
        return;
    }
    Character::trait_data &tdata = current->second;

    if( mdata.transform ) {
        const cata::value_ptr<mut_transform> trans = mdata.transform;
        char_self.mod_moves( - trans->moves );
        ccb::domains::character::switch_mutations( char_self,  mut, trans->target, trans->active, trans->safe );

        if( !mdata.transform->msg_transform.empty() ) {
            char_self.add_msg_if_player( m_neutral, mdata.transform->msg_transform );
        }
        return;
    }

    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.active_map()
                      : nullptr;
    trigger_activated_mutation_effect( char_self, here, mut, mdata, tdata );
}

void Character::deactivate_mutation( const trait_id &mut )
{
    const bool was_powered = has_active_mutation( mut );
    body_state_.cached_mutations[mut].powered = false;
    body_state_.trait_flag_cache.clear();

    ccb::domains::character::recalc_sight_limits( *this );
    const mutation_branch &mdata = mut.obj();
    if( mdata.transform ) {
        const cata::value_ptr<mut_transform> trans = mdata.transform;
        mod_moves( -trans->moves );
        ccb::domains::character::switch_mutations( *this,  mut, trans->target, trans->active, trans->safe );
    }

    if( !mut->enchantments.empty() ) {
        recalculate_enchantment_cache();
    }

    if( mdata.platform_on_deactivate ) {
        mdata.platform_on_deactivate( *this, mut );
    }
    if( mdata.transform && !mdata.transform->msg_transform.empty() ) {
        add_msg_if_player( m_neutral, mdata.transform->msg_transform );
    }

    if( was_powered ) {
        cata::lua_platform::dispatch_native_hook( "on_mutation_deactivated", {
            { "character", static_cast<const Character *>( this ) },
            { "mutation", cata::lua_platform::native_callback_id{ "mutation", mut.str() } }
        } );
    }
}

trait_id ccb::domains::character::trait_by_invlet( const Character &char_self,  const int ch )
{
    for( const std::pair<const trait_id, Character::trait_data> &mut : char_self.body_state().cached_mutations ) {
        if( mut.second.key == ch ) {
            return mut.first;
        }
    }
    return trait_id::NULL_ID();
}

bool ccb::domains::character::mutation_ok( const Character &char_self,  const trait_id &mutation, bool allow_good, bool allow_bad,
                             bool allow_neutral,
                             const vitamin_id &mut_vit )
{
    if( mut_vit != vitamin_id::NULL_ID() && char_self.vitamin_get( mut_vit ) < mutation->vitamin_cost ) {
        // We don't have the required mutagen vitamins
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ) failed: not enough vitamins",
                       mutation.c_str() );
        return false;
    }
    return ccb::domains::character::mutation_ok( char_self,  mutation, allow_good, allow_bad, allow_neutral );
}

bool ccb::domains::character::mutation_ok( const Character &char_self,  const trait_id &mutation, bool allow_good, bool allow_bad,
                             bool allow_neutral )
{
    if( !ccb::domains::character::is_category_allowed( char_self,  mutation->category ) ) {
        return false;
    }
    if( mutation_branch::trait_is_blacklisted( mutation ) ) {
        return false;
    }
    if( char_self.has_permanent_trait( mutation ) || ccb::domains::character::has_child_flag( char_self,  mutation ) ) {
        // We already have this mutation or something that replaces it.
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, trait or child already present",
                       mutation.c_str() );
        return false;
    }

    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( mid == mutation ) {
                add_msg_debug( debugmode::DF_MUTATION,
                               "mutation_ok( %s ): failed, bionic conflict (canceled mutation on %s)", mutation.c_str(),
                               bid.c_str() );
                return false;
            }
        }
    }

    const mutation_branch &mdata = mutation.obj();
    if( !allow_good && mdata.points > 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): good mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    if( !allow_bad && mdata.points < 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, bad mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    if( !allow_neutral && mdata.points == 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutation_ok( %s ): failed, neutral mutations not allowed",
                       mutation.c_str() );
        return false;
    }

    return true;
}

bool ccb::domains::character::roll_bad_mutation( const Character &char_self,  const mutation_category_id &categ )
{
    // We will never have worse odds than this no matter our instability
    float MAX_BAD_CHANCE = 0.67;
    // or, if we have Robust, cap it lower.

    bool ret = false;

    // The following values are, respectively, the total number of non-bad traits in a category and
    int muts_max = char_self.get_total_in_category( categ, mut_count_type::POSITIVE );
    // how many good mutations we have in total. Mutations which don't belong to the tree we're mutating towards count double for this value. Starting traits don't count at all.
    int insta_actual = ccb::domains::character::get_instability_per_category( char_self,  categ );

    if( insta_actual == 0 ) {
        add_msg_debug( debugmode::DF_MUTATION, "No mutations yet, no bad mutations allowed" );
        return ret;
    } else {
        // When we have a total instability score equal to the number of non-bad mutations in the tree, our odds of good/bad are 50/50.
        float chance = 0.5 * static_cast<float>( insta_actual ) / static_cast<float>( muts_max );
        chance = std::min( chance, MAX_BAD_CHANCE );
        ret = rng_float( char_self.world(),  0, 1 ) < chance;
        add_msg_debug( debugmode::DF_MUTATION,
                       "%s is the instability category chosen, which has %d total good traits.  Adjusted instability score for the category is %d, giving a chance of bad mut of %.3f.",
                       categ.c_str(), muts_max, insta_actual, chance );
        return ret;
    }
}

namespace {

void collect_category_mutation_candidates( const Character &ch, const mutation_category_id &cat,
        const vitamin_id &mut_vit, const bool allow_good, const bool allow_bad,
        const bool allow_neutral, std::vector<trait_id> &valid, std::vector<trait_id> &dummies,
        std::vector<trait_id> &upgrades )
{
    // For each mutation in category...
    for( const trait_id &traits_iter : mutations_category[cat] ) {
        const trait_id &base_mutation = traits_iter;
        const mutation_branch &base_mdata = traits_iter.obj();

        // ...those we don't have are valid.
        if( base_mdata.valid && ccb::domains::character::is_category_allowed( ch, base_mdata.category ) &&
            !ch.has_permanent_trait( base_mutation ) && !base_mdata.dummy ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s added to valid trait list",
                           base_mdata.id.c_str() );
            valid.push_back( base_mdata.id );
        }

        // ...dummy traits are cached.
        if( base_mdata.dummy && ccb::domains::character::is_category_allowed( ch, base_mdata.category ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s added to dummy trait list",
                           base_mdata.id.c_str() );
            dummies.push_back( base_mdata.id );
        }

        // ...for those that we have...
        if( ch.has_permanent_trait( base_mutation ) ) {
            // ...consider the mutations that replace it.
            for( const trait_id &mutation : base_mdata.replacements ) {
                if( mutation->valid &&
                    ccb::domains::character::mutation_ok( ch, mutation, allow_good, allow_bad, allow_neutral, mut_vit ) &&
                    mutation_is_in_category( mutation, cat ) ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate: trait %s found, replacement trait %s pushed to upgrades list", base_mutation.c_str(),
                                   mutation.c_str() );
                    upgrades.push_back( mutation );
                }
            }

            // ...consider the mutations that add to it.
            for( const trait_id &mutation : base_mdata.additions ) {
                if( mutation->valid &&
                    ccb::domains::character::mutation_ok( ch, mutation, allow_good, allow_bad, allow_neutral, mut_vit ) &&
                    mutation_is_in_category( mutation, cat ) ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate: trait %s found, addition trait %s pushed to upgrades list",
                                   base_mutation.c_str(), mutation.c_str() );
                    upgrades.push_back( mutation );
                }
            }
        }
    }

    // Remove anything we already have, that we have a child of, that
    // goes against our intention of a good/bad mutation, or that we lack resources for
    for( size_t i = 0; i < valid.size(); i++ ) {
        if( ( !ccb::domains::character::mutation_ok( ch, valid[i], allow_good, allow_bad, allow_neutral, mut_vit ) ) ||
            ( !valid[i]->valid ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: trait %s removed from valid trait list",
                           ( valid.begin() + i )->c_str() );
            valid.erase( valid.begin() + i );
            i--;
        }
    }
}

bool try_mutate_upgrades_or_dummies( Character &ch, const mutation_category_id &cat,
                                     const bool use_vitamins, const bool select_mutation,
                                     const std::vector<trait_id> &valid,
                                     const std::vector<trait_id> &upgrades,
                                     std::vector<trait_id> &dummies )
{
    // Mutation selector
    if( select_mutation ) {
        // Aggregate all prospective traits
        std::vector<trait_id> prospective_traits;
        prospective_traits.insert( prospective_traits.end(), upgrades.begin(), upgrades.end() );
        prospective_traits.insert( prospective_traits.end(), valid.begin(), valid.end() );
        for( trait_id dummy_trait : dummies ) {
            // Only dummy traits with conflicts are considered
            if( ccb::domains::character::has_conflicting_trait( ch, dummy_trait ) ) {
                prospective_traits.push_back( dummy_trait );
            }
        }
        if( ccb::domains::character::mutation_selector( ch, prospective_traits, cat, use_vitamins ) ) {
            // Stop if mutation properly handled by mutation selector
            return true;
        }
    }

    // Prioritize upgrading existing mutations
    if( ccb::sim::random::chance( ch.world(),  2 ) ) {
        if( !upgrades.empty() ) {
            // (upgrade count) chances to pick an upgrade, 4 chances to pick something else.
            size_t roll = ccb::sim::random::range( ch.world(),  0, upgrades.size() + 4 );
            if( roll < upgrades.size() ) {
                // We got a valid upgrade index, so use it and return.
                add_msg_debug( debugmode::DF_MUTATION, "mutate: upgrade roll succeeded" );
                ch.mutate_towards( upgrades[roll], cat, nullptr, use_vitamins );
                return true;
            }
        }
    }

    // Attempt to mutate towards any dummy traits
    // We shuffle the list here, and try to find the first dummy trait that would be blocked by existing mutations
    // If we find one, we mutate towards it and stop there
    if( !dummies.empty() ) {
        std::shuffle( dummies.begin(), dummies.end(), ccb::sim::random::engine( ch.world() ) );
        for( trait_id &tid : dummies ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate: tried mutating dummy traits" );
            if( ccb::domains::character::has_conflicting_trait( ch, tid ) &&
                ch.mutate_towards( tid, cat, nullptr, use_vitamins ) ) {
                ch.add_msg_if_player( m_mixed, mutation_category_trait::get_category( cat ).mutagen_message() );
                return true;
            }
        }
    }

    return false;
}

void apply_threshold_substitute_chaos( Character &ch )
{
    int sub_count = ccb::domains::character::count_threshold_substitute_traits( ch );
    if( sub_count > 2 ) {
        int chance = sub_count - 2;
        if( !ch.has_trait( trait_CHAOTIC ) && !ch.has_trait( trait_CHAOTIC_BAD ) ) {
            if( ccb::sim::random::range( ch.world(),  1, 100 ) <= chance ) {
                ch.mutate_towards( trait_CHAOTIC );
                ch.add_msg_if_player( m_bad, _( "You will mutate uncontrollably from now on!" ) );
            } else if( ch.has_trait( trait_CHAOTIC ) && !ch.has_trait( trait_CHAOTIC_BAD ) ) {
                if( ccb::sim::random::range( ch.world(),  1, 100 ) <= chance ) {
                    ch.mutate_towards( trait_CHAOTIC_BAD );
                    ch.add_msg_if_player( m_bad, _( "Your genetics have become irreparably damaged!" ) );
                }
            }
        }
    }
}

} // namespace

void Character::mutate( const int &true_random_chance, bool use_vitamins )
{
    // Determine the highest mutation category
    mutation_category_id cat;
    weighted_int_list<mutation_category_id> cat_list =
        ccb::domains::character::get_vitamin_weighted_categories( *this );

    bool select_mutation = world() != nullptr && this == &world()->player() &&
                           ( options_manager::get_option<bool>( world()->options(), "SHOW_MUTATION_SELECTOR" ) ||
                             calculate_by_enchantment( 0, enchant_vals::mod::MUT_ADDITIONAL_OPTIONS ) >= 1 );

    bool allow_good = false;
    bool allow_bad = false;
    bool allow_neutral = true;
    bool try_opposite = true;

    if( select_mutation ) {
        // Mutation selector overrides good / bad mutation rolls
        allow_good = true;
        allow_bad = true;
        try_opposite = false;
    }

    add_msg_debug( debugmode::DF_MUTATION, "mutate: true_random_chance %d",
                   true_random_chance );

    if( true_random_chance > 0 && ccb::sim::random::chance( world(),  true_random_chance ) ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate: true_random roll succeeded",
                       true_random_chance );
        cat = mutation_category_ANY;
        allow_good = true; // because i'm WILD YEAH
        allow_bad = true;
        allow_neutral = true;
        try_opposite = false;
    } else if( cat_list.get_weight() > 0 ) {
        cat = *cat_list.pick( ccb::sim::random::bits( world() ) );
        cat_list.remove( cat );
        add_msg_debug( debugmode::DF_MUTATION, "Picked category %s", cat.c_str() );
        // Only decide if it's good or bad after we pick the category.
        if( ccb::domains::character::roll_bad_mutation( *this,  cat ) ) {
            // If we picked bad, mutation can be bad or neutral.
            allow_bad = true;
        } else {
            // Otherwise, can be good or neutral.
            allow_good = true;
        }
    } else {
        // This is fairly direct in explaining why it fails - hopefully it'll help folks to learn the system without needing to read docs
        add_msg_if_player( m_bad,
                           _( "Your body tries to mutate, but it lacks a primer to do so and only contorts for a moment." ) );
        return;
    }
    // Genetic Downwards Spiral has special logic that makes every possible mutation negative
    // Positive mutations can still be gained as prerequisites to a negative, but every targeted mutation will be a negative one
    if( has_trait( trait_CHAOTIC_BAD ) ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate: Genetic Downward Spiral found, all bad traits" );
        allow_good = false;
        allow_bad = true;
        allow_neutral = false;
        try_opposite = false;
    }

    std::vector<trait_id> valid; // Valid mutations
    std::vector<trait_id> dummies; // Dummy mutations

    do {
        // See if we should upgrade/extend an existing mutation...
        std::vector<trait_id> upgrades;

        // ... or remove one that is not in our highest category
        std::vector<trait_id> downgrades;

        const vitamin_id mut_vit = use_vitamins ? mutation_category_trait::get_category(
                                       cat ).vitamin : vitamin_id::NULL_ID();

        collect_category_mutation_candidates( *this, cat, mut_vit, allow_good, allow_bad, allow_neutral,
                                              valid, dummies, upgrades );

        if( try_mutate_upgrades_or_dummies( *this, cat, use_vitamins, select_mutation, valid, upgrades,
                                            dummies ) ) {
            return;
        }

        if( valid.empty() ) {
            if( try_opposite && cat_list.get_weight() == 0 ) {
                // Rebuild cat_list to try opposite in case good or bad mutation candidates are exhausted.
                try_opposite = false;
                allow_good = !allow_good;
                allow_bad = !allow_bad;
                cat_list = ccb::domains::character::get_vitamin_weighted_categories( *this );
            }
            if( cat_list.get_weight() > 0 ) {
                // try to pick again
                cat = *cat_list.pick( ccb::sim::random::bits( world() ) );
                add_msg_debug( debugmode::DF_MUTATION, "No valid traits in category found, new category %s",
                               cat.c_str() );
                cat_list.remove( cat );
            } else {
                // every option we have vitamins for is invalid
                add_msg_if_player( m_bad,
                                   _( "Your body tries to mutate, but it lacks a primer to do so and only contorts for a moment." ) );
                return;
            }
        } else {
            if( mut_vit != vitamin_id::NULL_ID() &&
                vitamin_get( mut_vit ) >= mutation_category_trait::get_category( cat ).threshold_min ) {
                ccb::domains::character::try_crossing_threshold( *this,  cat );
            }
            if( mutate_towards( valid, cat, 2, use_vitamins ) ) {
                add_msg_if_player( m_mixed, mutation_category_trait::get_category( cat ).mutagen_message() );
                apply_threshold_substitute_chaos( *this );
                return;
            }
        }
    } while( valid.empty() );
}

void Character::mutate( )
{
    mutate( 1, false );
}

void Character::mutate_category( const mutation_category_id &cat, const bool use_vitamins,
                                 const bool true_random )
{
    // Hacky ID comparison is better than separate hardcoded branch used before
    // TODO: Turn it into the null id
    if( cat == mutation_category_ANY ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate_category: random category" );
        mutate( 0, use_vitamins );
        return;
    }

    bool select_mutation = world() != nullptr && this == &world()->player() &&
                           ( options_manager::get_option<bool>( world()->options(), "SHOW_MUTATION_SELECTOR" ) ||
                             calculate_by_enchantment( 0, enchant_vals::mod::MUT_ADDITIONAL_OPTIONS ) >= 1 );

    bool allow_good = false;
    bool allow_bad = false;
    bool allow_neutral = true;

    if( select_mutation || true_random ) {
        // Mutation selector and true_random overrides good / bad mutation rolls
        allow_good = true;
        allow_bad = true;
    } else if( ccb::domains::character::roll_bad_mutation( *this,  cat ) ) {
        // If we picked bad, mutation can be bad or neutral
        allow_bad = true;
    } else {
        // Otherwise, can be good or neutral
        allow_good = true;
    }

    // Pull the category's list for valid mutations
    std::vector<trait_id> valid = mutations_category[cat];

    const vitamin_id mut_vit = use_vitamins ? mutation_category_trait::get_category(
                                   cat ).vitamin : vitamin_id::NULL_ID();

    // Remove anything we already have, that we have a child of, or that
    // goes against our intention of a good/bad mutation
    for( size_t i = 0; i < valid.size(); i++ ) {
        if( !ccb::domains::character::mutation_ok( *this,  valid[i], allow_good, allow_bad, allow_neutral, mut_vit ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_category: trait %s excluded from valid trait list",
                           ( valid.begin() + i )->c_str() );
            valid.erase( valid.begin() + i );
            i--;
        }
    }

    add_msg_debug( debugmode::DF_MUTATION, "mutate_category: mutate_towards category %s", cat.c_str() );
    if( select_mutation && ccb::domains::character::mutation_selector( *this,  valid, cat, use_vitamins ) ) {
        // Stop if mutation properly handled by mutation selector
        return;
    }
    mutate_towards( valid, cat, 2, use_vitamins );
}

void Character::mutate_category( const mutation_category_id &cat )
{
    mutate_category( cat, !mutation_category_trait::get_category( cat ).vitamin.is_null() );
}

namespace {

std::vector<trait_id> filter_selectable_mutations(
    const Character &char_self, const std::vector<trait_id> &prospective_traits )
{
    // Only allow traits with fulfilled prerequisites
    std::vector<trait_id> traits;
    for( trait_id trait : prospective_traits ) {
        const mutation_branch &mdata = trait.obj();

        // Check prereq 1
        std::vector<trait_id> prereqs1 = mdata.prereqs;
        bool c_has_prereq1 = prereqs1.empty() ? true : false;
        for( size_t i = 0; !c_has_prereq1 && i < prereqs1.size(); i++ ) {
            if( char_self.has_permanent_trait( prereqs1[i] ) ) {
                c_has_prereq1 = true;
            }
        }
        if( !c_has_prereq1 ) {
            continue;
        }

        // Check prereq 2
        std::vector<trait_id> prereqs2 = mdata.prereqs2;
        bool c_has_prereq2 = prereqs2.empty() ? true : false;
        for( size_t i = 0; !c_has_prereq2 && i < prereqs2.size(); i++ ) {
            if( char_self.has_permanent_trait( prereqs2[i] ) ) {
                c_has_prereq2 = true;
            }
        }
        if( !c_has_prereq2 ) {
            continue;
        }

        // Check threshold requirement
        std::vector<trait_id> threshreq = mdata.threshreq;
        bool c_has_threshreq = threshreq.empty() ? true : false;
        for( size_t i = 0; !c_has_threshreq && i < threshreq.size(); i++ ) {
            if( char_self.has_permanent_trait( threshreq[i] ) ) {
                c_has_threshreq = true;
            }
            if( !mdata.strict_threshreq ) {
                for( const trait_id &subst : threshreq[i]->threshold_substitutes ) {
                    if( char_self.has_permanent_trait( subst ) ) {
                        c_has_threshreq = true;
                    }
                }
            }
        }
        if( !c_has_threshreq ) {
            continue;
        }

        // Check bionic conflicts
        for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
            if( bid->mutation_conflicts.count( trait ) != 0 ) {
                continue;
            }
        }

        // std::find function returns false on duplicate entry
        if( std::find( traits.begin(), traits.end(), trait ) == traits.end() ) {
            traits.push_back( trait );
        }
    }
    return traits;
}

std::vector<trait_id> select_additional_mutation_window(
    Character &char_self, const mutation_category_id &cat,
    const std::vector<trait_id> &traits, const int additional_options )
{
    size_t primary_index = 0;
    // Logic REQUIRES that traits are sorted by points
    size_t end_index = traits.size() - 1;
    size_t negative_edge = end_index;
    size_t positive_edge = 0;
    for( size_t index = end_index + 1; index -- > 0 ; ) {
        if( traits[index].obj().points >= 0 ) {
            break;
        } else {
            negative_edge = index;
        }
    }
    for( size_t index = 0; index <= end_index; index++ ) {
        if( traits[index].obj().points <= 0 ) {
            break;
        } else {
            positive_edge = index;
        }
    }

    if( ccb::domains::character::roll_bad_mutation( char_self,  cat ) ) {
        if( positive_edge == end_index ) {
            primary_index = end_index;
        } else {
            // choose trait that is either neutral or negative
            primary_index = ccb::sim::random::range( char_self.world(),  positive_edge + 1, end_index );
        }
    } else {
        if( negative_edge == 0 ) {
            primary_index = 0;
        } else {
            // choose trait that is either positive or neutral
            primary_index = ccb::sim::random::range( char_self.world(),  0, negative_edge - 1 );
        }
    }
    size_t below_index = primary_index;
    size_t above_index = primary_index + 1;
    int added_traits = 0;
    std::vector<trait_id> selectable_traits = { traits[primary_index] };
    while( added_traits < additional_options ) {
        // Cannot check < 0 since size_t is unsigned.  Resolve by adding 1 to the stored value and making check off of that, and subtracting 1 when using it.
        if( below_index >= 1 && added_traits < additional_options ) {
            selectable_traits.insert( selectable_traits.begin(), traits[below_index - 1] );
            below_index--;
            added_traits++;
        }
        if( above_index <= end_index && added_traits < additional_options ) {
            selectable_traits.insert( selectable_traits.end(), traits[above_index] );
            above_index++;
            added_traits++;
        }
        if( below_index < 1 && above_index > end_index ) {
            break;
        }
    }
    return selectable_traits;
}

} // namespace

bool ccb::domains::character::mutation_selector( Character &char_self,  const std::vector<trait_id> &prospective_traits,
                                   const mutation_category_id &cat, const bool &use_vitamins )
{
    if( char_self.has_trait( trait_CHAOTIC ) || char_self.has_trait( trait_CHAOTIC_BAD ) ) {
        char_self.add_msg_if_player( m_bad,
                           _( "Your genetic degeneration prevents you from selecting a mutation directly!" ) );
        return false;
    }

    // Setup menu
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text =
        _( "As your body transforms, you realize that by asserting your willpower, you can guide these changes to an extent." );
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    auto make_entries = [&char_self, &menu_opts]( const std::vector<trait_id> &traits ) {
        const size_t iterations = traits.size();
        menu_opts.reserve( iterations );
        for( int i = 0; i < static_cast<int>( iterations ); ++i ) {
            const trait_id &trait = traits[i];
            const std::string &entry_name = char_self.mutation_name( trait );
            menu_opts.push_back( { i, trait.str(), entry_name, true, -1 } );
        }
    };

    std::vector<trait_id> traits = filter_selectable_mutations( char_self, prospective_traits );

    if( ccb::domains::character::can_cross_threshold( char_self,  cat ) ) {
        const mutation_category_trait &m_category = mutation_category_trait::get_category(
                cat );
        const trait_id &mutation_thresh = m_category.threshold_mut;
        traits.push_back( mutation_thresh );

    }

    // positive traits at start of list, negative traits at end.  Required for additional options if block.
    std::sort( traits.begin(), traits.end(), []( const trait_id a, const trait_id b ) {
        return a.obj().points > b.obj().points;
    } );

    int additional_options = char_self.calculate_by_enchantment( 0,
        enchant_vals::mod::MUT_ADDITIONAL_OPTIONS );
    int traits_size = traits.size();

    if( !options_manager::get_option<bool>( char_self.world() != nullptr ?
                                            char_self.world()->options() : nullptr,
                                            "SHOW_MUTATION_SELECTOR" ) && additional_options >= 1 &&
        additional_options < traits_size ) {
        traits = select_additional_mutation_window( char_self, cat, traits, additional_options );
    }

    make_entries( traits );

    // Display menu and handle selection
    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "mutation::mutate", cfg, menu_opts );
    if( ret >= 0 && static_cast<size_t>( ret ) < traits.size() ) {
        if( traits[ret]->threshold ) {
            ccb::domains::character::cross_threshold( char_self,  cat );
        } else {
            if( char_self.mutate_towards( traits[ret], cat, nullptr, use_vitamins ) ) {
                char_self.add_msg_if_player( m_mixed, mutation_category_trait::get_category( cat ).mutagen_message() );
            }
        }
        return true;
    }
    return false;
}

static std::vector<trait_id> get_all_mutation_prereqs( const trait_id &id )
{
    std::vector<trait_id> ret;
    ret.reserve( id->prereqs.size() + id->prereqs2.size() ); // Lower bound on size.
    for( const trait_id &it : id->prereqs ) {
        ret.push_back( it );
        std::vector<trait_id> these_prereqs = get_all_mutation_prereqs( it );
        ret.insert( ret.end(), these_prereqs.begin(), these_prereqs.end() );
    }
    for( const trait_id &it : id->prereqs2 ) {
        ret.push_back( it );
        std::vector<trait_id> these_prereqs = get_all_mutation_prereqs( it );
        ret.insert( ret.end(), these_prereqs.begin(), these_prereqs.end() );
    }
    return ret;
}

bool Character::mutate_towards( std::vector<trait_id> muts, const mutation_category_id &mut_cat,
                                int num_tries, bool use_vitamins, bool removed_base_trait )
{
    while( !muts.empty() && num_tries > 0 ) {
        int i = ccb::sim::random::range( world(),  0, muts.size() - 1 );
        add_msg_debug( debugmode::DF_MUTATION,
                       "mutate_towards: %d tries left, attempting to mutate towards valid trait %s, removed base trait %s",
                       num_tries,
                       muts[i].c_str(), removed_base_trait ? "true" : "false" );

        if( mutate_towards( muts[i], mut_cat, nullptr, use_vitamins, removed_base_trait ) ) {
            return true;
        }

        muts.erase( muts.begin() + i );
        --num_tries;
    }

    return false;
}

namespace {

enum class mutate_step_result {
    proceed,
    stop_true,
    stop_false
};

mutate_step_result prune_canceled_mutations_for_target(
    Character &ch, const trait_id &mut, const mutation_branch &mdata,
    const mutation_category_trait &category, std::vector<trait_id> &canceltrait,
    bool &removed_base_trait )
{
    std::vector<trait_id> cancel = mdata.cancels;
    std::vector<trait_id> same_type = get_mutations_in_types( mdata.types );
    std::vector<trait_id> all_prereqs = get_all_mutation_prereqs( mut );

    // Check mutations of the same type - except for the ones we might need for pre-reqs
    for( const auto &consider : same_type ) {
        if( std::find( all_prereqs.begin(), all_prereqs.end(), consider ) == all_prereqs.end() ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: same-typed trait %s added to cancel list",
                           consider.c_str() );
            cancel.push_back( consider );
        }
    }

    std::vector<trait_id> cancel_recheck = cancel;

    for( size_t i = 0; i < cancel.size(); i++ ) {
        if( !ch.has_permanent_trait( cancel[i] ) ) {
            cancel.erase( cancel.begin() + i );
            i--;
        } else if( !ch.purifiable( cancel[i] ) ) {
            //If we have the trait, but it's a base trait, don't allow it to be removed normally
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: cancelled trait %s is not purifiable, moving to canceltrait", cancel[i].c_str() );
            canceltrait.push_back( cancel[i] );
            cancel.erase( cancel.begin() + i );
            i--;
        } else if( ch.has_base_trait( cancel [i] ) &&
                   !ccb::sim::random::ratio( ch.world(),  category.base_removal_chance, 100 ) ) {
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: cancelled trait %s is a starting trait and category %s failed its %d%% removal roll, moving to canceltrait",
                           cancel[i].c_str(), category.id.c_str(), category.base_removal_chance );
            canceltrait.push_back( cancel[i] );
            cancel.erase( cancel.begin() + i );
            i--;
        }
    }

    for( size_t i = 0; i < cancel.size(); i++ ) {
        if( !cancel.empty() ) {
            trait_id removed = cancel[i];
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: attempting to remove canceled trait %s",
                           removed.c_str() );
            if( ch.has_base_trait( removed ) ) {
                add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: canceled trait %s is a base trait",
                               cancel[i].c_str() );
                // Need to pass this on, since we might end up gaining prerequisites that would not know about the removal otherwise
                removed_base_trait = true;
                ch.body_state().my_traits.erase( removed );
                ch.add_msg_if_player( _( "Something integral to you has changed.  Good riddance." ) );
            }
            ccb::domains::character::remove_mutation( ch, removed );
            cancel.erase( cancel.begin() + i );
            i--;
            //We intentionally don't cancel entire trees, we prune the current top
        }
    }

    //If we still have anything to cancel, we aren't done pruning, but should stop for now
    for( const trait_id &trait : cancel_recheck ) {
        if( ch.has_permanent_trait( trait ) ) {
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: bailed out on cancel_recheck because of trait %s still existing", trait.c_str() );
            return mutate_step_result::stop_true;
        }
    }

    for( auto &m : canceltrait ) {
        if( !ch.purifiable( m ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: canceltrait %s is not purifiable",
                           m.c_str() );
            // We can't cancel unpurifiable mutations
            return mutate_step_result::stop_false;
        }
    }

    return mutate_step_result::proceed;
}

mutate_step_result check_mutation_bionic_and_threshold_gates(
    Character &ch, const trait_id &mut, const mutation_branch &mdata,
    const mutation_category_id &mut_cat, const mutation_category_trait &category,
    const bool use_vitamins, const bool removed_base_trait )
{
    // Check for threshold mutation, if needed
    bool mut_is_threshold = mdata.threshold;
    bool c_has_threshreq = false;
    bool mut_is_profession = mdata.profession;
    std::vector<trait_id> threshreq = mdata.threshreq;

    // It shouldn't pick a Threshold anyway--they're supposed to be non-Valid
    // and aren't categorized. This can happen if someone makes a threshold mutation into a prerequisite.
    if( mut_is_threshold ) {
        add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: failed, rolled threshold trait %s",
                       mdata.id.c_str() );
        ch.add_msg_if_player( _( "You feel something straining deep inside you, yearning to be free…" ) );
        return mutate_step_result::stop_false;
    }
    if( mut_is_profession ) {
        // Profession picks fail silently
        return mutate_step_result::stop_false;
    }

    for( const bionic_id &bid : ccb::domains::character::get_bionics( ch ) ) {
        if( bid->mutation_conflicts.count( mut ) != 0 ) {
            return ccb::domains::character::handle_bio_mut_conflict( ch, bid, mut )
                   ? mutate_step_result::stop_true : mutate_step_result::stop_false;
        }
        // We shouldn't ever get here, because of mutation_ok
        for( const trait_id &mid : bid->canceled_mutations ) {
            if( mid == mut ) {
                add_msg_debug( debugmode::DF_MUTATION,
                               "mutate_towards: failed, bionic %s prevents mutation (canceled mutation)", bid.c_str() );
                ch.add_msg_if_player(
                    _( "Your churning flesh strains painfully against your %1$s for a moment, then the feeling fades." ),
                    bid->name );
                return mutate_step_result::stop_false;
            }
        }
    }

    for( size_t i = 0; !c_has_threshreq && i < threshreq.size(); i++ ) {
        if( ch.has_permanent_trait( threshreq[i] ) ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: necessary threshold %s found",
                           threshreq[i].c_str() );
            c_has_threshreq = true;
        }
        for( const trait_id &subst : threshreq[i]->threshold_substitutes ) {
            if( ch.has_permanent_trait( subst ) ) {
                add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: substitute threshold %s found",
                               subst.c_str() );
                if( mdata.strict_threshreq ) {
                    add_msg_debug( debugmode::DF_MUTATION,
                                   "mutate_towards: …but no threshold substitutions allowed for trait %s",
                                   subst.c_str(), mdata.name() );
                    continue;
                }
                c_has_threshreq = true;
            }
        }
    }

    // No crossing The Threshold by simply not having it
    if( !c_has_threshreq && !threshreq.empty() ) {
        ch.add_msg_if_player( _( "You feel something straining deep inside you, yearning to be free…" ) );
        return mutate_step_result::stop_false;
    }

    const vitamin_id mut_vit = mut_cat == mutation_category_ANY ||
                               !use_vitamins ? vitamin_id::NULL_ID() :
                               category.vitamin;

    if( mut_vit != vitamin_id::NULL_ID() ) {
        float vitamin_cost = mdata.vitamin_cost;
        if( removed_base_trait ) {
            vitamin_cost *= category.base_removal_cost_mul;
            add_msg_debug( debugmode::DF_MUTATION,
                           "mutate_towards: removed starting trait, vitamin cost multiplier of category %s %.1f",
                           mut_cat.c_str(), category.base_removal_cost_mul );
        }
        if( ch.vitamin_get( mut_vit ) >= vitamin_cost ) {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin %s level %d, vitamin cost %.1f",
                           mut_vit.c_str(), ch.vitamin_get( mut_vit ), vitamin_cost );
            ch.vitamin_mod( mut_vit, -vitamin_cost );
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin level %d", ch.vitamin_get( mut_vit ) );
        } else {
            add_msg_debug( debugmode::DF_MUTATION, "mutate_towards: vitamin %s level %d below vitamin cost %d",
                           mut_vit.c_str(), ch.vitamin_get( mut_vit ), vitamin_cost );
            return mutate_step_result::stop_false;
        }
    }

    return mutate_step_result::proceed;
}

trait_id find_replaced_prereq_mutation( const Character &ch, const trait_id &mut,
                                        const std::vector<trait_id> &prereqs )
{
    trait_id replacing = trait_id::NULL_ID();
    for( const trait_id &elem : prereqs ) {
        if( ch.has_permanent_trait( elem ) ) {
            const mutation_branch &p = elem.obj();
            for( size_t j = 0; !replacing && j < p.replacements.size(); j++ ) {
                if( p.replacements[j] == mut ) {
                    replacing = elem;
                }
            }
        }
    }
    return replacing;
}

void apply_mutation_prereq_replacements(
    Character &ch, const mutation_branch &mdata, const trait_id &replacing,
    const trait_id &replacing2, const std::string &gained_name, bool &do_interrupt,
    bool &mutation_replaced )
{
    game_message_type rating;
    if( replacing ) {
        const mutation_branch &replace_mdata = replacing.obj();
        const std::string lost_name = ch.mutation_name( replacing );
        if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( replace_mdata.points - mdata.points < 0 ) {
            rating = m_good;
        } else if( mdata.points - replace_mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Both new and old mutation visible
        if( mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your %1$s mutation turns into %2$s!" ),
                                      _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                      lost_name, gained_name );
        }
        // New mutation visible, precursor invisible
        if( mdata.player_display && !replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
        }
        // Precursor visible, new mutation invisible
        if( !mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating, _( "You lose your %s mutation." ),
                                      _( "<npcname> loses their %s mutation." ), lost_name );
        }
        // Both new and old mutation invisible
        else {
            do_interrupt = false;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), replace_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), replace_mdata.id );
        }
        ch.unset_mutation( replacing );
        mutation_replaced = true;
    }
    if( replacing2 ) {
        const mutation_branch &replace_mdata = replacing2.obj();
        const std::string lost_name = ch.mutation_name( replacing2 );
        if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( replace_mdata.points - mdata.points < 0 ) {
            rating = m_good;
        } else if( mdata.points - replace_mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Both new and old mutation visible
        if( mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your %1$s mutation turns into %2$s!" ),
                                      _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                      lost_name, gained_name );
        }
        // New mutation visible, precursor invisible
        else if( mdata.player_display && !replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
        }
        // Precursor visible, new mutation invisible
        else if( !mdata.player_display && replace_mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You lose your %s mutation." ),
                                      _( "<npcname> loses their %s mutation." ), lost_name );
        }
        // Both new and old mutation invisible
        else {
            do_interrupt = false;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), replace_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), replace_mdata.id );
        }
        ch.unset_mutation( replacing2 );
        mutation_replaced = true;
    }
}

void apply_mutation_cancel_and_gain_messages(
    Character &ch, const mutation_branch &mdata, const std::vector<trait_id> &canceltrait,
    const std::string &gained_name, bool &do_interrupt, bool &mutation_replaced )
{
    game_message_type rating;
    for( const auto &i : canceltrait ) {
        const mutation_branch &cancel_mdata = i.obj();
        const std::string lost_name = ch.mutation_name( i );
        if( mdata.mixed_effect || cancel_mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points < cancel_mdata.points ) {
            rating = m_bad;
        } else if( mdata.points > cancel_mdata.points ) {
            rating = m_good;
        } else {
            rating = m_neutral;
        }
        // If this new mutation cancels a base trait, remove it and add the mutation at the same time
        if( mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "Your innate %1$s trait turns into %2$s!" ),
                                      _( "<npcname>'s innate %1$s trait turns into %2$s!" ),
                                      lost_name, gained_name );
        } else {
            ch.add_msg_player_or_npc( rating,
                                      _( "You lose your innate %1$s trait!" ),
                                      _( "<npcname> loses their innate %1$s trait!" ),
                                      lost_name );
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::evolves_mutation>( ch.getID(), cancel_mdata.id,
                    mdata.id );
            ch.world()->events()->send<event_type::loses_mutation>( ch.getID(), cancel_mdata.id );
        }
        ch.unset_mutation( i );
        mutation_replaced = true;
    }
    if( !mutation_replaced ) {
        if( mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points > 0 ) {
            rating = m_good;
        } else if( mdata.points < 0 ) {
            rating = m_bad;
        } else {
            rating = m_neutral;
        }
        // Only print a message on visible mutations
        if( mdata.player_display ) {
            ch.add_msg_player_or_npc( rating,
                                      _( "You gain a mutation called %s!" ),
                                      _( "<npcname> gains a mutation called %s!" ),
                                      gained_name );
            do_interrupt = true;
        }
        if( ch.world() != nullptr && ch.world()->events() != nullptr ) {
            ch.world()->events()->send<event_type::gains_mutation>( ch.getID(), mdata.id );
        }
    }
}

} // namespace

bool Character::mutate_towards( const trait_id &mut, const mutation_category_id &mut_cat,
                                const mutation_variant *chosen_var, const bool use_vitamins, bool removed_base_trait )
{
    if( ccb::domains::character::has_child_flag( *this,  mut ) ) {
        ccb::domains::character::remove_child_flag( *this,  mut );
        return true;
    }
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: %s attempting to mutate %s, removed_base_trait %s", identity_.name,
                   mut.c_str(), removed_base_trait ? "true" : "false" );
    const mutation_branch &mdata = mut.obj();
    // character has...
    bool c_has_both_prereqs = false;
    bool c_has_prereq1 = false;
    bool c_has_prereq2 = false;
    std::vector<trait_id> canceltrait;
    std::vector<trait_id> prereqs1 = mdata.prereqs;
    std::vector<trait_id> prereqs2 = mdata.prereqs2;
    // mutation has...
    bool mut_has_prereq1 = !mdata.prereqs.empty();
    bool mut_has_prereq2 = !mdata.prereqs2.empty();

    const mutation_category_trait category = mutation_category_trait::get_category( mut_cat );

    const mutate_step_result prune_res = prune_canceled_mutations_for_target(
            *this, mut, mdata, category, canceltrait, removed_base_trait );
    if( prune_res != mutate_step_result::proceed ) {
        return prune_res == mutate_step_result::stop_true;
    }

    for( size_t i = 0; ( !c_has_prereq1 ) && i < prereqs1.size(); i++ ) {
        if( has_permanent_trait( prereqs1[i] ) ) {
            c_has_prereq1 = true;
        }
    }

    for( size_t i = 0; ( !c_has_prereq2 ) && i < prereqs2.size(); i++ ) {
        if( has_permanent_trait( prereqs2[i] ) ) {
            c_has_prereq2 = true;
        }
    }

    if( c_has_prereq1 && c_has_prereq2 ) {
        c_has_both_prereqs = true;
    }

    // Only mutate in-category prerequisites
    if( mut_cat != mutation_category_ANY ) {
        auto is_not_in_mut_cat = [&mut_cat]( const trait_id & p ) {
            return !mutation_is_in_category( p, mut_cat );
        };
        prereqs1.erase( std::remove_if( prereqs1.begin(), prereqs1.end(), is_not_in_mut_cat ),
                        prereqs1.end() );
        prereqs2.erase( std::remove_if( prereqs2.begin(), prereqs2.end(), is_not_in_mut_cat ),
                        prereqs2.end() );
    }

    // Mutation consistency check should prevent this from ever happening, but raise an error
    // if it somehow does, because otherwise nobody will ever notice
    if( ( mut_has_prereq1 && !c_has_prereq1 && prereqs1.empty() ) ||
        ( mut_has_prereq2 && !c_has_prereq2 && prereqs2.empty() ) ) {
        debugmsg( "Failed to mutate towards %s because a prerequisite is needed but none are available in category %s",
                  mdata.id.c_str(), mut_cat.c_str() );
        return false;
    }

    if( !c_has_both_prereqs && ( !prereqs1.empty() || !prereqs2.empty() ) ) {
        if( !c_has_prereq1 && !prereqs1.empty() ) {
            return mutate_towards( prereqs1, mut_cat, 2, use_vitamins, removed_base_trait );
        } else if( !c_has_prereq2 && !prereqs2.empty() ) {
            return mutate_towards( prereqs2, mut_cat, 2, use_vitamins, removed_base_trait );
        }
    }

    const mutate_step_result gate_res = check_mutation_bionic_and_threshold_gates(
                                            *this, mut, mdata, mut_cat, category, use_vitamins, removed_base_trait );
    if( gate_res != mutate_step_result::proceed ) {
        return gate_res == mutate_step_result::stop_true;
    }

    // Check if one of the prerequisites that we have TURNS INTO this one
    const trait_id replacing = find_replaced_prereq_mutation( *this, mut, mdata.prereqs );
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: trait %s of prereqs_1 chosen as a replacement candidate", replacing.c_str() );

    // Loop through again for prereqs2
    const trait_id replacing2 = find_replaced_prereq_mutation( *this, mut, mdata.prereqs2 );
    add_msg_debug( debugmode::DF_MUTATION,
                   "mutate_towards: trait %s of prereqs_2 chosen as a replacement candidate", replacing2.c_str() );

    bool mutation_replaced = false;
    bool do_interrupt = true;

    if( chosen_var == nullptr ) {
        chosen_var = mut->pick_variant();
    }
    const std::string &variant_id = chosen_var != nullptr ? chosen_var->id : "";
    const std::string gained_name = mdata.name( variant_id );

    apply_mutation_prereq_replacements( *this, mdata, replacing, replacing2, gained_name,
                                        do_interrupt, mutation_replaced );
    apply_mutation_cancel_and_gain_messages( *this, mdata, canceltrait, gained_name,
            do_interrupt, mutation_replaced );

    // If the mutation is a dummy mutation, back out at the last minute
    if( !mdata.dummy ) {
        set_mutation( mut, chosen_var );
    }
    if( do_interrupt && world() != nullptr && world()->distractions().distraction_mutation &&
        this == &world()->player() ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *world(), distraction_type::mutation,
                _( "You mutate!" ) );
    }

    ccb::domains::character::calc_mutation_levels( *this );
    ccb::domains::character::drench_mut_calc( *this );
    return true;
}

bool Character::mutate_towards( const trait_id &mut, const mutation_variant *chosen_var )
{
    return mutate_towards( mut, mutation_category_ANY, chosen_var );
}

bool ccb::domains::character::has_conflicting_trait( const Character &char_self,  const trait_id &flag )
{
    return ccb::domains::character::has_opposite_trait( char_self,  flag ) || ccb::domains::character::has_lower_trait( char_self,  flag ) || ccb::domains::character::has_replacement_trait( char_self,  flag ) ||
           ccb::domains::character::has_same_type_trait( char_self,  flag );
}

std::unordered_set<trait_id> ccb::domains::character::get_conflicting_traits( const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    return traits
           << ccb::domains::character::get_opposite_traits( char_self,  flag )
           << ccb::domains::character::get_lower_traits( char_self,  flag )
           << ccb::domains::character::get_replacement_traits( char_self,  flag )
           << ccb::domains::character::get_same_type_traits( char_self,  flag );
}

bool ccb::domains::character::has_lower_trait( const Character &char_self,  const trait_id &flag )
{
    return !ccb::domains::character::get_lower_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_lower_traits( const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->prereqs ) {
        if( char_self.has_permanent_trait( i ) ) {
            traits.insert( i );
        }
        traits = traits << ( ccb::domains::character::get_lower_traits( char_self,  i ) );
    }
    for( const trait_id &i : flag->prereqs2 ) {
        if( char_self.has_permanent_trait( i ) ) {
            traits.insert( i );
        }
        traits = traits << ( ccb::domains::character::get_lower_traits( char_self,  i ) );
    }
    return traits;
}

bool ccb::domains::character::has_replacement_trait( const Character &char_self,  const trait_id &flag )
{
    return !ccb::domains::character::get_replacement_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_replacement_traits( const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->replacements ) {
        if( char_self.has_permanent_trait( i ) ) {
            traits.insert( i );
        } else {
            traits = traits << ( ccb::domains::character::get_replacement_traits( char_self,  i ) );
        }
    }
    return traits;
}

bool ccb::domains::character::has_addition_trait( const Character &char_self,  const trait_id &flag )
{
    return !ccb::domains::character::get_addition_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_addition_traits( const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( const trait_id &i : flag->additions ) {
        if( char_self.has_permanent_trait( i ) ) {
            traits.insert( i );
        } else {
            traits = traits << ( ccb::domains::character::get_addition_traits( char_self,  i ) );
        }
    }
    return traits;
}

bool ccb::domains::character::has_same_type_trait( const Character &char_self,  const trait_id &flag )
{
    return !ccb::domains::character::get_same_type_traits( char_self,  flag ).empty();
}

std::unordered_set<trait_id> ccb::domains::character::get_same_type_traits( const Character &char_self,  const trait_id &flag )
{
    std::unordered_set<trait_id> traits;
    for( auto &i : get_mutations_in_types( flag->types ) ) {
        if( char_self.has_permanent_trait( i ) && flag != i ) {
            traits.insert( i );
        }
    }
    return traits;
}

bool Character::purifiable( const trait_id &flag ) const
{
    if( body_state_.my_intrinsic_mutations.count( flag ) > 0 ) {
        return false;
    }
    // If we haven't set the trait unpurifiable in gametime check its definition
    return flag->purifiable;
}

/// Returns a randomly selected dream
std::string ccb::domains::character::get_category_dream( const Character &char_self,
        const mutation_category_id &cat,
        int strength )
{
    std::vector<dream> valid_dreams;
    //Pull the list of dreams
    for( dream &i : dreams ) {
        //Pick only the ones matching our desired category and strength
        if( ( i.category == cat ) && ( i.strength == strength ) ) {
            // Put the valid ones into our list
            valid_dreams.push_back( i );
        }
    }
    if( valid_dreams.empty() ) {
        return "";
    }
    const dream &selected_dream = random_entry( char_self.world(),  valid_dreams );
    return random_entry( char_self.world(),  selected_dream.messages() );
}

namespace {

trait_id find_shrink_prereq( const trait_id &mut, const std::vector<trait_id> &originals )
{
    trait_id replacing = trait_id::NULL_ID();
    for( size_t i = 0; !replacing && i < originals.size(); i++ ) {
        trait_id pre = originals[i];
        const mutation_branch &p = pre.obj();
        for( size_t j = 0; !replacing && j < p.replacements.size(); j++ ) {
            if( p.replacements[j] == mut ) {
                replacing = pre;
            }
        }
    }
    return replacing;
}

trait_id find_revert_base_trait( const Character &char_self, const trait_id &mut,
                                 const trait_id &exclude )
{
    trait_id replacing = trait_id::NULL_ID();
    //Check each mutation until we reach the end or find a trait to revert to
    for( const mutation_branch &iter : mutation_branch::get_all() ) {
        //See if it's in our list of base traits but not active
        if( char_self.has_base_trait( iter.id ) && !char_self.has_permanent_trait( iter.id ) ) {
            //See if that base trait cancels the mutation we are using
            std::vector<trait_id> traitcheck = iter.cancels;
            for( size_t j = 0; !replacing && j < traitcheck.size(); j++ ) {
                if( traitcheck[j] == mut && ( exclude.is_null() || iter.id != exclude ) ) {
                    replacing = ( iter.id );
                }
            }
        }
        if( replacing ) {
            break;
        }
    }
    return replacing;
}

void apply_removed_mutation_replacement(
    Character &char_self, const mutation_branch &mdata, const trait_id &replacing,
    const std::string &lost_name, bool &silent, bool &mutation_replaced )
{
    const mutation_variant *chosen_var = replacing->pick_variant();
    const std::string &variant_id = chosen_var != nullptr ? chosen_var->id : "";

    const mutation_branch &replace_mdata = replacing.obj();
    const std::string replace_name = replace_mdata.name( variant_id );
    // Don't print a message if both are invisible
    if( !mdata.player_display && !replace_mdata.player_display ) {
        silent = true;
    }
    game_message_type rating;
    if( mdata.mixed_effect || replace_mdata.mixed_effect ) {
        rating = m_mixed;
    } else if( replace_mdata.points - mdata.points > 0 ) {
        rating = m_good;
    } else if( mdata.points - replace_mdata.points > 0 ) {
        rating = m_bad;
    } else {
        rating = m_neutral;
    }
    if( !silent ) {
        // Both visible
        if( mdata.player_display && replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                   _( "Your %1$s mutation turns into %2$s!" ),
                                   _( "<npcname>'s %1$s mutation turns into %2$s!" ),
                                   lost_name, replace_name );
        }
        // Old trait invisible, new visible
        if( !mdata.player_display && replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                   _( "You gain a mutation called %s!" ),
                                   _( "<npcname> gains a mutation called %s!" ),
                                   replace_name );
        }
        // Old trait visible, new invisible
        if( mdata.player_display && !replace_mdata.player_display ) {
            char_self.add_msg_player_or_npc( rating,
                                   _( "You lose your %s mutation." ),
                                   _( "<npcname> loses their %s mutation." ),
                                   lost_name );
        }
    }
    char_self.set_mutation( replacing, chosen_var );
    mutation_replaced = true;
}

} // namespace

void ccb::domains::character::remove_mutation( Character &char_self,  const trait_id &mut, bool silent )
{
    add_msg_debug( debugmode::DF_MUTATION, "remove_mutation: removing trait %s", mut.c_str() );
    const mutation_branch &mdata = mut.obj();
    // Check if there's a prerequisite we should shrink back into
    trait_id replacing = find_shrink_prereq( mut, mdata.prereqs );
    trait_id replacing2 = find_shrink_prereq( mut, mdata.prereqs2 );

    // See if this mutation is canceled by a base trait
    //Only if there's no prerequisite to shrink to, thus we're at the bottom of the trait line
    if( !replacing ) {
        replacing = find_revert_base_trait( char_self, mut, trait_id::NULL_ID() );
    }

    // Duplicated for prereq2
    if( !replacing2 ) {
        replacing2 = find_revert_base_trait( char_self, mut, replacing );
    }

    // make sure we don't toggle a mutation or trait twice, or it will cancel itself out.
    if( replacing == replacing2 ) {
        replacing2 = trait_id::NULL_ID();
    }

    // This should revert back to a removed base trait rather than simply removing the mutation
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), mut );
    }
    char_self.unset_mutation( mut );

    bool mutation_replaced = false;
    const std::string lost_name = char_self.mutation_name( mut );

    if( replacing ) {
        apply_removed_mutation_replacement( char_self, mdata, replacing, lost_name, silent,
                                            mutation_replaced );
    }
    if( replacing2 ) {
        apply_removed_mutation_replacement( char_self, mdata, replacing2, lost_name, silent,
                                            mutation_replaced );
    }
    if( !mutation_replaced ) {
        if( !mdata.player_display ) {
            silent = true;
        }
        game_message_type rating;
        if( mdata.mixed_effect ) {
            rating = m_mixed;
        } else if( mdata.points > 0 ) {
            rating = m_bad;
        } else if( mdata.points < 0 ) {
            rating = m_good;
        } else {
            rating = m_neutral;
        }
        if( !silent ) {
            char_self.add_msg_player_or_npc( rating,
                                             _( "You lose your %s mutation." ),
                                             _( "<npcname> loses their %s mutation." ),
                                             lost_name );
        }
    }
    if( !silent && char_self.world() != nullptr &&
        char_self.world()->distractions().distraction_mutation &&
        &char_self == &char_self.world()->player() ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *char_self.world(),
                distraction_type::mutation, _( "You mutate!" ) );
    }

    ccb::domains::character::calc_mutation_levels( char_self );
    ccb::domains::character::drench_mut_calc( char_self );
}

bool ccb::domains::character::has_child_flag( const Character &char_self,  const trait_id &flag )
{
    for( const trait_id &elem : flag->replacements ) {
        const trait_id &tmp = elem;
        if( char_self.has_permanent_trait( tmp ) || ccb::domains::character::has_child_flag( char_self,  tmp ) ) {
            return true;
        }
    }
    return false;
}

void ccb::domains::character::remove_child_flag( Character &char_self,  const trait_id &flag )
{
    for( const auto &elem : flag->replacements ) {
        const trait_id &tmp = elem;
        if( char_self.has_permanent_trait( tmp ) ) {
            ccb::domains::character::remove_mutation( char_self,  tmp );
            return;
        } else if( ccb::domains::character::has_child_flag( char_self,  tmp ) ) {
            ccb::domains::character::remove_child_flag( char_self,  tmp );
            return;
        }
    }
}

void ccb::domains::character::try_crossing_threshold( Character &char_self,  const mutation_category_id &mutation_category )
{
    if( ccb::domains::character::can_cross_threshold( char_self,  mutation_category ) ) {
        int breach_power = char_self.body_state().mutation_category_level[mutation_category];
        if( breach_power >= 100 || ccb::sim::random::ratio( char_self.world(),  breach_power, 100 ) ) {
            ccb::domains::character::cross_threshold( char_self,  mutation_category );
        }
    }
}

bool ccb::domains::character::can_cross_threshold( Character &char_self,  const mutation_category_id &mutation_category )
{
    // Threshold-check.  You only get to cross once!
    if( char_self.crossed_threshold() ) {
        add_msg_debug( debugmode::DF_MUTATION, "can_cross_threshold failed: already post-threshold" );
        return false;
    }

    if( mutation_category == mutation_category_ANY ) {
        add_msg_debug( debugmode::DF_MUTATION,
                       "can_cross_threshold failed: cannot cross threshold of the ANY category" );
        return false;
    }

    const mutation_category_trait &m_category = mutation_category_trait::get_category(
            mutation_category );

    // If there is no threshold for this category, don't check it
    const trait_id &mutation_thresh = m_category.threshold_mut;
    if( mutation_thresh.is_empty() ) {
        add_msg_debug( debugmode::DF_MUTATION,
                       "can_cross_threshold failed: category %s has no threshold defined", m_category.id.c_str() );
        return false;
    }

    // Threshold-breaching
    int breach_power = char_self.body_state().mutation_category_level[mutation_category];
    add_msg_debug( debugmode::DF_MUTATION, "test_crossing_treshold: breach power %d", breach_power );
    // You're required to have hit third-stage dreams first.
    if( breach_power >= 30 &&
        char_self.vitamin_get( m_category.vitamin ) >= mutation_thresh.obj().vitamin_cost ) {
        return true;
    }
    return false;
}

void ccb::domains::character::cross_threshold( Character &char_self,  const mutation_category_id &mutation_category )
{
    if( !ccb::domains::character::can_cross_threshold( char_self,  mutation_category ) ) {
        return;
    }
    const mutation_category_trait &m_category = mutation_category_trait::get_category(
            mutation_category );
    const trait_id &mutation_thresh = m_category.threshold_mut;

    const mutation_branch &thrdata = mutation_thresh.obj();
    char_self.vitamin_mod( m_category.vitamin, -thrdata.vitamin_cost );
    char_self.add_msg_if_player( m_good,
                       _( "Something strains mightily for a moment… and then… you're… FREE!" ) );
    // Thresholds can cancel unpurifiable traits
    for( const trait_id &canceled : thrdata.cancels ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), canceled );
        }
        char_self.unset_mutation( canceled );
    }
    char_self.set_mutation( mutation_thresh );
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send<event_type::crosses_mutation_threshold>( char_self.getID(),
                m_category.id );
    }
}

static void fail_mutation_wounds( Character &guy, const bionic_id &bio, bool catastrophic )
{
    std::map<bodypart_str_id, int> main_bps;
    for( const std::pair<const bodypart_str_id, size_t> &bp : bio->occupied_bodyparts ) {
        main_bps.emplace( bp.first->main_part, 1 ).first->second += 1;
    }
    for( const std::pair<const bodypart_str_id, int> bp : main_bps ) {
        int intensity = catastrophic ? 3 : bp.second > 1 ? 2 : 1;
        guy.add_effect( effect_mutation_internal_damage, intensity * 7 * 1_hours, bp.first.id(), false,
                        intensity );
        if( catastrophic ) {
            guy.apply_damage( nullptr, bp.first.id(), ccb::sim::random::range( guy.world(),  12, 36 ) );
        }
    }
}

bool ccb::domains::character::handle_bio_mut_conflict( Character &char_self,  const bionic_id &bio, const trait_id &mut )
{
    int bio_slots = 0;
    std::set<bodypart_str_id> bio_parts;
    for( const std::pair<const bodypart_str_id, size_t> &bp : bio->occupied_bodyparts ) {
        bio_slots += bp.second;
        bio_parts.emplace( bp.first->main_part );
    }
    // Occupying more body parts decreases chance of destruction (less invasive overall)
    // Occupying more slots increases chance of desctruction (more invasive)
    // More mutation points increase chance of destruction (more invasive mutation)
    // because there must be more slots than parts, decrease slots with sqrt
    int deviation = bio_parts.size() + std::abs( mut->points ) - std::sqrt( bio_slots );
    if( deviation < 2 ) {
        deviation = 2;
    }
    add_msg_debug( debugmode::DF_MUTATION,
                   "Chance of %s to destroy %s: (dev: %d = %d - %g + %d) %.1f%%",
                   mut->name(), bio->name, deviation, bio_parts.size(), std::sqrt( bio_slots ),
                   std::abs( mut->points ), normal_roll_chance( 0, deviation, 2 ) * 100.0 );
    if( normal_roll( char_self.world(),  0, deviation ) > 2 ) {
        std::optional<bionic *> ret = char_self.find_bionic_by_type( bio );
        if( !ret ) {
            debugmsg( "Mutation conflicts with bionic (%s) that is not installed?", bio.str() );
            return false;
        }
        char_self.remove_bionic( *( *ret ) );
        // massive wounds
        fail_mutation_wounds( char_self, bio, true );
        ccb::sim::messages::push( char_self.world(),  m_bad,
                                  _( "The changes in your body destroy your %s." ), bio->name );
        return true;
    }
    ccb::sim::messages::push( char_self.world(),  m_bad,
                              _( "Your body strains against your %s and it hurts!" ), bio->name );
    add_msg_debug( debugmode::DF_MUTATION, "Tried to mutate %s but blocked by %s.",
                   mut->name(), bio->name );
    fail_mutation_wounds( char_self, bio, false );
    return false;
}

bool are_conflicting_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return are_opposite_traits( trait_a, trait_b ) || b_is_lower_trait_of_a( trait_a, trait_b )
           || b_is_higher_trait_of_a( trait_a, trait_b ) || are_same_type_traits( trait_a, trait_b );
}

bool are_opposite_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->cancels, trait_b );
}

bool b_is_lower_trait_of_a( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->prereqs, trait_b );
}

bool b_is_higher_trait_of_a( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( trait_a->replacements, trait_b );
}

bool are_same_type_traits( const trait_id &trait_a, const trait_id &trait_b )
{
    return contains_trait( get_mutations_in_types( trait_a->types ), trait_b );
}

bool contains_trait( std::vector<string_id<mutation_branch>> traits, const trait_id &trait )
{
    return std::find( traits.begin(), traits.end(), trait ) != traits.end();
}

void ccb::domains::character::give_all_mutations( Character &char_self,  const mutation_category_trait &category,
                                    const bool include_postthresh )
{
    const std::vector<trait_id> category_mutations = mutations_category[category.id];

    // Add the threshold mutation first
    if( include_postthresh && !category.threshold_mut.is_empty() ) {
        char_self.set_mutation( category.threshold_mut );
    }

    // Store current vitamin level, we fake it high to make sure we have enough, restore later
    int v_store = char_self.vitamin_get( category.vitamin );

    for( const trait_id &mut : category_mutations ) {
        const mutation_branch &mut_data = *mut;
        if( !mut_data.threshold ) {
            char_self.vitamin_set( category.vitamin, INT_MAX );

            // Try up to 10 times to mutate towards this trait
            int mutation_attempts = 10;
            while( mutation_attempts > 0 && ccb::domains::character::mutation_ok( char_self,  mut, true, true, true ) ) {
                char_self.mutate_towards( mut, category.id );
                --mutation_attempts;
            }
        }
    }
    char_self.vitamin_set( category.vitamin, v_store );
}

void ccb::domains::character::unset_all_mutations( Character &char_self )
{
    for( const trait_id &mut : char_self.get_mutations( true, true ) ) {
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::loses_mutation>( char_self.getID(), mut );
        }
        char_self.unset_mutation( mut );
    }
}

std::string Character::mutation_name( const trait_id &mut ) const
{
    auto it = body_state_.cached_mutations.find( mut );
    if( it != body_state_.cached_mutations.end() && it->second.variant != nullptr ) {
        return mut->name( it->second.variant->id );
    }

    return mut->name();
}

std::string Character::mutation_desc( const trait_id &mut ) const
{
    std::string description;
    auto it = body_state_.cached_mutations.find( mut );
    if( it != body_state_.cached_mutations.end() && it->second.variant != nullptr ) {
        description = mut->desc( it->second.variant->id );
    } else {
        description = mut->desc();
    }

    parse_tags( description, *this, *this );

    return description;
}

void ccb::domains::character::customize_appearance( Character &char_self,  customize_appearance_choice choice )
{
    ccb::sim::prompts::PromptMenuConfig cfg;
    trait_id current_trait;
    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;

    auto make_entries = [&char_self, &menu_opts, &current_trait]( const std::vector<trait_id> &traits ) {
        const size_t iterations = traits.size();
        menu_opts.reserve( iterations );
        for( int i = 0; i < static_cast<int>( iterations ); ++i ) {
            const trait_id &trait = traits[i];
            bool char_has_trait = false;
            if( char_self.has_trait( trait ) ) {
                current_trait = trait;
                char_has_trait = true;
            }

            const std::string has_it = char_has_trait ? " *" : "";

            menu_opts.push_back( {
                i, trait.str(),
                trait->variants.empty() ? char_self.mutation_name( trait ) + has_it : trait->name() + has_it,
                true, -1
            } );
        }
    };

    std::vector<trait_id> traits;
    std::string end_message;
    switch( choice ) {
        case customize_appearance_choice::EYES:
            cfg.text = _( "Choose a new eye color" );
            traits = get_mutations_in_type( trait_type_eye_color );
            end_message = _( "Maybe things will be better by seeing it with new eyes." );
            break;
        case customize_appearance_choice::HAIR:
            cfg.text = _( "Choose a new hairstyle" );
            traits = get_mutations_in_type( trait_type_hair_style );
            end_message = _( "A change in hairstyle will freshen up the mood." );
            break;
        case customize_appearance_choice::HAIR_F:
            cfg.text = _( "Choose a new facial hair style" );
            traits = get_mutations_in_type( trait_type_facial_hair );
            end_message = _( "Surviving the end with style." );
            break;
        case customize_appearance_choice::SKIN:
            cfg.text = _( "Choose a new skin color" );
            traits = get_mutations_in_type( trait_type_skin_tone );
            end_message = _( "Life in the Cataclysm seems to have changed you." );
            break;
    }

    traits.erase(
    std::remove_if( traits.begin(), traits.end(), []( const trait_id & traitid ) {
        return !traitid->vanity;
    } ), traits.end() );

    if( traits.empty() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "mutation::customize_appearance", _( "No traits found." ) );
    }

    make_entries( traits );

    const int ret = ccb::sim::prompts::choose_gameplay_menu(
                        "mutation::customize_appearance_pick", cfg, menu_opts );
    if( ret >= 0 && static_cast<size_t>( ret ) < traits.size() ) {
        const trait_id &trait_selected = traits[ret];
        if( char_self.has_permanent_trait( current_trait ) ) {
            ccb::domains::character::remove_mutation( char_self,  current_trait );
        }
        if( !trait_selected->variants.empty() ) {
            const mutation_variant *variant = trait_selected->pick_variant_menu();
            char_self.set_mutation( trait_selected, variant );
        } else {
            char_self.set_mutation( trait_selected );
        }
        if( ccb::sim::random::chance( char_self.world(),  3 ) ) {
            ccb::sim::messages::push( char_self.world(),  m_neutral, end_message );
        }
    }
}

std::string ccb::domains::character::visible_mutations( const Character &char_self,  const int visibility_cap )
{
    const std::vector<trait_id> &my_muts = ccb::domains::character::get_functioning_mutations( char_self );
    return enumerate_as_string( my_muts.begin(), my_muts.end(),
    [&char_self, visibility_cap ]( const trait_id & pr ) -> std::string {
        const mutation_branch &mut_branch = pr.obj();
        // Finally some use for visibility trait of mutations
        if( mut_branch.visibility > 0 && mut_branch.visibility >= visibility_cap )
        {
            return colorize( char_self.mutation_name( pr ), mut_branch.get_display_color() );
        }

        return std::string();
    } );
}

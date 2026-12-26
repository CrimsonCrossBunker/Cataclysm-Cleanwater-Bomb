#include "domains/systems/mod_id_compat.h"
#include "domains/character/mutation.h" // IWYU pragma: associated

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/map/point.h"
#include "domains/character/sleep.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translations.h"

#include "domains/character/mutation_data_internal.h"
#include "domains/npc/npc.h"

static const json_character_flag json_flag_ATTUNEMENT( "ATTUNEMENT" );
static const json_character_flag json_flag_HERITAGE( "HERITAGE" );
static const json_character_flag json_flag_PERK( "PERK" );

static const mutation_category_id mutation_category_ANY( "ANY" );

static const trait_group::Trait_group_tag Trait_group_EMPTY_GROUP( "EMPTY_GROUP" );

using TraitGroupMap =
    std::map<trait_group::Trait_group_tag, shared_ptr_fast<Trait_group>>;
using TraitSet = std::set<trait_id>;

struct ccb::domains::registries::mutation_group_catalog_state {
    TraitSet trait_blacklist;
    TraitGroupMap trait_groups;
    std::map<trait_id, trait_replacement> trait_migrations;
    std::map<mutation_category_id, mutation_category_trait> mutation_category_traits;

    mutation_group_catalog_state() {
        trait_groups.emplace( trait_group::Trait_group_tag( "EMPTY_GROUP" ),
                              make_shared_fast<Trait_group_collection>( 100 ) );
    }
};

namespace
{
ccb::domains::registries::mutation_group_catalog_state &mutation_group_catalog()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::mutation_group_catalog_state>();
}
} // namespace

static const trait_replacement trait_migration_remove{ std::nullopt, std::nullopt, true };

std::vector<dream> dreams;

void ccb::domains::registries::append_dream( const dream &value )
{
    dreams.push_back( value );
}

std::size_t ccb::domains::registries::dream_count()
{
    return dreams.size();
}

void ccb::domains::registries::truncate_dreams( const std::size_t count )
{
    if( count <= dreams.size() ) {
        dreams.resize( count );
    }
}
std::map<mutation_category_id, std::vector<trait_id> > mutations_category;

const mutation_category_trait *
ccb::domains::registries::mutation_category_registry_find( const std::string &id )
{
    const auto &traits = mutation_group_catalog().mutation_category_traits;
    const auto found = traits.find( mutation_category_id( id ) );
    return found == traits.end() ? nullptr : &found->second;
}

void ccb::domains::registries::mutation_category_registry_set(
    const mutation_category_trait &value )
{
    mutation_group_catalog().mutation_category_traits[value.id] = value;
}

void ccb::domains::registries::mutation_category_registry_erase( const std::string &id )
{
    mutation_group_catalog().mutation_category_traits.erase( mutation_category_id( id ) );
}

template<>
bool string_id<Trait_group>::is_valid() const
{
    return mutation_group_catalog().trait_groups.count( *this );
}

void mutation_category_trait::load( const JsonObject &jsobj )
{
    mutation_category_trait new_category;
    jsobj.read( "id", new_category.id, true );
    jsobj.get_member( "name" ).read( new_category.raw_name );
    new_category.threshold_mut = trait_id( jsobj.get_string( "threshold_mut" ) );

    jsobj.get_member( "mutagen_message" ).read( new_category.raw_mutagen_message );
    new_category.wip = jsobj.get_bool( "wip", false );
    new_category.skip_test = jsobj.get_bool( "skip_test", false );
    static_cast<void>( translate_marker_context( "memorial_male", "Crossed a threshold" ) );
    static_cast<void>( translate_marker_context( "memorial_female", "Crossed a threshold" ) );
    optional( jsobj, false, "memorial_message", new_category.raw_memorial_message,
              text_style_check_reader(), "Crossed a threshold" );
    new_category.vitamin = vitamin_id( jsobj.get_string( "vitamin", "null" ) );
    optional( jsobj, false, "threshold_min", new_category.threshold_min, 2200 );
    optional( jsobj, false, "base_removal_chance", new_category.base_removal_chance, 100 );
    optional( jsobj, false, "base_removal_cost_mul", new_category.base_removal_cost_mul, 3.0f );

    mutation_group_catalog().mutation_category_traits[new_category.id] = new_category;
}

std::string mutation_category_trait::name() const
{
    return raw_name.translated();
}

std::string mutation_category_trait::mutagen_message() const
{
    return raw_mutagen_message.translated();
}

std::string mutation_category_trait::memorial_message_male() const
{
    return pgettext( "memorial_male", raw_memorial_message.c_str() );
}

std::string mutation_category_trait::memorial_message_female() const
{
    return pgettext( "memorial_female", raw_memorial_message.c_str() );
}

const std::map<mutation_category_id, mutation_category_trait> &mutation_category_trait::get_all()
{
    return mutation_group_catalog().mutation_category_traits;
}

const mutation_category_trait &mutation_category_trait::get_category(
    const mutation_category_id &category_id )
{
    return mutation_group_catalog().mutation_category_traits.find( category_id )->second;
}

void mutation_category_trait::reset()
{
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::mutation_group_catalog_state>() ) {
        state->mutation_category_traits.clear();
    }
}

void mutation_category_trait::check_consistency()
{
    for( const auto &pr : mutation_group_catalog().mutation_category_traits ) {
        const mutation_category_trait &cat = pr.second;
        if( !cat.threshold_mut.is_empty() && !cat.threshold_mut.is_valid() ) {
            debugmsg( "Mutation category %s has threshold mutation %s, which does not exist",
                      cat.id.c_str(), cat.threshold_mut.c_str() );
        }
    }
}

static bool has_cyclic_dependency( const trait_id &mid, std::vector<trait_id> already_visited )
{
    if( contains_trait( already_visited, mid ) ) {
        return true; // Circular dependency was found.
    }

    already_visited.push_back( mid );

    // Perform Depth-first search
    for( const trait_id &current_mutation : mid->prereqs ) {
        if( has_cyclic_dependency( current_mutation->id, already_visited ) ) {
            return true;
        }
    }

    for( const trait_id &current_mutation : mid->prereqs2 ) {
        if( has_cyclic_dependency( current_mutation->id, already_visited ) ) {
            return true;
        }
    }

    return false;
}

static void check_has_cyclic_dependency( const trait_id &mid )
{
    std::vector<trait_id> already_visited;
    if( has_cyclic_dependency( mid, already_visited ) ) {
        debugmsg( "mutation %s references itself in either of its prerequsition branches.  The program will crash if the player gains this mutation.",
                  mid.c_str() );
    }
}

static void check_consistency( const std::vector<trait_id> &mvec, const trait_id &mid,
                               const std::string &what )
{
    for( const auto &m : mvec ) {
        if( !m.is_valid() ) {
            debugmsg( "mutation %s refers to undefined %s %s", mid.c_str(), what.c_str(), m.c_str() );
        }

        // TODO: The context check here is gross but this is throwing false positives on #81278 that I don't know how to check for in a better way and I can't repro a crash even if the mutation doesn't cancel cancelling itself it just makes the UI a bit unintuitive
        if( m == mid && what != "cancels" ) {
            debugmsg( "mutation %s refers to itself in %s context.  The program will crash if the player gains this mutation.",
                      mid.c_str(), what.c_str() );
        }
    }
}

namespace
{
void check_prereq_category_slot( const mutation_branch &mdata,
                                 const std::vector<trait_id> &prereqs,
                                 const mutation_category_id &cat_id, int slot_num,
                                 const mod_id &trait_source, bool basegame_trait )
{
    if( prereqs.empty() ) {
        return;
    }
    bool found = false;
    bool suppressed = false;
    for( const trait_id &prereq_id : prereqs ) {
        const mutation_branch &prereq = prereq_id.obj();
        suppressed = suppressed || ( prereq.src.back().second != trait_source && !basegame_trait );
        found = found ||
                std::find( prereq.category.begin(), prereq.category.end(), cat_id ) != prereq.category.end();
    }
    if( !found && !suppressed ) {
        debugmsg( "mutation %s is in category %s but none of its slot %d prereqs have this category",
                  mdata.id.c_str(), cat_id.c_str(), slot_num );
    }
}

void check_mutation_attack_damage_units( const trait_id &mid,
        const std::vector<damage_unit> &units,
        const char *damage_label )
{
    for( const damage_unit &dt : units ) {
        if( !dt.type.is_valid() ) {
            debugmsg( "Invalid %s type \"%s\" for a mutation attack in mutation %s",
                      damage_label, dt.type.c_str(), mid.c_str() );
        }
    }
}

void check_single_mutation_branch( const mutation_branch &mdata )
{
    const trait_id &mid = mdata.id;
    const mod_id &trait_source = mdata.src.back().second;
    const bool basegame_trait = is_core_data_source( trait_source.str() );
    const std::optional<scenttype_id> &s_id = mdata.scent_typeid;
    for( const auto &style : mdata.initial_ma_styles ) {
        if( !style.is_valid() ) {
            debugmsg( "mutation %s refers to undefined martial art style %s", mid.c_str(), style.c_str() );
        }
    }
    for( const std::string &type : mdata.types ) {
        if( !mutation_type_exists( type ) ) {
            debugmsg( "mutation %s refers to undefined mutation type %s", mid.c_str(), type );
        }
    }
    if( mid->transform && !mid->transform->target.is_valid() ) {
        debugmsg( "mutation %s transform uses undefined target %s", mid.c_str(),
                  mid->transform->target.c_str() );
    }
    for( const std::pair<const skill_id, int> &elem : mdata.craft_skill_bonus ) {
        if( !elem.first.is_valid() ) {
            debugmsg( "mutation %s craft_skill_bonus uses undefined skill %s", mid.c_str(),
                      elem.first.c_str() );
        }
    }
    for( const std::pair<const species_id, int> &elem : mdata.anger_relations ) {
        if( !elem.first.is_valid() ) {
            debugmsg( "mutation %s refers to undefined species id %s", mid.c_str(), elem.first.c_str() );
        }
    }
    if( s_id && !s_id.value().is_valid() ) {
        debugmsg( "mutation %s refers to undefined scent type %s", mid.c_str(), s_id.value().c_str() );
    }
    for( const trait_id &replacement : mdata.replacements ) {
        const mutation_branch &rdata = replacement.obj();
        if( rdata.src.back().second != trait_source && !basegame_trait ) {
            continue;
        }
        for( const mutation_category_id &cat : rdata.category ) {
            if( std::find( mdata.category.begin(), mdata.category.end(), cat ) == mdata.category.end() ) {
                debugmsg( "mutation %s lacks category %s present in replacement mutation %s", mid.c_str(),
                          cat.c_str(), replacement.c_str() );
            }
        }
    }
    for( const trait_id &addition : mdata.additions ) {
        if( mdata.category.empty() ) {
            break;
        }
        const mutation_branch &adata = addition.obj();
        if( adata.src.back().second != trait_source && !basegame_trait ) {
            continue;
        }
        bool found = false;
        for( const mutation_category_id &cat : adata.category ) {
            found = found ||
                    std::find( mdata.category.begin(), mdata.category.end(), cat ) != mdata.category.end();
        }
        if( !found ) {
            debugmsg( "categories in mutation %s don't match any category present in additive mutation %s",
                      mid.c_str(), addition.c_str() );
        }
    }
    for( const mutation_category_id &cat_id : mdata.category ) {
        check_prereq_category_slot( mdata, mdata.prereqs, cat_id, 1, trait_source, basegame_trait );
        check_prereq_category_slot( mdata, mdata.prereqs2, cat_id, 2, trait_source, basegame_trait );
    }
    for( const std::pair<const bodypart_str_id, resistances> &ma : mdata.armor ) {
        for( const std::pair<const damage_type_id, float> &dt : ma.second.resist_vals ) {
            if( !dt.first.is_valid() ) {
                debugmsg( "Invalid armor type \"%s\" for mutation %s", dt.first.c_str(), mdata.id.c_str() );
            }
        }
    }
    for( const mut_attack &atk : mdata.attacks_granted ) {
        check_mutation_attack_damage_units( mdata.id, atk.base_damage.damage_units, "base_damage" );
        check_mutation_attack_damage_units( mdata.id, atk.strength_damage.damage_units, "strength_damage" );
    }
    if( mdata.activated && !mdata.player_display ) {
        debugmsg( "mutation %s is not displayed but set as active" );
    }
    check_has_cyclic_dependency( mid );
    ::check_consistency( mdata.prereqs, mid, "prereqs" );
    ::check_consistency( mdata.prereqs2, mid, "prereqs2" );
    ::check_consistency( mdata.threshreq, mid, "threshreq" );
    ::check_consistency( mdata.cancels, mid, "cancels" );
    ::check_consistency( mdata.replacements, mid, "replacements" );
    ::check_consistency( mdata.additions, mid, "additions" );
}
} // namespace

void mutation_branch::check_consistency()
{
    for( const mutation_branch &mdata : get_all() ) {
        check_single_mutation_branch( mdata );
    }
}

nc_color mutation_branch::get_display_color() const
{
    if( flags.count( json_flag_ATTUNEMENT ) ) {
        return c_green;
    } else if( flags.count( json_flag_HERITAGE ) || debug ) {
        return c_light_cyan;
    } else if( threshold || profession ) {
        return c_white;
    } else if( mixed_effect ) {
        return c_pink;
    } else if( points > 0 ) {
        return c_light_green;
    } else if( points < 0 ) {
        return c_light_red;
    } else if( flags.count( json_flag_PERK ) ) {
        return c_light_gray;
    } else {
        return c_yellow;
    }
}

std::vector<std::string> dream::messages() const
{
    std::vector<std::string> ret;
    ret.reserve( raw_messages.size() );
    for( const translation &msg : raw_messages ) {
        ret.push_back( msg.translated() );
    }
    return ret;
}

void dream::load( const JsonObject &jsobj )
{
    dream newdream;

    newdream.strength = jsobj.get_int( "strength" );
    jsobj.read( "category", newdream.category, true );
    jsobj.read( "messages", newdream.raw_messages );

    dreams.push_back( newdream );
}

bool trait_var_display_sort( const trait_and_var &a, const trait_and_var &b ) noexcept
{
    auto trait_sort_key = []( const trait_and_var & t ) {
        return std::make_pair( -t.trait->get_display_color().to_int(), t.name() );
    };

    return localized_compare( trait_sort_key( a ), trait_sort_key( b ) );
}

bool trait_display_sort( const trait_id &a, const trait_id &b ) noexcept
{
    auto trait_sort_key = []( const trait_id & t ) {
        return std::make_pair( -t->get_display_color().to_int(), t->name() );
    };

    return localized_compare( trait_sort_key( a ), trait_sort_key( b ) );
}

bool trait_var_display_nocolor_sort( const trait_and_var &a, const trait_and_var &b ) noexcept
{
    return localized_compare( a.name(), b.name() );
}

bool trait_display_nocolor_sort( const trait_id &a, const trait_id &b ) noexcept
{
    return localized_compare( a->name(), b->name() );
}

void mutation_branch::load_trait_blacklist( const JsonObject &jsobj )
{
    auto &blacklist = mutation_group_catalog().trait_blacklist;
    for( const std::string line : jsobj.get_array( "traits" ) ) {
        blacklist.insert( trait_id( line ) );
    }
}

void ccb::domains::registries::insert_platform_trait_blacklist(
    const std::vector<std::string> &entries )
{
    auto &blacklist = mutation_group_catalog().trait_blacklist;
    for( const std::string &entry : entries ) {
        blacklist.insert( trait_id( entry ) );
    }
}

void ccb::domains::registries::erase_platform_trait_blacklist(
    const std::vector<std::string> &entries )
{
    auto &blacklist = mutation_group_catalog().trait_blacklist;
    for( const std::string &entry : entries ) {
        blacklist.erase( trait_id( entry ) );
    }
}

bool mutation_branch::trait_is_blacklisted( const trait_id &tid )
{
    return mutation_group_catalog().trait_blacklist.count( tid );
}

void mutation_branch::load_trait_migration( const JsonObject &jo )
{
    // First, load the target
    trait_id target;
    jo.read( "id", target );

    // Then, populate the replacement
    trait_replacement replacement;

    if( jo.has_string( "proficiency" ) ) {
        jo.read( "proficiency", replacement.prof );
    } else if( jo.has_string( "trait" ) ) {
        trait_and_var dat;
        jo.read( "trait", dat.trait );
        jo.read( "variant", dat.variant, "" );
        replacement.trait = dat;
    } else if( !jo.has_bool( "remove" ) || !jo.get_bool( "remove" ) ) {
        jo.throw_error( "Specified migration for trait " + target.str() +
                        ", but did not specify how to migrate!" );
    }

    mutation_group_catalog().trait_migrations[ target ] = replacement;
}

const trait_replacement &mutation_branch::trait_migration( const trait_id &tid )
{
    if( const auto *state = DynamicDataLoader::get_instance()
                            .find_domain_state<ccb::domains::registries::mutation_group_catalog_state>() ) {
        auto it = state->trait_migrations.find( tid );
        if( it != state->trait_migrations.end() ) {
            return it->second;
        }
    }

    return trait_migration_remove;
}

void ccb::domains::registries::refresh_mutation_registry_cache()
{
    mutations_category.clear();
    for( const mutation_branch &branch : mutation_branch::get_all() ) {
        for( const mutation_category_id &cat : branch.category ) {
            mutations_category[cat].emplace_back( branch.id );
        }
        // Don't include dummy mutations for the ANY category, since they have a very specific use case
        // Otherwise, the system will prioritize them
        if( !branch.dummy ) {
            mutations_category[mutation_category_ANY].emplace_back( branch.id );
        }
    }
}

void mutation_branch::finalize_trait_blacklist()
{
    for( const auto &trait : mutation_group_catalog().trait_blacklist ) {
        if( !trait.is_valid() ) {
            debugmsg( "trait on blacklist %s does not exist", trait.c_str() );
        }
    }
}

void mutation_branch::load_trait_group( const JsonObject &jsobj )
{
    const trait_group::Trait_group_tag group_id( jsobj.get_string( "id" ) );
    const std::string subtype = jsobj.get_string( "subtype", "old" );
    load_trait_group( jsobj, group_id, subtype );
}

void ccb::domains::registries::insert_platform_trait_group(
    const std::string &id,
    const std::vector<PlatformTraitGroupEntry> &entries )
{
    auto group = make_shared_fast<Trait_group_collection>( 100 );
    for( const PlatformTraitGroupEntry &entry : entries ) {
        if( entry.group ) {
            group->add_group_entry( trait_group::Trait_group_tag( entry.id ),
                                    static_cast<int>( entry.weight ) );
        } else {
            group->add_trait_entry( trait_id( entry.id ), entry.variant,
                                    static_cast<int>( entry.weight ) );
        }
    }
    mutation_group_catalog().trait_groups[trait_group::Trait_group_tag( id )] = std::move( group );
}

void ccb::domains::registries::erase_platform_trait_group(
    const std::string &id )
{
    mutation_group_catalog().trait_groups.erase( trait_group::Trait_group_tag( id ) );
}

static Trait_group &make_group_or_throw( const trait_group::Trait_group_tag &gid,
        bool is_collection )
{
    auto &groups = mutation_group_catalog().trait_groups;
    // NOTE: If the gid is already in the map, emplace will just return an iterator to it
    auto found = ( is_collection
                   ? groups.emplace( gid, make_shared_fast<Trait_group_collection>( 100 ) )
                   : groups.emplace( gid, make_shared_fast<Trait_group_distribution>( 100 ) ) ).first;
    // Evidently, making the collection/distribution separation better has made the code for this check worse.
    if( is_collection ) {
        if( found->second->is_distribution_group() ) {
            throw std::runtime_error( string_format(
                                          R"("mutation group "%s" already defined with type "distribution")", gid.str() ) );
        }
    } else {
        if( found->second->is_collection_group() ) {
            throw std::runtime_error( string_format(
                                          R"("mutation group "%s" already defined with type "collection")", gid.str() ) );
        }
    }
    return *found->second;
}

void mutation_branch::load_trait_group( const JsonArray &entries,
                                        const trait_group::Trait_group_tag &gid, const bool is_collection )
{
    Trait_group &tg = make_group_or_throw( gid, is_collection );

    for( const JsonValue entry : entries ) {
        // Backwards-compatibility with old format ["TRAIT", 100]
        if( entry.test_array() ) {
            JsonArray subarr = entry.get_array();

            trait_id id( subarr.get_string( 0 ) );
            tg.add_entry( std::make_unique<Single_trait_creator>( id, "", subarr.get_int( 1 ) ) );
            // Otherwise load new format {"trait": ... } or {"group": ...}
        } else {
            JsonObject subobj = entry.get_object();
            add_entry( tg, subobj );
        }
    }
}

void mutation_branch::load_trait_group( const JsonObject &jsobj,
                                        const trait_group::Trait_group_tag &gid,
                                        const std::string &subtype )
{
    if( subtype != "distribution" && subtype != "collection" && subtype != "old" ) {
        jsobj.throw_error_at( "subtype", "unknown trait group type" );
    }

    Trait_group &tg = make_group_or_throw( gid, subtype == "collection" || subtype == "old" );

    // TODO: (sm) Looks like this makes the new code backwards-compatible with the old format. Great if so!
    if( subtype == "old" ) {
        for( JsonArray pair : jsobj.get_array( "traits" ) ) {
            tg.add_trait_entry( trait_id( pair.get_string( 0 ) ), "", pair.get_int( 1 ) );
        }
        return;
    }

    // TODO: (sm) Taken from item_factory.cpp almost verbatim. Ensure that these work!
    if( jsobj.has_member( "entries" ) ) {
        for( JsonObject subobj : jsobj.get_array( "entries" ) ) {
            add_entry( tg, subobj );
        }
    }
    if( jsobj.has_member( "traits" ) ) {
        for( const JsonValue entry : jsobj.get_array( "traits" ) ) {
            if( entry.test_string() ) {
                tg.add_trait_entry( trait_id( entry.get_string() ), "", 100 );
            } else if( entry.test_array() ) {
                JsonArray subtrait = entry.get_array();
                tg.add_trait_entry( trait_id( subtrait.get_string( 0 ) ), "", subtrait.get_int( 1 ) );
            } else {
                JsonObject subobj = entry.get_object();
                add_entry( tg, subobj );
            }
        }
    }
    if( jsobj.has_member( "groups" ) ) {
        for( const JsonValue entry : jsobj.get_array( "groups" ) ) {
            if( entry.test_string() ) {
                tg.add_group_entry( trait_group::Trait_group_tag( entry.get_string() ), 100 );
            } else if( entry.test_array() ) {
                JsonArray subtrait = entry.get_array();
                tg.add_group_entry( trait_group::Trait_group_tag( subtrait.get_string( 0 ) ),
                                    subtrait.get_int( 1 ) );
            } else {
                JsonObject subobj = entry.get_object();
                add_entry( tg, subobj );
            }
        }
    }
}

void mutation_branch::add_entry( Trait_group &tg, const JsonObject &obj )
{
    std::unique_ptr<Trait_group> subgroup_ptr;
    int probability = obj.get_int( "prob", 100 );
    JsonArray jarr;

    if( obj.has_member( "collection" ) ) {
        subgroup_ptr = std::make_unique<Trait_group_collection>( probability );
        jarr = obj.get_array( "collection" );
    } else if( obj.has_member( "distribution" ) ) {
        subgroup_ptr = std::make_unique<Trait_group_distribution>( probability );
        jarr = obj.get_array( "distribution" );
    }

    if( subgroup_ptr ) {
        for( const JsonObject job2 : jarr ) {
            add_entry( *subgroup_ptr, job2 );
        }
        tg.add_entry( std::move( subgroup_ptr ) );
        return;
    }

    std::unique_ptr<Trait_creation_data> ptr;

    if( obj.has_member( "trait" ) ) {
        trait_id id( obj.get_string( "trait" ) );
        std::string var;
        if( obj.has_member( "variant" ) ) {
            var = obj.get_string( "variant" );
        }
        ptr = std::make_unique<Single_trait_creator>( id, var, probability );
    } else if( obj.has_member( "group" ) ) {
        ptr = std::make_unique<Trait_group_creator>( trait_group::Trait_group_tag(
                    obj.get_string( "group" ) ),
                probability );
    }

    if( !ptr ) {
        return;
    }

    tg.add_entry( std::move( ptr ) );
}

shared_ptr_fast<Trait_group> mutation_branch::get_group( const
        trait_group::Trait_group_tag &gid )
{
    const auto &groups = mutation_group_catalog().trait_groups;
    auto found = groups.find( gid );
    return found != groups.end() ? found->second : nullptr;
}

std::vector<trait_group::Trait_group_tag> mutation_branch::get_all_group_names()
{
    const auto &groups = mutation_group_catalog().trait_groups;
    std::vector<trait_group::Trait_group_tag> rval;
    rval.reserve( groups.size() );
    for( const auto &group : groups ) {
        rval.push_back( group.first );
    }
    return rval;
}

bool mutation_category_is_valid( const mutation_category_id &cat )
{
    return mutation_group_catalog().mutation_category_traits.count( cat );
}

template<>
bool string_id<mutation_category_trait>::is_valid() const
{
    return mutation_group_catalog().mutation_category_traits.count( *this );
}

bool mutation_is_in_category( const trait_id &mut, const mutation_category_id &cat )
{
    return std::find( mutations_category[cat].begin(), mutations_category[cat].end(),
                      mut ) != mutations_category[cat].end();
}

void ccb::internal::mutation_data_split::reset_trait_groups_and_blacklist()
{
    mutations_category.clear();
    auto &catalog = mutation_group_catalog();
    catalog.trait_blacklist.clear();
    catalog.trait_groups.clear();
    catalog.trait_groups.emplace( Trait_group_EMPTY_GROUP,
                                  make_shared_fast<Trait_group_collection>( 100 ) );
}

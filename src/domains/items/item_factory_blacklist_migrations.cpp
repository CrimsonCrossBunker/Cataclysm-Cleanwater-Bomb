#include "domains/items/item_source.h"
#include "domains/iuse/iuse.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <variant>

#include "domains/items/ammo.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"
#include "item_core_internal.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"

bool item_is_blacklisted( const itype_id &id )
{
    return ccb::internal::item_core_split::shared_item_blacklist().blacklist.count( id );
}

void item_blacklist_t::rebuild( const std::vector<itype> &templates )
{
    blacklist.clear();
    std::set<itype_id> whitelist;
    for( const auto &[include, entries] : sub_blacklist ) {
        auto &target = include ? whitelist : blacklist;
        target.insert( entries.begin(), entries.end() );
    }
    if( !whitelist.empty() ) {
        for( const itype_id &id : blacklist ) {
            whitelist.erase( id );
        }
        blacklist.clear();
        for( const itype &type : templates ) {
            if( whitelist.count( type.id ) == 0 ) {
                blacklist.insert( type.id );
            }
        }
    }
}

void item_blacklist_t::clear()
{
    blacklist.clear();
    sub_blacklist.clear();
    finalized = false;
}

static const migration *item_template_migration( const std::vector<migration> &entries )
{
    const migration *result = nullptr;
    for( const migration &entry : entries ) {
        if( entry.from_variant ) {
            continue;
        }
        if( result != nullptr ) {
            return nullptr;
        }
        result = &entry;
    }
    return result;
}

bool Item_factory::has_template_migration( const itype_id &id ) const
{
    const auto found = migrations.find( id );
    if( found == migrations.end() ) {
        return false;
    }
    const migration *entry = item_template_migration( found->second );
    return entry != nullptr && ccb::internal::item_core_split::template_list_contains( entry->replace );
}

void Item_factory::finalize_item_blacklist()
{
    ccb::internal::item_core_split::shared_item_blacklist().rebuild( item_factory.get_all() );
    ccb::internal::item_core_split::shared_item_blacklist().finalized = true;

    for( const itype_id &blackout :
         ccb::internal::item_core_split::shared_item_blacklist().blacklist ) {
        auto candidate = ccb::internal::item_core_split::find_template_list_const( blackout );
        if( !candidate.has_value() ) {
            debugmsg( "item on blacklist %s does not exist", blackout.c_str() );
            continue;
        }

        for( std::pair<const item_group_id, std::unique_ptr<Item_spawn_data>> &g : m_template_groups ) {
            g.second->remove_item( blackout );
        }

        // remove any blacklisted items from requirements
        for( const std::pair<const requirement_id, requirement_data> &r : requirement_data::all() ) {
            const_cast<requirement_data &>( r.second ).blacklist_item( blackout );
        }

        // remove any recipes used to craft the blacklisted item
        recipe_dictionary::delete_if( [&blackout]( const recipe & r ) {
            return r.result() == blackout;
        } );
    }
    for( const vehicle_prototype &const_prototype : vehicles::get_all_prototypes() ) {
        vehicle_prototype &prototype = const_cast<vehicle_prototype &>( const_prototype );
        for( vehicle_item_spawn &vis : prototype.item_spawns ) {
            auto &vec = vis.item_ids;
            auto is_blacklisted = []( const std::pair<itype_id, std::string> &pair ) {
                return item_is_blacklisted( pair.first );
            };
            const auto iter = std::remove_if( vec.begin(), vec.end(), is_blacklisted );
            vec.erase( iter, vec.end() );
        }
    }

    // Construct a map for batch item replace
    std::unordered_map<itype_id, itype_id> replacements;
    for( const std::pair<const itype_id, std::vector<migration>> &migrate : migrations ) {
        const migration *valid = item_template_migration( migrate.second );
        if( valid == nullptr ) {
            continue;
        }
        if( !ccb::internal::item_core_split::template_list_contains( valid->replace ) ) {
            // Errors for missing item templates will be reported below
            continue;
        }
        replacements[migrate.first] = valid->replace;
    }
    // Replace items in item template groups
    for( std::pair<const item_group_id, std::unique_ptr<Item_spawn_data>> &g : m_template_groups ) {
        g.second->replace_items( replacements );
    }
    // Replace templates in recipe/part/etc. requirements
    for( const std::pair<const requirement_id, requirement_data> &r : requirement_data::all() ) {
        const_cast<requirement_data &>( r.second ).replace_items( replacements );
    }

    for( const std::pair<const itype_id, std::vector<migration>> &migrate : migrations ) {
        const migration *parent = nullptr;
        for( const migration &migrant : migrate.second ) {
            if( !ccb::internal::item_core_split::template_list_contains( migrant.replace ) ) {
                debugmsg( "Replacement item (%s) for migration %s does not exist", migrant.replace.str(),
                          migrate.first.c_str() );
                continue;
            }
            // The rest of this only applies to blanket migrations
            // Not migrations looking for a particular variant
            if( migrant.from_variant ) {
                continue;
            }
            if( parent != nullptr ) {
                debugmsg( "Multiple non-variant migrations specified for %s", migrate.first.str() );
            }
            parent = &migrant;
        }
        // Only variant migrations exist, abort
        if( parent == nullptr ) {
            continue;
        }

        // remove any recipes used to craft the migrated item
        // if there's a valid recipe, it will be for the replacement
        recipe_dictionary::delete_if( [&migrate]( const recipe & r ) {
            return !r.obsolete && r.result() == migrate.first;
        } );

        // If the default ammo of an ammo_type gets migrated, we migrate all guns using that ammo
        // type to the ammo type of whatever that default ammo was migrated to.
        // To do that we need to store a map of ammo to the migration replacement thereof.
        auto maybe_ammo = ccb::internal::item_core_split::find_template_list_const( migrate.first );
        // If the itype_id is valid and the itype has ammo data
        if( maybe_ammo.has_value() && maybe_ammo->get().ammo ) {
            auto replacement = ccb::internal::item_core_split::find_template_list_const( parent->replace );
            if( replacement->get().ammo ) {
                migrated_ammo.emplace( migrate.first, replacement->get().ammo->type );
            } else {
                debugmsg( "Replacement item %s for migrated ammo %s is not ammo.",
                          parent->replace.str(), migrate.first.str() );
            }
        }

        // migrate magazines as well
        auto maybe_mag = ccb::internal::item_core_split::find_template_list_const( migrate.first );
        if( maybe_mag.has_value() && maybe_mag->get().magazine ) {
            auto replacement = ccb::internal::item_core_split::find_template_list_const( parent->replace );
            if( replacement->get().magazine ) {
                migrated_magazines.emplace( migrate.first, parent->replace );
            } else {
                debugmsg( "Replacement item %s for migrated magazine %s is not a magazine.",
                          parent->replace.str(), migrate.first.str() );
            }
        }
    }
    for( const vehicle_prototype &const_prototype : vehicles::get_all_prototypes() ) {
        vehicle_prototype &prototype = const_cast<vehicle_prototype &>( const_prototype );
        for( vehicle_item_spawn &vis : prototype.item_spawns ) {
            for( std::pair<itype_id, std::string> &spawn_pair : vis.item_ids ) {
                itype_id &type_to_spawn = spawn_pair.first;
                std::map<itype_id, std::vector<migration>>::iterator replacement =
                    migrations.find( type_to_spawn );
                if( replacement == migrations.end() ) {
                    continue;
                }
                const migration *parent = nullptr;
                for( const migration &migrant : replacement->second ) {
                    if( !ccb::internal::item_core_split::template_list_contains( migrant.replace ) ) {
                        // Error reported above
                        continue;
                    }
                    // The rest of this only applies to blanket migrations
                    // Not migrations looking for a particular variant
                    if( migrant.from_variant ) {
                        continue;
                    }
                    if( parent != nullptr ) {
                        // Error reported above
                        parent = nullptr;
                        break;
                    }
                    parent = &migrant;
                }
                if( parent == nullptr ) {
                    continue;
                }
                type_to_spawn = parent->replace;
            }
        }
    }
}

void Item_factory::load_item_blacklist( const JsonObject &json )
{
    bool whitelist = json.get_bool( "whitelist" );
    std::set<itype_id> tmp_blacklist;
    json.read( "items", tmp_blacklist, true );
    ccb::internal::item_core_split::shared_item_blacklist().sub_blacklist.emplace_back( whitelist,
            tmp_blacklist );
}

std::size_t ccb::domains::registries::platform_item_blacklist_count()
{
    return ccb::internal::item_core_split::shared_item_blacklist().sub_blacklist.size();
}

void ccb::domains::registries::insert_platform_item_blacklist(
    const ccb::domains::registries::PlatformBlacklistData &value )
{
    std::set<itype_id> entries;
    for( const std::string &entry : value.entries ) {
        entries.insert( itype_id( entry ) );
    }
    ccb::internal::item_core_split::shared_item_blacklist().sub_blacklist.emplace_back( value.whitelist,
            entries );
}

void ccb::domains::registries::truncate_platform_item_blacklist(
    const std::size_t count )
{
    if( count > ccb::internal::item_core_split::shared_item_blacklist().sub_blacklist.size() ) {
        return;
    }
    ccb::internal::item_core_split::shared_item_blacklist().sub_blacklist.resize( count );
    if( ccb::internal::item_core_split::shared_item_blacklist().finalized ) {
        ccb::internal::item_core_split::shared_item_blacklist().rebuild(
            item_controller->get_generic_factory().get_all() );
    }
}

void Item_factory::add_migration( const migration &m )
{
    const auto load_position = []( const std::string_view source ) {
        return DynamicDataLoader::get_instance().source_load_order( source );
    };
    const auto position = load_position( m.source );
    auto &entries = migrations[m.id];
    if( m.from_variant ) {
        // The native reader takes the first migration matching a saved variant.
        const auto next = std::find_if( entries.begin(), entries.end(),
        [&load_position, &position]( const migration & old ) {
            return old.from_variant && load_position( old.source ) > position;
        } );
        entries.insert( next, m );
        return;
    }

    const auto blanket = std::find_if( entries.begin(), entries.end(), []( const migration & old ) {
        return !old.from_variant;
    } );
    if( blanket == entries.end() ) {
        entries.push_back( m );
    } else if( load_position( blanket->source ) <= position ) {
        *blanket = m;
    }
}

void Item_factory::load_migration( const JsonObject &jo, const std::string_view source )
{
    migration m;
    m.source = source;
    optional( jo, false, "replace", m.replace );
    optional( jo, false, "variant", m.variant );
    optional( jo, false, "from_variant", m.from_variant );
    optional( jo, false, "flags", m.flags );
    optional( jo, false, "charges", m.charges, 0 );
    optional( jo, false, "contents", m.contents );
    optional( jo, false, "sealed", m.sealed, true );
    optional( jo, false, "reset_item_vars", m.reset_item_vars, false );

    std::vector < itype_id > ids;
    if( jo.has_string( "id" ) ) {
        ids.resize( 1 );
        jo.read( "id", ids[0], true );
    } else if( jo.has_array( "id" ) ) {
        jo.read( "id", ids, true );
    } else {
        jo.throw_error( "`id` of `MIGRATION` is neither string nor array" );
    }
    for( const itype_id &id : ids ) {
        if( m.replace && m.replace == id ) {
            jo.throw_error( string_format( "`MIGRATION` attempting to replace entity with itself: %s",
                                           id.str() ) );
        }
        m.id = id;
        add_migration( m );
    }
}

bool migration::content::operator==( const content &rhs ) const
{
    return id == rhs.id && count == rhs.count;
}

void migration::content::deserialize( const JsonObject &jsobj )
{
    jsobj.get_member( "id" ).read( id );
    jsobj.get_member( "count" ).read( count );
}

itype_id Item_factory::migrate_id( const itype_id &id )
{
    auto iter = migrations.find( id );
    if( iter == migrations.end() ) {
        return id;
    }
    const migration *parent = nullptr;
    for( const migration &m : iter->second ) {
        // from-variant migrations do not apply to itypes
        if( m.from_variant ) {
            continue;
        }
        parent = &m;
        break;
    }
    return parent != nullptr ? parent->replace : id;
}

static void apply_migration( const migration *migrant, item &obj )
{
    if( migrant->reset_item_vars ) {
        ccb::domains::items::clear_vars( obj );
        for( const auto &pair : migrant->replace.obj().item_variables ) {
            obj.set_var( pair.first, pair.second ) ;
        }
    }
    for( const std::string &f : migrant->flags ) {
        obj.set_flag( flag_id( f ) );
    }
    if( migrant->charges > 0 ) {
        obj.charges = migrant->charges;
    }

    if( migrant->from_variant ) {
        ccb::domains::items::clear_itype_variant( obj );
    }
    ccb::domains::items::set_itype_variant( obj,  migrant->variant );

    for( const migration::content &it : migrant->contents ) {
        int count = it.count;
        item content( it.id, ccb::domains::items::birthday( obj ), 1 );
        if( content.count_by_charges() ) {
            content.charges = count;
            count = 1;
        }
        for( ; count > 0; --count ) {
            if( !obj.put_in( content, pocket_type::CONTAINER ).success() ) {
                obj.put_in( content, pocket_type::MIGRATION );
            }
        }
    }

    if( !migrant->contents.empty() && migrant->sealed ) {
        ccb::domains::items::seal( obj );
    }
}

void Item_factory::migrate_item( const itype_id &id, item &obj )
{
    auto iter = migrations.find( id );
    if( iter == migrations.end() ) {
        return;
    }
    bool convert = false;
    const migration *migrant = nullptr;
    for( const migration &m : iter->second ) {
        if( m.from_variant && ccb::domains::items::has_itype_variant( obj ) && ccb::domains::items::itype_variant( obj ).id == *m.from_variant ) {
            migrant = &m;
            // This is not the variant that the item has already been convert to
            // So we'll convert it again.
            convert = true;
            break;
        }
        // When we find a migration that doesn't care about variants, keep it around
        if( !m.from_variant ) {
            migrant = &m;
        }
    }
    if( migrant == nullptr ) {
        return;
    }

    if( convert ) {
        obj.convert( migrant->replace );
    }

    apply_migration( migrant, obj );
}

void Item_factory::migrate_item_from_variant( item &obj, const std::string &from_variant )
{
    auto iter = migrations.find( obj.typeId() );
    if( iter == migrations.end() ) {
        return;
    }
    for( const migration &m : iter->second ) {
        if( !m.from_variant.has_value() || m.from_variant.value() != from_variant ) {
            continue;
        }
        obj.convert( m.replace );
        apply_migration( &m, obj );
        break;
    }
}

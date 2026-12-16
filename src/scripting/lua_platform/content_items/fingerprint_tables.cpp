#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void hash_item_group_entries( const std::vector<item_group_entry_definition_data> &entries,
                              std::uint64_t &state )
{
    for( const auto &e : entries ) {
        if( e.event != holiday::none ) {
            hash_part( state, "event" );
            hash_part( state, io::enum_to_string( e.event ) );
        }
        if( e.subgroup ) {
            hash_part( state, *e.subgroup == Item_group::G_COLLECTION ? "collection" : "distribution" );
            hash_part( state, std::to_string( e.probability ) );
            hash_part( state, std::to_string( e.children.size() ) );
            hash_item_group_entries( e.children, state );
            continue;
        }
        hash_part( state, e.group ? "group" : "item" );
        hash_part( state, e.id );
        hash_part( state, std::to_string( e.probability ) );
        hash_part( state, e.variant );
        if( e.variant_specified && e.variant.empty() ) {
            hash_part( state, "explicit_empty_variant" );
        }
        if( e.count_specified && e.count_min == 1 && e.count_max == 1 ) {
            hash_part( state, "explicit_single_count" );
        }
        hash_part( state, std::to_string( e.count_min ) );
        hash_part( state, std::to_string( e.count_max ) );
        hash_part( state, std::to_string( e.charges_min ) );
        hash_part( state, std::to_string( e.charges_max ) );
        if( e.charges_specified && e.charges_min == -1 && e.charges_max == -1 ) {
            hash_part( state, "explicit_default_charges" );
        }
        if( e.wrapper_variant ) {
            hash_part( state, "wrapper_variant" );
            hash_part( state, *e.wrapper_variant );
        }
        if( e.sealed ) {
            hash_part( state, *e.sealed ? "sealed" : "unsealed" );
        }
        if( e.active ) {
            hash_part( state, *e.active ? "active" : "inactive" );
        }
        hash_part( state, e.container ? ( e.container->group ? "container_group" :
                                          "container" ) : "default_container" );
        hash_part( state, e.container ? e.container->id : "" );
        if( e.ammo ) {
            hash_part( state, e.ammo->group ? "ammo_group" : "ammo_item" );
            hash_part( state, e.ammo->id );
        }
        if( e.artifact ) {
            hash_part( state, "artifact" );
            hash_part( state, e.artifact->id.str() );
            hash_part( state, std::to_string( e.artifact->rules.power_level ) );
            hash_part( state, std::to_string( e.artifact->rules.max_attributes ) );
            hash_part( state, std::to_string( e.artifact->rules.max_negative_power ) );
            hash_part( state, e.artifact->rules.resonant ? "resonant" : "ordinary" );
        }
        for( const std::string &flag : e.flags ) {
            hash_part( state, "flag" );
            hash_part( state, flag );
        }
        for( const std::string &component : e.components ) {
            hash_part( state, "component" );
            hash_part( state, component );
        }
        if( e.variables ) {
            hash_part( state, "variables" );
            hash_part( state, std::to_string( e.variables->size() ) );
            for( const auto &[key, value] : *e.variables ) {
                std::ostringstream encoded;
                JsonOut out( encoded, false );
                value.serialize( out );
                hash_part( state, key );
                hash_part( state, encoded.str() );
            }
        }
        hash_part( state, e.wrapper ? "wrapper" : "no_wrapper" );
        hash_part( state, e.wrapper.value_or( "" ) );
        if( e.damage ) {
            hash_part( state, "damage" );
            hash_part( state, std::to_string( e.damage->first ) );
            hash_part( state, std::to_string( e.damage->second ) );
        }
        if( e.dirt ) {
            hash_part( state, "dirt" );
            hash_part( state, std::to_string( e.dirt->first ) );
            hash_part( state, std::to_string( e.dirt->second ) );
        }
        if( !e.contents.empty() ) {
            hash_part( state, "contents" );
            hash_part( state, std::to_string( e.contents.size() ) );
            for( const auto &child : e.contents ) {
                hash_part( state, child.group ? "group" : "item" );
                hash_part( state, child.id );
            }
        }
    }
}

void hash_item_groups( const std::vector<item_group_registration> &item_groups,
                       std::uint64_t &state )
{
    for( const auto &entry : item_groups ) {
        const auto &v = *entry.definition;
        hash_part( state, "item_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, v.id );
        hash_part( state, v.kind );
        hash_part( state, std::to_string( v.with_ammo ) );
        hash_part( state, std::to_string( v.with_magazine ) );
        if( v.container ) {
            hash_part( state, "container" );
            hash_part( state, *v.container );
            if( v.container_variant ) {
                hash_part( state, "container_variant" );
                hash_part( state, *v.container_variant );
            }
            hash_part( state, io::enum_to_string( v.overflow ) );
        }
        if( !v.sealed ) {
            hash_part( state, "unsealed" );
        }
        hash_item_group_entries( v.entries, state );
    }
}

void hash_requirements( const std::vector<requirement_registration> &requirements,
                        std::uint64_t &state )
{
    const auto hash_groups = [&state]( const requirement_definition_data & source ) {
        for( const auto &g : source.components ) {
            hash_part( state, "components" );
            for( const auto &e : g ) {
                hash_part( state, e.id );
                hash_part( state, std::to_string( e.count ) );
                hash_part( state, e.requirement ? "requirement" : "item" );
            }
        }
        for( const auto &g : source.tools ) {
            hash_part( state, "tools" );
            for( const auto &e : g ) {
                hash_part( state, e.id );
                hash_part( state, std::to_string( e.count ) );
                hash_part( state, e.requirement ? "requirement" : "item" );
            }
        }
        for( const auto &g : source.qualities ) {
            hash_part( state, "qualities" );
            for( const auto &e : g ) {
                hash_part( state, e.id );
                hash_part( state, std::to_string( e.level ) );
                hash_part( state, std::to_string( e.count ) );
            }
        }
    };
    for( const auto &entry : requirements ) {
        const auto &v = *entry.definition;
        hash_part( state, "requirement" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, v.id );
        hash_part( state, v.name );
        hash_part( state, v.merge ? "merge" : "whole" );
        hash_groups( v );
        if( v.alternatives ) {
            hash_part( state, "alternatives" );
            hash_groups( *v.alternatives );
        }
    }
}

template<typename RecipeEntry>
void hash_recipe_group_entry( const RecipeEntry &r, std::uint64_t &state )
{
    hash_part( state, r.id );
    hash_part( state, r.description );
    for( const auto &t : r.terrains ) {
        hash_part( state, t.overmap_terrain );
        hash_part( state, t.match_type );
        for( const auto &[p, values] : t.parameters ) {
            hash_part( state, p );
            for( const auto &value : values ) {
                hash_part( state, value );
            }
        }
    }
}

void hash_recipe_groups( const std::vector<recipe_group_registration> &recipe_groups,
                         std::uint64_t &state )
{
    for( const auto &entry : recipe_groups ) {
        const auto &v = *entry.definition;
        hash_part( state, "recipe_group" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, v.id );
        hash_part( state, v.building_type );
        for( const auto &r : v.recipes ) {
            hash_recipe_group_entry( r, state );
        }
    }
}

} // namespace

void items_content_transaction::impl::append_fingerprint_table_phase(
    const items_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    switch( phase ) {
        case items_content_fingerprint_phase::item_groups:
            hash_item_groups( item_groups, state );
            break;
        case items_content_fingerprint_phase::requirements:
            hash_requirements( requirements, state );
            break;
        case items_content_fingerprint_phase::recipe_groups:
            hash_recipe_groups( recipe_groups, state );
            break;
        default:
            break;
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

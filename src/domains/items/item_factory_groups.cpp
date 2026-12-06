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

#include "sim/world/world_runtime.h"
static const item_category_id item_category_veh_parts( "veh_parts" );

template<typename T>
static bool load_min_max( std::pair<T, T> &pa, const JsonObject &obj, const std::string &name )
{
    bool result = false;
    if( obj.has_array( name ) ) {
        // An array means first is min, second entry is max. Both are mandatory.
        JsonArray arr = obj.get_array( name );
        result |= arr.read_next( pa.first );
        result |= arr.read_next( pa.second );
    } else {
        // Not an array, should be a single numeric value, which is set as min and max.
        result |= obj.read( name, pa.first );
        result |= obj.read( name, pa.second );
    }
    result |= obj.read( name + "-min", pa.first );
    result |= obj.read( name + "-max", pa.second );
    return result;
}

namespace io
{
template < >
std::string enum_to_string < encumbrance_modifier > ( encumbrance_modifier data )
{
    switch( data ) {
        case encumbrance_modifier::IMBALANCED:
            return "IMBALANCED";
        case encumbrance_modifier::RESTRICTS_NECK:
            return "RESTRICTS_NECK";
        case encumbrance_modifier::WELL_SUPPORTED:
            return "WELL_SUPPORTED";
        case encumbrance_modifier::NONE:
            return "NONE";
        case encumbrance_modifier::last:
            break;
    }
    cata_fatal( "Invalid encumbrance descriptor" );
}
} // namespace io

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<link_state>( link_state data )
{
    switch( data ) {
        case link_state::no_link:
            return "no_link";
        case link_state::needs_reeling:
            return "needs_reeling";
        case link_state::automatic:
            return "automatic";
        case link_state::vehicle_port:
            return "vehicle_port";
        case link_state::vehicle_battery:
            return "vehicle_battery";
        case link_state::vehicle_tow:
            return "vehicle_tow";
        case link_state::bio_cable:
            return "bio_cable";
        case link_state::ups:
            return "ups";
        case link_state::solarpack:
            return "solarpack";
        case link_state::last:
            break;
    }
    cata_fatal( "Invalid link_state" );
}

template<>
std::string enum_to_string<item_display_type>( item_display_type data )
{
    switch( data ) {
        case item_display_type::DEFAULT:
            return "DEFAULT";
        case item_display_type::BY_WEIGHT:
            return "BY_WEIGHT";
        case item_display_type::BY_VOLUME:
            return "BY_VOLUME";
        case item_display_type::BY_LENGTH:
            return "BY_LENGTH";
        case item_display_type::LAST:
            break;
    }
    cata_fatal( "Invalid item_display_type" );
}

} // namespace io

void itype::replace_material( const material_id &original, const material_id &replacement )
{
    const units::mass original_weight = weight;
    const int mat_portion = materials[original];

    // make repairs_with act the same way
    if( !repairs_with.empty() ) {
        const auto iter = repairs_with.find( original );
        if( iter != repairs_with.end() ) {
            repairs_with.erase( iter );
            repairs_with.insert( replacement );
        }
    }

    // material is defined
    if( mat_portion != 0 ) {
        double mat_percent = static_cast < double >( mat_portion ) / static_cast < double >
                             ( mat_portion_total );

        // add the portion for the replaced material
        materials[replacement] += mat_portion;

        // delete the old data
        materials.erase( original );

        if( original.is_valid() && replacement.is_valid() ) {
            float density_percent = replacement->density() / original->density();

            // change the weight relative
            units::mass material_weight = original_weight * mat_percent;
            units::mass weight_dif = material_weight * density_percent - material_weight;

            weight += weight_dif;
        } else {
            ccb::internal::item_core_split::pending_material_weight_adjustments()[id].push_back( { original, replacement, mat_percent } );
        }
    }

    // update the armor defs
    if( armor ) {
        for( armor_portion_data &data : armor->sub_data ) {
            std::vector < part_material >::iterator entry;
            do {
                entry = std::find_if( data.materials.begin(),
                data.materials.end(), [original]( const part_material & pm ) {
                    return pm.id == original;
                } );

                if( entry != data.materials.end() ) {
                    entry->id = replacement;
                }

            } while( entry != data.materials.end() );
        }
    }
}

void itype::set_degradation_multiplier( float multiplier )
{
    // TODO: remove condition once degradation is ready to be applied to all items
    if( count_by_charges() || category_force != item_category_veh_parts ||
        !options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                            "VEHICLE_DEGRADATION_WHEN_DAMAGE" ) ) {
        multiplier = 0.0f;
    }
    if( ( multiplier * damage_max_ ) <= 0.5f ) {
        degrade_increments_ = 0;
    } else {
        const float adjusted_inc = std::max( degrade_increments_ / multiplier, 1.0f );
        degrade_increments_ = std::isnan( adjusted_inc ) ? 0 : std::round( adjusted_inc );
    }
}

static std::string to_string( Item_group::Type t )
{
    switch( t ) {
        case Item_group::Type::G_COLLECTION:
            return "collection";
        case Item_group::Type::G_DISTRIBUTION:
            return "distribution";
    }

    return "BUGGED";
}

static Item_spawn_data *make_group_or_throw(
    const item_group_id &group_id, std::unique_ptr < Item_spawn_data > &isd, Item_group::Type t,
    int ammo_chance, int magazine_chance, const std::string &context )
{
    const std::optional<bool> existing_collection =
        isd ? isd->is_collection_group() : std::nullopt;
    if( !existing_collection ) {
        auto ig = std::make_unique<Item_group>( t, 100, ammo_chance, magazine_chance, context );
        Item_spawn_data *ptr = ig.get();
        isd = std::move( ig );
        return ptr;
    } else if( *existing_collection != ( t == Item_group::Type::G_COLLECTION ) ) {
        const Item_group::Type existing_type = *existing_collection ?
                                               Item_group::Type::G_COLLECTION :
                                               Item_group::Type::G_DISTRIBUTION;
        throw std::runtime_error(
            "item group \"" + group_id.str() + "\" already defined with type \"" +
            to_string( existing_type ) + "\"" );
    }
    return isd.get();
}

template < typename T >
static bool load_str_arr( std::vector < T > &arr, const JsonObject &obj, std::string_view name )
{
    if( obj.has_array( name ) ) {
        for( const std::string str : obj.get_array( name ) ) {
            arr.emplace_back( str );
        }
        return true;
    }
    return false;
}

bool Item_factory::load_sub_ref( std::unique_ptr < Item_spawn_data > &ptr, const JsonObject &obj,
                                 const std::string &name, const Item_spawn_data &parent )
{
    const std::string iname( name + "-item" );
    const std::string gname( name + "-group" );

    // pair.second is true for groups, false for items
    std::vector < std::pair < std::string, bool> > entries;
    const int prob = 100;

    auto get_array = [&obj, &name, &entries]( const std::string & arr_name, const bool isgroup ) {
        if( !obj.has_array( arr_name ) ) {
            return;
        } else if( name != "contents" ) {
            obj.throw_error( string_format( "You can't use an array for '%s'", arr_name ) );
        }
        for( const std::string line : obj.get_array( arr_name ) ) {
            entries.emplace_back( line, isgroup );
        }
    };
    get_array( iname, false );
    get_array( gname, true );

    if( obj.has_member( name ) ) {
        obj.throw_error( string_format( "This has been a TODO: since 2014.  Use '%s' and/or '%s' instead.",
                                        iname, gname ) );
    }
    if( obj.has_string( iname ) ) {
        entries.emplace_back( obj.get_string( iname ), false );
    }
    if( obj.has_string( gname ) ) {
        entries.emplace_back( obj.get_string( gname ), true );
    }

    const std::string subcontext = name + " of " + parent.context();

    if( entries.size() > 1 && name != "contents" ) {
        obj.throw_error( string_format( "You can only use one of '%s' and '%s'", iname, gname ) );
    } else if( entries.size() == 1 ) {
        const Single_item_creator::Type type = entries.front().second ?
                                               Single_item_creator::Type::S_ITEM_GROUP :
                                               Single_item_creator::Type::S_ITEM;
        Single_item_creator *result =
            new Single_item_creator( entries.front().first, type, prob, subcontext );
        result->inherit_ammo_mag_chances( parent.group_ammo_chance(), parent.group_magazine_chance() );
        ptr.reset( result );
        return true;
    } else if( entries.empty() ) {
        return false;
    }
    Item_group *result = new Item_group( Item_group::Type::G_COLLECTION, prob,
                                         parent.group_ammo_chance(),
                                         parent.group_magazine_chance(), subcontext );
    ptr.reset( result );
    for( const auto &elem : entries ) {
        if( elem.second ) {
            result->add_group_entry( item_group_id( elem.first ), prob );
        } else {
            result->add_item_entry( itype_id( elem.first ), prob );
        }
    }
    return true;
}

bool Item_factory::load_string( std::vector < std::string > &vec, const JsonObject &obj,
                                std::string_view name )
{
    bool result = false;
    std::string temp;

    if( obj.has_array( name ) ) {
        for( const std::string line : obj.get_array( name ) ) {
            result |= true;
            vec.push_back( line );
        }
    } else if( obj.has_member( name ) ) {
        result |= obj.read( name, temp );
        vec.push_back( temp );
    }

    return result;
}

void Item_factory::add_entry( Item_spawn_data &ig, const JsonObject &obj,
                              const std::string &context )
{
    std::unique_ptr < Item_group > gptr;
    int probability = obj.get_int( "prob", 100 );
    holiday event = obj.get_enum_value < holiday > ( "event", holiday::none );
    std::string subcontext = "entry within " + context;
    JsonArray jarr;
    if( obj.has_member( "collection" ) ) {
        gptr = std::make_unique < Item_group > ( Item_group::G_COLLECTION, probability,
                ig.group_ammo_chance(),
                ig.group_magazine_chance(), context, event );
        jarr = obj.get_array( "collection" );
    } else if( obj.has_member( "distribution" ) ) {
        gptr = std::make_unique < Item_group > ( Item_group::G_DISTRIBUTION, probability,
                ig.group_ammo_chance(),
                ig.group_magazine_chance(), context, event );
        jarr = obj.get_array( "distribution" );
    }
    if( gptr ) {
        for( const JsonObject job2 : jarr ) {
            add_entry( *gptr, job2, subcontext );
        }
        ig.add_entry( std::move( gptr ) );
        return;
    }

    std::unique_ptr < Single_item_creator > sptr;
    if( obj.has_member( "item" ) ) {
        sptr = std::make_unique < Single_item_creator > (
                   obj.get_string( "item" ), Single_item_creator::S_ITEM, probability, context, event );
    } else if( obj.has_member( "group" ) ) {
        sptr = std::make_unique < Single_item_creator > (
                   obj.get_string( "group" ), Single_item_creator::S_ITEM_GROUP, probability,
                   context, event );
    }
    if( !sptr ) {
        return;
    }

    if( obj.has_member( "artifact" ) ) {
        sptr->artifact = cata::make_value < Item_spawn_data::relic_generator > ();
        sptr->artifact->load( obj.get_object( "artifact" ) );
    }

    Item_modifier modifier;
    bool use_modifier = false;
    use_modifier |= load_min_max( modifier.damage, obj, "damage" );
    use_modifier |= load_min_max( modifier.dirt, obj, "dirt" );
    modifier.damage.first *= itype::damage_scale;
    modifier.damage.second *= itype::damage_scale;
    use_modifier |= load_min_max( modifier.charges, obj, "charges" );
    use_modifier |= load_min_max( modifier.count, obj, "count" );
    use_modifier |= load_sub_ref( modifier.ammo, obj, "ammo", ig );
    if( obj.has_string( "entry-wrapper" ) ) {
        sptr->container_item = itype_id( obj.get_string( "entry-wrapper" ) );
    }
    if( obj.has_object( "container-item" ) ) {
        JsonObject jo = obj.get_object( "container-item" );
        sptr->container_item = itype_id( jo.get_string( "item" ) );
        sptr->container_item_variant = jo.get_string( "variant" );
    } else {
        use_modifier |= load_sub_ref( modifier.container, obj, "container", ig );
    }
    if( obj.has_array( "components" ) ) {
        JsonArray ja = obj.get_array( "components" );
        std::vector < itype_id > made_of;
        for( JsonValue sub : ja ) {
            itype_id component = itype_id( sub );
            made_of.emplace_back( component );
        }
        sptr->components_items = made_of;
    }
    use_modifier |= load_sub_ref( modifier.contents, obj, "contents", ig );
    use_modifier |= load_str_arr( modifier.snippets, obj, "snippets" );
    if( obj.has_member( "sealed" ) ) {
        modifier.sealed = obj.get_bool( "sealed" );
        use_modifier = true;
    }
    if( obj.has_member( "active" ) ) {
        sptr->active = obj.get_bool( "active" );
    }
    std::vector < std::string > custom_flags;
    use_modifier |= load_string( custom_flags, obj, "custom-flags" );
    modifier.custom_flags.clear();
    for( const auto &cf : custom_flags ) {
        modifier.custom_flags.emplace_back( cf );
    }
    if( obj.has_member( "variant" ) ) {
        modifier.variant = obj.get_string( "variant" );
        use_modifier = true;
    }

    if( obj.has_array( "faults" ) ) {
        for( const JsonObject jo : obj.get_array( "faults" ) ) {
            int chance = jo.get_int( "chance", 100 );
            for( const JsonValue &ids : jo.get_array( "id" ) ) {
                modifier.faults.emplace_back( fault_id( ids ), chance );
            }
        }
        use_modifier = true;
    }

    if( obj.has_array( "variables" ) ) {
        for( const JsonObject jo : obj.get_array( "variables" ) ) {
            for( const JsonMember &jv : jo ) {
                diag_value dv;
                mandatory( jo, false, jv.name(), dv );
                modifier.item_vars.insert( { jv.name(), dv } );
            }
        }
        use_modifier = true;
    }

    if( use_modifier ) {
        sptr->modifier.emplace( std::move( modifier ) );
    }
    ig.add_entry( std::move( sptr ) );
}

// Load an item group from JSON
void Item_factory::load_item_group( const JsonObject &jsobj )
{
    const item_group_id group_id( jsobj.get_string( "id" ) );
    const std::string subtype = jsobj.get_string( "subtype", "old" );
    load_item_group( jsobj, group_id, subtype );
}

void Item_factory::load_item_group( const JsonArray &entries, const item_group_id &group_id,
                                    const bool is_collection, const int ammo_chance,
                                    const int magazine_chance, std::string context )
{
    if( context.empty() ) {
        context = group_id.str();
    }
    const Item_group::Type type = is_collection ? Item_group::G_COLLECTION : Item_group::G_DISTRIBUTION;
    std::unique_ptr < Item_spawn_data > &isd = m_template_groups[group_id];
    Item_spawn_data *const ig =
        make_group_or_throw( group_id, isd, type, ammo_chance, magazine_chance, context );

    for( const JsonObject subobj : entries ) {
        add_entry( *ig, subobj, "entry within " + ig->context() );
    }
}

void Item_factory::load_item_group( const JsonObject &jsobj, const item_group_id &group_id,
                                    const std::string &subtype, std::string context )
{
    if( context.empty() ) {
        context = group_id.str();
    }
    // Check if the copy-from target exists BEFORE we get a reference to it!
    // std::map's [] operator inserts a reference if one isn't found!
    const bool already_exists = m_template_groups.find( group_id ) != m_template_groups.end();
    std::unique_ptr < Item_spawn_data > &isd = m_template_groups[group_id];
    // If we copy-from, do copy-from
    // Otherwise, unconditionally overwrite
    if( jsobj.has_member( "copy-from" ) ) {
        const std::string target_grp_str = jsobj.get_string( "copy-from" );
        // We can only copy-from a group with the same id (for now)
        if( target_grp_str != group_id.str() ) {
            debugmsg( "Item group '%s' tries to copy from different group '%s'", group_id.str(),
                      target_grp_str );
            return;
        }
        if( !already_exists ) {
            debugmsg( "%1$s was unable to find item group %2$s to copy-from during loading.  Context: %3$s",
                      group_id.str(), target_grp_str, context );
        }
    } else {
        isd.reset();
    }

    Item_group::Type type = Item_group::G_COLLECTION;
    if( subtype == "old" || subtype == "distribution" ) {
        type = Item_group::G_DISTRIBUTION;
    } else if( subtype != "collection" ) {
        jsobj.throw_error_at( "subtype", "unknown item group type" );
    }
    Item_spawn_data *ig = make_group_or_throw( group_id, isd, type, jsobj.get_int( "ammo", 0 ),
                                                jsobj.get_int( "magazine", 0 ), context );

    // If it extends, read from the extends block (and extend our itemgroup)
    // Otherwise, read from the object into the fresh itemgroup
    // And don't read if it has copy-from because it will not handle that correctly.
    if( jsobj.has_member( "extend" ) ) {
        load_item_group_data( jsobj.get_object( "extend" ), ig, subtype );
    } else if( !jsobj.has_member( "copy-from" ) ) {
        load_item_group_data( jsobj, ig, subtype );
    }

    if( jsobj.has_string( "container-item" ) ) {
        ig->container_item = itype_id( jsobj.get_string( "container-item" ) );
    } else if( jsobj.has_member( "container-item" ) ) {
        JsonObject jo = jsobj.get_member( "container-item" );
        ig->container_item = itype_id( jo.get_string( "item" ) );
        ig->container_item_variant = jo.get_string( "variant" );
    }

    jsobj.read( "on_overflow", ig->on_overflow, false );
    if( jsobj.has_member( "sealed" ) ) {
        ig->sealed = jsobj.get_bool( "sealed" );
    }
}

void Item_factory::load_item_group_data( const JsonObject &jsobj, Item_spawn_data *ig,
        const std::string &subtype )
{
    if( subtype == "old" ) {
        for( const JsonValue entry : jsobj.get_array( "items" ) ) {
            if( entry.test_object() ) {
                JsonObject subobj = entry.get_object();
                std::string subcontext;
                if( subobj.has_string( "item" ) ) {
                    subcontext = "item " + subobj.get_string( "item" ) + " within " + ig->context();
                } else if( subobj.has_string( "group" ) ) {
                    subcontext = "group " + subobj.get_string( "group" ) + " within " + ig->context();
                } else if( subobj.has_member( "distribution" ) ) {
                    subcontext = "distribution within " + ig->context();
                } else if( subobj.has_member( "collection" ) ) {
                    subcontext = "collection within " + ig->context();
                } else {
                    debugmsg( "couldn't determine subcontext for " + subobj.str() );
                    subcontext = "item within " + ig->context();
                }
                add_entry( *ig, subobj, subcontext );
            } else {
                JsonArray pair = entry.get_array();
                ig->add_item_entry( itype_id( pair.get_string( 0 ) ), pair.get_int( 1 ) );
            }
        }
        return;
    }

    if( jsobj.has_member( "entries" ) ) {
        for( const JsonObject subobj : jsobj.get_array( "entries" ) ) {
            add_entry( *ig, subobj, "entry within " + ig->context() );
        }
    }
    if( jsobj.has_member( "items" ) ) {
        for( const JsonValue entry : jsobj.get_array( "items" ) ) {
            if( entry.test_string() ) {
                ig->add_item_entry( itype_id( entry.get_string() ), 100 );
            } else if( entry.test_array() ) {
                JsonArray subitem = entry.get_array();
                ig->add_item_entry( itype_id( subitem.get_string( 0 ) ), subitem.get_int( 1 ) );
            } else {
                JsonObject subobj = entry.get_object();
                add_entry( *ig, subobj, "item within " + ig->context() );
            }
        }
    }
    if( jsobj.has_member( "groups" ) ) {
        for( const JsonValue entry : jsobj.get_array( "groups" ) ) {
            if( entry.test_string() ) {
                ig->add_group_entry( item_group_id( entry.get_string() ), 100 );
            } else if( entry.test_array() ) {
                JsonArray subitem = entry.get_array();
                ig->add_group_entry( item_group_id( subitem.get_string( 0 ) ),
                                     subitem.get_int( 1 ) );
            } else {
                JsonObject subobj = entry.get_object();
                add_entry( *ig, subobj, "group within " + ig->context() );
            }
        }
    }
}

namespace io
{
template < >
std::string enum_to_string < phase_id > ( phase_id data )
{
    switch( data ) {
        // *INDENT-OFF*
        case phase_id::PNULL: return "null";
        case phase_id::LIQUID: return "liquid";
        case phase_id::SOLID: return "solid";
        case phase_id::GAS: return "gas";
        case phase_id::PLASMA: return "plasma";
        // *INDENT-ON*
        case phase_id::num_phases:
            break;
    }
    cata_fatal( "Invalid phase" );
}
} // namespace io

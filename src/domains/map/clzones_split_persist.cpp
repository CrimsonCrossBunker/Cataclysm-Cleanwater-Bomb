#include "domains/map/clzones.h"

#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones_split_internal.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_group.h"
#include "domains/systems/debug.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/identity_random.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/character/player_control.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/study_zone_ui.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_zone.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"

static const faction_id faction_your_followers( "your_followers" );

std::optional<std::string> zone_manager::query_name( const std::string &default_name ) const
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world(),
            ccb::protocol::ChoiceSpec::text_input(
                "clzones::query_name", _( "Zone name:" ), true, default_name ) );
    if( ans == nullptr || ans->cancelled ) {
        return std::nullopt;
    }
    return ans->text_value;
}

std::optional<zone_type_id> zone_manager::query_type( bool personal ) const
{
    const auto &types = get_types();

    // Copy zone types into an array and sort by name
    std::vector<std::pair<zone_type_id, zone_type>> types_vec;
    // only add personal functioning zones for personal
    if( personal ) {
        for( const auto &tmp : types ) {
            if( tmp.second.can_be_personal ) {
                types_vec.emplace_back( tmp );
            }
        }
    } else {
        std::copy_if( types.begin(), types.end(), std::back_inserter( types_vec ),
        []( std::pair<zone_type_id, zone_type> const & it ) {
            return !it.first.is_valid() || !it.first->hidden;
        } );
    }
    std::sort( types_vec.begin(), types_vec.end(),
    []( const std::pair<zone_type_id, zone_type> &lhs, const std::pair<zone_type_id, zone_type> &rhs ) {
        return localized_compare( lhs.second.name(), rhs.second.name() );
    } );

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( types_vec.size() );
    for( const auto &entry : types_vec ) {
        options.push_back( { entry.first.str(), entry.second.name(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world(),
            ccb::protocol::ChoiceSpec::select_one(
                "clzones::query_type", _( "Select zone type:" ), options ) );
    if( ans == nullptr || ans->cancelled ) {
        return {};
    }
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < types_vec.size() ) {
        return types_vec[*ans->selected_index].first;
    }
    if( !ans->selected_id.empty() ) {
        for( const auto &entry : types_vec ) {
            if( entry.first.str() == ans->selected_id ) {
                return entry.first;
            }
        }
    }
    return {};
}

void zone_manager::serialize( JsonOut &json ) const
{
    json.write( zones );
}

void zone_manager::deserialize( const JsonValue &jv )
{
    num_personal_zones = 0;
    jv.read( zones );
    for( auto it = zones.begin(); it != zones.end(); ) {
        const zone_type_id zone_type = it->get_type();

        if( !has_type( zone_type ) ) {
            it = zones.erase( it );
            debugmsg( "Invalid zone type: %s", zone_type.c_str() );
        } else if( it->get_faction() != faction_your_followers ) {
            it = zones.erase( it );
        } else {
            ++it;
        }
    }
    num_personal_zones = static_cast<int>( std::count_if( zones.begin(), zones.end(),
    []( const zone_data & zone ) {
        return zone.get_is_personal();
    } ) );
}

namespace
{
cata_path _savefile( const zone_manager &mgr, std::string const &suffix, bool player )
{
    if( player ) {
        return PATH_INFO::player_base_save_path( mgr.world() ) + string_format( ".zones%s.json", suffix );
    } else {
        return PATH_INFO::world_base_save_path( mgr.world() ) / string_format( "zones%s.json", suffix );
    }
}
} // namespace

bool zone_manager::save_zones( std::string const &suffix )
{
    cata_path const savefile = _savefile( *this, suffix, true );

    added_vzones.clear();
    changed_vzones.clear();
    removed_vzones.clear();
    save_world_zones( suffix );
    return write_to_file( savefile, [&]( std::ostream & fout ) {
        JsonOut jsout( fout );
        serialize( jsout );
    }, _( "zones date" ) );
}

void zone_manager::load_zones( std::string const &suffix )
{
    cata_path const savefile = _savefile( *this, suffix, true );

    const auto reader = [this]( const JsonValue & jv ) {
        deserialize( jv );
    };
    if( !read_from_file_optional_json( savefile, reader ) ) {
        // If no such file or failed to load, clear zones.
        num_personal_zones = 0;
        zones.clear();
    }
    load_world_zones( suffix );
    revert_vzones();
    added_vzones.clear();
    changed_vzones.clear();
    removed_vzones.clear();

    cache_data();
    cache_vzones();
}

bool zone_manager::save_world_zones( std::string const &suffix )
{
    cata_path const savefile = _savefile( *this, suffix, false );
    std::vector<zone_data> tmp;
    std::copy_if( zones.begin(), zones.end(), std::back_inserter( tmp ), []( const zone_data & z ) {
        return z.get_faction() != faction_your_followers;
    } );
    return write_to_file( savefile, [&]( std::ostream & fout ) {
        JsonOut jsout( fout );
        jsout.write( tmp );
    }, _( "zones date" ) );
}

void zone_manager::load_world_zones( std::string const &suffix )
{
    cata_path const savefile = _savefile( *this, suffix, false );
    std::vector<zone_data> tmp;
    read_from_file_optional_json( savefile, [&]( const JsonValue & jsin ) {
        jsin.read( tmp );
        for( auto it = tmp.begin(); it != tmp.end(); ) {
            const zone_type_id zone_type = it->get_type();
            if( !has_type( zone_type ) ) {
                it = tmp.erase( it );
                debugmsg( "Invalid zone type: %s", zone_type.c_str() );
            } else if( it->get_faction() == faction_your_followers ) {
                it = tmp.erase( it );
            } else {
                ++it;
            }
        }
        std::copy( tmp.begin(), tmp.end(), std::back_inserter( zones ) );
    } );
}

std::unique_ptr<talker> talker::create( zone_data &me )
{
    return std::make_unique<talker_zone>( &me );
}

std::unique_ptr<const_talker> talker::create( const zone_data &me )
{
    return std::make_unique<talker_zone_const>( &me );
}

std::unique_ptr<talker> talker::create( zone_data *me )
{
    return std::make_unique<talker_zone>( me );
}

namespace
{

// Recursively copy a JsonValue to a JsonOut stream.
// Uses get_member() to mark each field as visited, avoiding
// JsonObject destructor warnings about unread fields.
void copy_json_value( JsonOut &jsout, const JsonValue &jv )
{
    if( jv.test_object() ) {
        JsonObject jo = jv.get_object();
        jsout.start_object();
        for( const JsonMember &member : jo ) {
            std::string key = member.name();
            jsout.member( key );
            copy_json_value( jsout, jo.get_member( key ) );
        }
        jsout.end_object();
    } else if( jv.test_array() ) {
        JsonArray ja = jv.get_array();
        jsout.start_array();
        for( const JsonValue &elem : ja ) {
            copy_json_value( jsout, elem );
        }
        jsout.end_array();
    } else if( jv.test_null() ) {
        jsout.write_null();
    } else if( jv.test_bool() ) {
        jsout.write( jv.get_bool() );
    } else if( jv.test_int() ) {
        jsout.write( jv.get_int() );
    } else if( jv.test_float() ) {
        jsout.write( jv.get_float() );
    } else if( jv.test_string() ) {
        jsout.write( jv.get_string() );
    }
}

// Check whether a zone JSON object is a personal zone, marking all
// fields as visited to avoid JsonObject destructor warnings.
bool is_personal_zone( const JsonValue &entry )
{
    if( !entry.test_object() ) {
        return false;
    }
    JsonObject obj = entry.get_object();
    bool personal = false;
    if( obj.has_member( "is_personal" ) ) {
        personal = obj.get_member( "is_personal" ).get_bool();
    }
    // Mark all fields as visited
    for( const JsonMember &m : obj ) {
        obj.get_member( m.name() );
    }
    return personal;
}

} // namespace

std::string zone_manager::copy_personal_zones( const cata_path &zones_file, int &out_count )
{
    out_count = 0;
    std::string result;
    read_from_file_optional_json( zones_file, [&]( const JsonValue & jv ) {
        std::stringstream ss;
        JsonOut jsout( ss );
        jsout.start_array();
        for( const JsonValue &entry : jv.get_array() ) {
            if( is_personal_zone( entry ) ) {
                copy_json_value( jsout, entry );
                out_count++;
            }
        }
        jsout.end_array();
        result = ss.str();
    } );
    if( out_count == 0 ) {
        return {};
    }
    return result;
}

bool zone_manager::paste_personal_zones( const cata_path &zones_file,
        const std::string &personal_zones_json )
{
    // Read existing zones, keeping only non-personal ones
    std::string non_personal_json;
    read_from_file_optional_json( zones_file, [&]( const JsonValue & jv ) {
        std::stringstream ss;
        JsonOut jsout( ss );
        jsout.start_array();
        for( const JsonValue &entry : jv.get_array() ) {
            if( !is_personal_zone( entry ) ) {
                copy_json_value( jsout, entry );
            }
        }
        jsout.end_array();
        non_personal_json = ss.str();
    } );
    // Merge: non-personal zones from target + personal zones from clipboard
    return write_to_file( zones_file, [&]( std::ostream & fout ) {
        JsonOut jsout( fout );
        jsout.start_array();
        if( !non_personal_json.empty() ) {
            JsonValue npjv = json_loader::from_string( non_personal_json );
            for( const JsonValue &entry : npjv.get_array() ) {
                copy_json_value( jsout, entry );
            }
        }
        JsonValue clipjv = json_loader::from_string( personal_zones_json );
        for( const JsonValue &entry : clipjv.get_array() ) {
            // A copied layout belongs to the destination profile, not the
            // character that originally created it. Legacy ownership binds
            // to that profile's local character when the file is loaded.
            JsonObject object = entry.get_object();
            jsout.start_object();
            for( const JsonMember &member : object ) {
                const std::string key = member.name();
                const JsonValue value = object.get_member( key );
                if( key != "personal_owner" && key != "identity" ) {
                    jsout.member( key );
                    copy_json_value( jsout, value );
                }
            }
            jsout.end_object();
        }
        jsout.end_array();
    }, _( "zones data" ) );
}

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
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_session_hooks.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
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
#include "sim/world/choice_session.h"
#include "protocol/command.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "domains/map/clzones_split_internal.h"

static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );
static const zone_type_id zone_type_LOOT_SEEDS( "LOOT_SEEDS" );
static const zone_type_id zone_type_STUDY_ZONE( "STUDY_ZONE" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );

shared_ptr_fast<zone_options> zone_options::create( const zone_type_id &type )
{
    if( type == zone_type_FARM_PLOT ) {
        return make_shared_fast<plot_options>();
    } else if( type == zone_type_CONSTRUCTION_BLUEPRINT ) {
        return make_shared_fast<blueprint_options>();
    } else if( type == zone_type_LOOT_CUSTOM || type == zone_type_LOOT_ITEM_GROUP ) {
        return make_shared_fast<loot_options>();
    } else if( type == zone_type_UNLOAD_ALL ) {
        return make_shared_fast<unload_options>();
    } else if( type == zone_type_STUDY_ZONE ) {
        return make_shared_fast<study_zone_options>();
    } else if( std::find( ignorable_zone_types.begin(), ignorable_zone_types.end(),
                          type ) != ignorable_zone_types.end() ) {
        return make_shared_fast<ignorable_options>();
    }

    return make_shared_fast<zone_options>();
}

bool zone_options::is_valid( const zone_type_id &type, const zone_options &options )
{
    if( type == zone_type_FARM_PLOT ) {
        return options.options_kind() == zone_options_kind::plot;
    } else if( type == zone_type_CONSTRUCTION_BLUEPRINT ) {
        return options.options_kind() == zone_options_kind::blueprint;
    } else if( type == zone_type_LOOT_CUSTOM || type == zone_type_LOOT_ITEM_GROUP ) {
        return options.options_kind() == zone_options_kind::loot;
    } else if( type == zone_type_UNLOAD_ALL ) {
        return options.options_kind() == zone_options_kind::unload;
    } else if( type == zone_type_STUDY_ZONE ) {
        return options.options_kind() == zone_options_kind::study;
    } else if( std::find( ignorable_zone_types.begin(), ignorable_zone_types.end(),
                          type ) != ignorable_zone_types.end() ) {
        return options.options_kind() == zone_options_kind::ignorable;
    }

    // ensure options is not derived class for the rest of zone types
    return !options.has_options();
}

bool plot_options::validate_edit_json( const zone_type_id &/*type*/, const JsonObject &jo,
                                       std::set<std::string> &strings,
                                       std::set<std::string> &/*booleans*/,
                                       std::set<std::string> &/*extra*/ ) const
{
    strings = { "mark", "seed", "fertilizer" };
    for( const std::string &key : strings ) {
        const itype_id id( jo.get_string( key ) );
        if( !id.is_null() && !id.is_valid() ) {
            return false;
        }
    }
    const itype_id edit_seed( jo.get_string( "seed" ) );
    return edit_seed.is_null() || edit_seed->seed;
}

bool blueprint_options::validate_edit_json( const zone_type_id &/*type*/, const JsonObject &jo,
        std::set<std::string> &strings,
        std::set<std::string> &/*booleans*/,
        std::set<std::string> &/*extra*/ ) const
{
    strings = { "mark", "group", "index" };
    const construction_str_id con_id( jo.get_string( "index" ) );
    const construction_group_str_id grp_id( jo.get_string( "group" ) );
    return con_id.is_valid() && grp_id.is_valid() && con_id->group == grp_id &&
           con_id->post_terrain == jo.get_string( "mark" );
}

bool ignorable_options::validate_edit_json( const zone_type_id &/*type*/, const JsonObject &/*jo*/,
        std::set<std::string> &/*strings*/,
        std::set<std::string> &booleans,
        std::set<std::string> &/*extra*/ ) const
{
    booleans = { "ignore_contents" };
    return true;
}

bool loot_options::validate_edit_json( const zone_type_id &type, const JsonObject &jo,
                                       std::set<std::string> &strings,
                                       std::set<std::string> &/*booleans*/,
                                       std::set<std::string> &/*extra*/ ) const
{
    strings = { "mark" };
    return type != zone_type_LOOT_ITEM_GROUP ||
           item_group::group_is_defined( item_group_id( jo.get_string( "mark" ) ) );
}

bool unload_options::validate_edit_json( const zone_type_id &/*type*/, const JsonObject &jo,
        std::set<std::string> &strings,
        std::set<std::string> &booleans,
        std::set<std::string> &extra ) const
{
    strings = { "mark" };
    booleans = { "mods", "molle", "sparse_only", "always_unload" };
    extra = { "sparse_threshold" };
    const int threshold = jo.get_int( "sparse_threshold" );
    return threshold >= 0 && threshold <= 1000000;
}

bool study_zone_options::validate_edit_json( const zone_type_id &/*type*/, const JsonObject &jo,
        std::set<std::string> &/*strings*/,
        std::set<std::string> &/*booleans*/,
        std::set<std::string> &extra ) const
{
    extra = { "npc_skill_preferences", "character_skill_preferences" };
    size_t names = 0;
    for( const std::string &field : extra ) {
        if( !jo.has_member( field ) ) {
            continue; // Legacy saves have only name preferences.
        }
        const JsonObject preferences = jo.get_object( field );
        for( const JsonMember &member : preferences ) {
            if( ++names > 256 || member.name().size() > 256 ) {
                return false;
            }
            const JsonArray skills = preferences.get_array( member.name() );
            if( skills.size() > 256 ) {
                return false;
            }
            for( const JsonValue &value : skills ) {
                if( !skill_id( value.get_string() ).is_valid() ) {
                    return false;
                }
            }
        }
    }
    return true;
}

construction_id blueprint_options::get_final_construction(
    const std::vector<construction> &list_constructions,
    const construction_id &idx,
    std::set<construction_id> &skip_index
)
{
    const construction &con = idx.obj();
    if( con.post_terrain.empty() ) {
        return idx;
    }

    for( int i = 0; i < static_cast<int>( list_constructions.size() ); ++i ) {
        if( construction_id( i ) == idx || skip_index.find( construction_id( i ) ) != skip_index.end() ) {
            continue;
        }
        const construction &con_next = list_constructions[i];
        if( con_next.is_blacklisted() ) {
            continue;
        }
        if( con.group == con_next.group &&
            ( con_next.pre_terrain.find( con.post_terrain ) != con_next.pre_terrain.end() ) ) {
            skip_index.insert( idx );
            return get_final_construction( list_constructions, construction_id( i ), skip_index );
        }
    }

    return idx;
}

blueprint_options::query_con_result blueprint_options::query_con()
{
    const std::optional<std::string> con_str = ccb::sim::prompts::construction_menu_ui( true );
    construction_id con_index = con_str ? construction_str_id( *con_str ).id() : construction_id( -1 );
    if( con_index.is_valid() ) {
        const std::vector<construction> &list_constructions = get_constructions();
        std::set<construction_id> skip_index;
        con_index = get_final_construction( list_constructions, con_index, skip_index );

        const construction &chosen = con_index.obj();

        const construction_group_str_id &chosen_group = chosen.group;
        const std::string &chosen_mark = chosen.post_terrain;

        if( con_index != index || chosen_group != group || chosen_mark != mark ) {
            group = chosen_group;
            mark = chosen_mark;
            index = con_index;
            return changed;
        } else {
            return successful;
        }
    } else {
        return canceled;
    }
}

ignorable_options::query_ignorable_result ignorable_options::query_ignorable(
    ccb::sim::WorldRuntime *const world )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "clzones::query_ignorable",
                _( "Ignore items in this area when sorting?" ), false ) );
    if( ans == nullptr || ans->cancelled ) {
        return canceled;
    }
    ignore_contents = ans->confirmed;
    return changed;
}

loot_options::query_loot_result loot_options::query_loot( ccb::sim::WorldRuntime *const world )
{
    const std::string prompt = _( "Filter:" ) + std::string( "\n" ) +
                               item_filter_rule_string( item_filter_type::FILTER );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::text_input(
                "clzones::query_loot", prompt, true, mark ) );
    if( ans == nullptr || ans->cancelled ) {
        return canceled;
    }
    mark = ans->text_value;
    return changed;
}

unload_options::query_unload_result unload_options::query_unload(
    ccb::sim::WorldRuntime *const world )
{
    const ccb::protocol::ChoiceAnswer *const molle_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "clzones::unload_molle",
                _( "Detach MOLLE attached pouches?" ), false ) );
    if( molle_ans == nullptr || molle_ans->cancelled ) {
        return canceled;
    }
    const bool next_molle = molle_ans->confirmed;

    const ccb::protocol::ChoiceAnswer *const mods_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "clzones::unload_mods",
                _( "Detach mods from weapons?  (Be careful as you may not have the skills to reattach them)" ),
                false ) );
    if( mods_ans == nullptr || mods_ans->cancelled ) {
        return canceled;
    }
    const bool next_mods = mods_ans->confirmed;

    const ccb::protocol::ChoiceAnswer *const sparse_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "clzones::unload_sparse",
                _( "Avoid unloading items stacks (not charges) greater than a certain amount?  (Amount defined in next window)" ),
                false ) );
    if( sparse_ans == nullptr || sparse_ans->cancelled ) {
        return canceled;
    }
    const bool next_sparse_only = sparse_ans->confirmed;

    int next_sparse_threshold = sparse_threshold;
    if( next_sparse_only ) {
        const int threshold = 20;
        const std::string threshold_msg = _( "What is the maximum stack size to unload?" );
        const ccb::protocol::ChoiceAnswer *const val_ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::integer_input(
                    "clzones::unload_sparse_threshold", threshold_msg, true, threshold ) );
        if( val_ans == nullptr || val_ans->cancelled || !val_ans->int_value ) {
            return canceled;
        }
        if( next_sparse_threshold < 1 ) {
            next_sparse_threshold = 1;
        } else {
            next_sparse_threshold = *val_ans->int_value;
        }
    }

    const ccb::protocol::ChoiceAnswer *const always_ans = ccb::sim::ChoiceSession::query_active(
            world,
            ccb::protocol::ChoiceSpec::confirm(
                "clzones::unload_always",
                _( "Always unload?  (Unload even if the container has a valid sorting location)" ),
                false ) );
    if( always_ans == nullptr || always_ans->cancelled ) {
        return canceled;
    }

    molle = next_molle;
    mods = next_mods;
    sparse_only = next_sparse_only;
    sparse_threshold = next_sparse_threshold;
    always_unload = always_ans->confirmed;
    return changed;
}

plot_options::query_seed_result plot_options::query_seed( zone_manager &mgr,
        Character &player_character )
{
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with(
            player_character,  "is_seed",
            &item::is_seed );
    map *const here = ccb::internal::clzones_split::zone_map( mgr );
    if( here == nullptr ) {
        return {};
    }
    const std::unordered_set<tripoint_abs_ms> zone_src_set =
        mgr.get_near( zone_type_LOOT_SEEDS, here->get_abs( player_character.pos_bub() ),
                      MAX_VIEW_DISTANCE );
    for( const tripoint_abs_ms &elem : zone_src_set ) {
        tripoint_bub_ms elem_loc = here->get_bub( elem );
        for( item &it : here->i_at( elem_loc ) ) {
            if( it.is_seed() ) {
                seed_inv.emplace_back( map_cursor( *here, elem_loc ), &it );
            }
        }
    }
    std::vector<seed_tuple> seed_entries = iexamine::get_seed_entries( seed_inv );
    seed_entries.emplace( seed_entries.begin(), itype_id::NULL_ID(), _( "No seed" ), 0 );

    int seed_index = iexamine::query_seed( seed_entries );

    if( seed_index > 0 && seed_index < static_cast<int>( seed_entries.size() ) ) {
        const auto &seed_entry = seed_entries[seed_index];
        const itype_id &new_seed = std::get<0>( seed_entry );
        itype_id new_mark;

        item it = item( new_seed );
        if( it.is_seed() ) {
            new_mark = it.type->seed->fruit_id;
        } else {
            new_mark = seed;
        }

        if( new_seed != seed || new_mark != mark ) {
            seed = new_seed;
            mark = new_mark;
            return changed;
        } else {
            return successful;
        }
    } else if( seed_index == 0 ) {
        // No seeds
        if( !seed.is_empty() || !mark.is_empty() ) {
            seed = itype_id();
            mark = itype_id();
            return changed;
        } else {
            return successful;
        }
    } else {
        return canceled;
    }
}

bool plot_options::query_fertilizer( Character &player_character )
{
    std::optional<itype_id> selected_fertilizer =
        multi_farm_activity_actor::query_fertilizer( player_character );
    itype_id previous_fertilizer = fertilizer;
    if( !selected_fertilizer ) {
        fertilizer = itype_id();
    } else {
        fertilizer = *selected_fertilizer;
    }
    return previous_fertilizer != fertilizer;
}

bool blueprint_options::query_at_creation( zone_manager &, Character & )
{
    return query_con() != canceled;
}

bool ignorable_options::query_at_creation( zone_manager &mgr, Character & )
{
    return query_ignorable( mgr.world() ) != canceled;
}

bool loot_options::query_at_creation( zone_manager &mgr, Character & )
{
    return query_loot( mgr.world() ) != canceled;
}

bool plot_options::query_at_creation( zone_manager &mgr, Character &player_character )
{
    bool query_seed_result = query_seed( mgr, player_character ) != canceled;
    query_fertilizer( player_character );
    return query_seed_result;
}

bool unload_options::query_at_creation( zone_manager &mgr, Character & )
{
    return query_unload( mgr.world() ) != canceled;
}

bool blueprint_options::query( zone_manager &, Character & )
{
    return query_con() == changed;
}

bool ignorable_options::query( zone_manager &mgr, Character & )
{
    return query_ignorable( mgr.world() ) == changed;
}

bool loot_options::query( zone_manager &mgr, Character & )
{
    return query_loot( mgr.world() ) == changed;
}

bool plot_options::query( zone_manager &mgr, Character &player_character )
{
    plot_options::query_seed_result query_seed_result = query_seed( mgr, player_character );
    bool query_fertilizer_result = query_fertilizer( player_character );
    return query_seed_result == changed || query_fertilizer_result;
}

bool unload_options::query( zone_manager &mgr, Character & )
{
    return query_unload( mgr.world() ) == changed;
}

std::string blueprint_options::get_zone_name_suggestion() const
{
    if( group ) {
        return group->name();
    }

    return _( "No construction" );
}

std::string loot_options::get_zone_name_suggestion() const
{
    if( !mark.empty() ) {
        return string_format( _( "Loot: Custom: %s" ), mark );
    }
    return _( "Loot: Custom: No Filter" );
}

std::string plot_options::get_zone_name_suggestion() const
{
    if( !seed.is_empty() ) {
        const itype_id type = itype_id( seed );
        item it = item( type );
        if( it.is_seed() ) {
            return it.type->seed->plant_name.translated();
        } else {
            return item::nname( type );
        }
    }

    return _( "No seed" );
}

std::string unload_options::get_zone_name_suggestion() const
{

    return string_format( "%s%s%s%s%s", _( "Unload: " ),
                          mods ? _( "mods, " ) : "",
                          molle ? _( "MOLLE, " ) : "",
                          sparse_only ? string_format( _( "ignore stacks over %i, " ), sparse_threshold ) : "",
                          always_unload ? _( "unload all" ) : _( "unload unmatched" ) );
}

std::vector<std::pair<std::string, std::string>> blueprint_options::get_descriptions() const
{
    std::vector<std::pair<std::string, std::string>> options =
        std::vector<std::pair<std::string, std::string>>();
    options.emplace_back( _( "Construct: " ),
                          group ? group->name() : _( "No Construction" ) );

    return options;
}

std::vector<std::pair<std::string, std::string>> ignorable_options::get_descriptions() const
{
    std::vector<std::pair<std::string, std::string>> options;
    options.emplace_back( _( "Ignore contents: " ),
                          string_format( "%s", ignore_contents ? _( "True" ) : _( "False" ) ) );
    return options;
}

std::vector<std::pair<std::string, std::string>> loot_options::get_descriptions() const
{
    std::vector<std::pair<std::string, std::string>> options;
    options.emplace_back( _( "Filter: " ),
                          !mark.empty() ? mark : _( "No filter" ) );

    return options;
}

std::vector<std::pair<std::string, std::string>> plot_options::get_descriptions() const
{
    auto options = std::vector<std::pair<std::string, std::string>>();
    options.emplace_back(
        _( "Plant seed: " ),
        !seed.is_empty() ? item::nname( itype_id( seed ) ) : _( "No seed" ) );

    return options;
}

std::vector<std::pair<std::string, std::string>> unload_options::get_descriptions() const
{
    std::vector<std::pair<std::string, std::string>> options;
    options.emplace_back( _( "Unload: " ),
                          string_format( "%s%s%s%s",
                                         mods ? _( "mods " ) : "",
                                         molle ? _( "MOLLE " ) : "",
                                         sparse_only ? string_format( _( "ignore stacks over %i, " ), sparse_threshold ) : "",
                                         always_unload ? _( "unload all" ) : _( "unload unmatched" ) ) );

    return options;
}

void blueprint_options::serialize( JsonOut &json ) const
{
    json.member( "mark", mark );
    json.member( "group", group );
    json.member( "index", index.id() );
}

void blueprint_options::deserialize( const JsonObject &jo_zone )
{
    jo_zone.read( "mark", mark );
    jo_zone.read( "group", group );
    if( jo_zone.has_int( "index" ) ) {
        // Oops, saved incorrectly as an int id by legacy code. Just load it and hope for the best
        index = construction_id( jo_zone.get_int( "index" ) );
    } else {
        index = construction_str_id( jo_zone.get_string( "index" ) ).id();
    }
}

void ignorable_options::serialize( JsonOut &json ) const
{
    json.member( "ignore_contents", ignore_contents );
}

void ignorable_options::deserialize( const JsonObject &jo_zone )
{
    jo_zone.read( "ignore_contents", ignore_contents );
}

void loot_options::serialize( JsonOut &json ) const
{
    json.member( "mark", mark );
}

void loot_options::deserialize( const JsonObject &jo_zone )
{
    jo_zone.read( "mark", mark );
}

void plot_options::serialize( JsonOut &json ) const
{
    json.member( "mark", mark );
    json.member( "seed", seed );
    json.member( "fertilizer", fertilizer );
}

void plot_options::deserialize( const JsonObject &jo_zone )
{
    jo_zone.read( "mark", mark );
    jo_zone.read( "seed", seed );
    jo_zone.read( "fertilizer", fertilizer );
}

void unload_options::serialize( JsonOut &json ) const
{
    json.member( "mark", mark );
    json.member( "mods", mods );
    json.member( "molle", molle );
    json.member( "sparse_only", sparse_only );
    json.member( "sparse_threshold", sparse_threshold );
    json.member( "always_unload", always_unload );
}

void unload_options::deserialize( const JsonObject &jo_zone )
{
    jo_zone.read( "mark", mark );
    jo_zone.read( "mods", mods );
    jo_zone.read( "molle", molle );
    jo_zone.read( "sparse_only", sparse_only );
    jo_zone.read( "sparse_threshold", sparse_threshold );
    jo_zone.read( "always_unload", always_unload );
}

study_zone_options::query_study_result study_zone_options::query_study_skills()
{
    study_zone_ui_result result = ccb::sim::prompts::query_study_zone_skills_ui( *this );
    switch( result ) {
        case study_zone_ui_result::canceled:
            return query_study_result::canceled;
        case study_zone_ui_result::changed:
            return query_study_result::changed;
        case study_zone_ui_result::successful:
            return query_study_result::successful;
        default:
            return query_study_result::canceled;
    }
}

bool study_zone_options::query_at_creation( zone_manager &, Character & )
{
    return query_study_skills() != query_study_result::canceled;
}

bool study_zone_options::query( zone_manager &, Character & )
{
    return query_study_skills() == query_study_result::changed;
}

std::string study_zone_options::get_zone_name_suggestion() const
{
    return _( "Study Zone" );
}

std::vector<std::pair<std::string, std::string>> study_zone_options::get_descriptions() const
{
    std::vector<std::pair<std::string, std::string>> descriptions;
    if( npc_skill_preferences.empty() && character_skill_preferences.empty() ) {
        descriptions.emplace_back( _( "Study preferences:" ), _( "All characters read all skills" ) );
    } else {
        descriptions.emplace_back( _( "Study preferences:" ), _( "Individual skill choices configured" ) );
    }
    return descriptions;
}

void study_zone_options::serialize( JsonOut &json ) const
{
    json.member( "npc_skill_preferences", npc_skill_preferences );
    json.member( "character_skill_preferences", character_skill_preferences );
}

void study_zone_options::deserialize( const JsonObject &jo_zone )
{
    npc_skill_preferences.clear();
    character_skill_preferences.clear();
    jo_zone.read( "npc_skill_preferences", npc_skill_preferences );
    jo_zone.read( "character_skill_preferences", character_skill_preferences );
}

std::string study_zone_options::preference_key( const Character &who )
{
    std::string player_str;
    if( const ccb::sim::WorldRuntime *const wr = who.world() ) {
        if( wr->mp_hooks() != nullptr ) {
            player_str = wr->mp_hooks()->partner_identity_str( *wr, who.getID().get_value() );
        } else if( wr->primary_character() != nullptr && who.getID() == wr->u().getID() &&
                   wr->session_domain_ops() != nullptr ) {
            player_str = wr->session_domain_ops()->get_player_id_str( wr->u() );
        }
    }
    if( !player_str.empty() ) {
        return "player:" + player_str;
    }
    return "character:" + std::to_string( who.getID().get_value() );
}

const std::set<skill_id> *study_zone_options::get_skill_preferences( const Character &who ) const
{
    const auto current = character_skill_preferences.find( preference_key( who ) );
    if( current != character_skill_preferences.end() ) {
        return &current->second;
    }
    const auto legacy = npc_skill_preferences.find( who.identity().name );
    return legacy == npc_skill_preferences.end() || legacy->second.empty() ? nullptr : &legacy->second;
}

void study_zone_options::set_skill_preferences( const Character &who,
        const std::set<skill_id> &skills )
{
    character_skill_preferences[preference_key( who )] = skills;
}

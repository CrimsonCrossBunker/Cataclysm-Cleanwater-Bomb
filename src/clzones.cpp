#include "clzones.h"

#include <coordinates.h>
#include <cuboid_rectangle.h>
#include <map_scale_constants.h>
#include <point.h>
#include <safe_reference.h>
#include <translation.h>
#include <translation_cache.h>
#include <type_id.h>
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

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "construction.h"
#include "construction_group.h"
#include "debug.h"
#include "field_type.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "iexamine.h"
#include "identity_random.h"
#include "item.h"
#include "item_category.h"
#include "item_group.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "localized_comparator.h"
#include "lua_platform_content.h"
#include "map.h"
#include "mp_gamestate.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "memory_fast.h"
#include "output.h"
#include "path_info.h"
#include "player_control.h"
#include "string_formatter.h"
#include "study_zone_ui.h"
#include "talker.h"
#include "talker_zone.h"
#include "translations.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "visitable.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "vpart_position.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"

namespace
{

map *zone_map( const zone_manager &mgr )
{
    if( mgr.world() != nullptr && mgr.world()->active_map_context() != nullptr ) {
        return &mgr.world()->current_map();
    }
    return nullptr;
}

} // namespace

static const faction_id faction_your_followers( "your_followers" );

static const flag_id json_flag_FIREWOOD( "FIREWOOD" );

static const item_category_id item_category_food( "food" );

static const itype_id itype_disassembly( "disassembly" );

static const zone_type_id zone_type_AUTO_DRINK( "AUTO_DRINK" );
static const zone_type_id zone_type_AUTO_EAT( "AUTO_EAT" );
static const zone_type_id zone_type_CAMP_FOOD( "CAMP_FOOD" );
static const zone_type_id zone_type_CONSTRUCTION_BLUEPRINT( "CONSTRUCTION_BLUEPRINT" );
static const zone_type_id zone_type_DISASSEMBLE( "DISASSEMBLE" );
static const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );
static const zone_type_id zone_type_LOOT_CORPSE( "LOOT_CORPSE" );
static const zone_type_id zone_type_LOOT_CUSTOM( "LOOT_CUSTOM" );
static const zone_type_id zone_type_LOOT_DEFAULT( "LOOT_DEFAULT" );
static const zone_type_id zone_type_LOOT_DRINK( "LOOT_DRINK" );
static const zone_type_id zone_type_LOOT_FOOD( "LOOT_FOOD" );
static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );
static const zone_type_id zone_type_LOOT_ITEM_GROUP( "LOOT_ITEM_GROUP" );
static const zone_type_id zone_type_LOOT_PDRINK( "LOOT_PDRINK" );
static const zone_type_id zone_type_LOOT_PFOOD( "LOOT_PFOOD" );
static const zone_type_id zone_type_LOOT_SEEDS( "LOOT_SEEDS" );
static const zone_type_id zone_type_LOOT_UNSORTED( "LOOT_UNSORTED" );
static const zone_type_id zone_type_LOOT_WOOD( "LOOT_WOOD" );
static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );
static const zone_type_id zone_type_NO_NPC_PICKUP( "NO_NPC_PICKUP" );
static const zone_type_id zone_type_SOURCE_FIREWOOD( "SOURCE_FIREWOOD" );
static const zone_type_id zone_type_STRIP_CORPSES( "STRIP_CORPSES" );
static const zone_type_id zone_type_STUDY_ZONE( "STUDY_ZONE" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );

const std::vector<zone_type_id> ignorable_zone_types = {
    zone_type_AUTO_EAT,
    zone_type_AUTO_DRINK,
    zone_type_DISASSEMBLE,
    zone_type_SOURCE_FIREWOOD,
};

static const std::unordered_map< std::string, zone_type_id> legacy_zone_types = {
    {"zone_disassemble", zone_type_DISASSEMBLE},
    {"zone_strip", zone_type_STRIP_CORPSES},
    {"zone_unload_all", zone_type_UNLOAD_ALL}
};

namespace
{
std::uint64_t &zone_type_revision_counter() noexcept
{
    static std::uint64_t counter = 1;
    return counter;
}
} // namespace

zone_manager::zone_manager()
{
    refresh_types();
}

void zone_manager::ensure_types_synced() const
{
    const std::uint64_t rev = zone_type::revision();
    if( types_revision_ == rev ) {
        return;
    }
    types.clear();
    for( const zone_type &zone : zone_type::get_all() ) {
        types.emplace( zone.id, zone );
    }
    types_revision_ = rev;
}

void zone_manager::refresh_types()
{
    types_revision_ = 0;
    ensure_types_synced();
}

void zone_manager::clear()
{
    invalidate_zone_queries();
    zones.clear();
    added_vzones.clear();
    changed_vzones.clear();
    removed_vzones.clear();
    // Reset personal zone counter, else it accumulates across in-place reloads
    // (quickload / snapshot restore) since deserialize() only ever increments it.
    num_personal_zones = 0;
    // Reset shift freeze so a fresh game/test does not inherit stale state.
    personal_shift_frozen = false;
    // Do not clear types since it is needed for the next games.
    area_cache.clear();
    vzone_cache.clear();
    filter_cache.clear();
}

const std::function<bool( const item & )> &zone_manager::cached_item_filter(
    const std::string &filter ) const
{
    if( const int cur_lang_ver = detail::get_current_language_version();
        cur_lang_ver != filter_cache_lang_version ) {
        filter_cache_lang_version = cur_lang_ver;
        filter_cache.clear();
    }
    auto iter = filter_cache.find( filter );
    if( iter == filter_cache.end() ) {
        iter = filter_cache.emplace( filter, item_filter_from_string( filter, world() ) ).first;
    }
    return iter->second;
}

std::string zone_type::name() const
{
    return name_.translated();
}

std::string zone_type::desc() const
{
    return desc_.translated();
}

field_type_str_id zone_type::get_field() const
{
    return field_;
}

namespace
{
generic_factory<zone_type> zone_type_factory( "zone_type" );
} // namespace

generic_factory<zone_type> &cata::lua_platform::detail::zone_type_registry()
{
    return zone_type_factory;
}

template<>
const zone_type &string_id<zone_type>::obj() const
{
    return zone_type_factory.obj( *this );
}

template<>
bool string_id<zone_type>::is_valid() const
{
    return zone_type_factory.is_valid( *this );
}

const std::vector<zone_type> &zone_type::get_all()
{
    return zone_type_factory.get_all();
}

void zone_type::load_zones( const JsonObject &jo, const std::string &src )
{
    zone_type_factory.load( jo, src );
}

void zone_type::finalize_all()
{
    zone_type_factory.finalize();
    ++zone_type_revision_counter();
}

void zone_type::reset()
{
    zone_type_factory.reset();
    ++zone_type_revision_counter();
}

std::uint64_t zone_type::revision() noexcept
{
    return zone_type_revision_counter();
}

void zone_type::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name_ );
    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "display_field", field_ );
    optional( jo, was_loaded, "description", desc_, translation() );
    optional( jo, was_loaded, "can_be_personal", can_be_personal );
    optional( jo, was_loaded, "hidden", hidden );
}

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

ignorable_options::query_ignorable_result ignorable_options::query_ignorable()
{
    ignore_contents = ccb::sim::prompts::confirm_gameplay_yn(
                          "clzones::query_ignorable",
                          _( "Ignore items in this area when sorting?" ) );
    return changed;
}

loot_options::query_loot_result loot_options::query_loot()
{
    const std::optional<std::string> input =
        ccb::sim::prompts::prompt_gameplay_text_imgui(
            "clzones::query_loot", 55, mark, _( "Filter:" ),
            item_filter_rule_string( item_filter_type::FILTER ) + "\n\n",
            "item_filter", 0, false, true );
    if( !input.has_value() ) {
        return canceled;
    }
    mark = *input;
    return changed;
}

unload_options::query_unload_result unload_options::query_unload()
{
    molle = ccb::sim::prompts::confirm_gameplay_yn(
                "clzones::unload_molle",
                _( "Detach MOLLE attached pouches?" ) );
    mods = ccb::sim::prompts::confirm_gameplay_yn(
               "clzones::unload_mods",
               _( "Detach mods from weapons?  (Be careful as you may not have the skills to reattach them)" ) );
    sparse_only = ccb::sim::prompts::confirm_gameplay_yn(
                      "clzones::unload_sparse",
                      _( "Avoid unloading items stacks (not charges) greater than a certain amount?  (Amount defined in next window)" ) );
    if( sparse_only ) {
        int threshold = 20;
        const std::string threshold_msg = _( "What is the maximum stack size to unload?" );
        const std::optional<int> val = ccb::sim::prompts::prompt_gameplay_int(
                                           "clzones::unload_sparse_threshold", threshold_msg, threshold );
        if( val.has_value() ) {
            if( sparse_threshold < 1 ) {
                sparse_threshold = 1;
            } else {
                sparse_threshold = *val;
            }
        } else {
            return canceled;
        }
    }
    always_unload = ccb::sim::prompts::confirm_gameplay_yn(
                        "clzones::unload_always",
                        _( "Always unload?  (Unload even if the container has a valid sorting location)" ) );
    return changed;
}

plot_options::query_seed_result plot_options::query_seed()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    Character &player_character = g->runtime().player();
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with(
            player_character,  "is_seed",
            &item::is_seed );
    zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr;
    if( mgr == nullptr ) {
        return {};
    }
    map *const here = zone_map( *mgr );
    if( here == nullptr ) {
        return {};
    }
    const std::unordered_set<tripoint_abs_ms> zone_src_set =
        mgr->get_near( zone_type_LOOT_SEEDS, here->get_abs( player_character.pos_bub() ),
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

bool plot_options::query_fertilizer()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    std::optional<itype_id> selected_fertilizer =
        multi_farm_activity_actor::query_fertilizer( g->runtime().player() );
    itype_id previous_fertilizer = fertilizer;
    if( !selected_fertilizer ) {
        fertilizer = itype_id();
    } else {
        fertilizer = *selected_fertilizer;
    }
    return previous_fertilizer != fertilizer;
}

bool blueprint_options::query_at_creation()
{
    return query_con() != canceled;
}

bool ignorable_options::query_at_creation()
{
    return query_ignorable() != canceled;
}

bool loot_options::query_at_creation()
{
    return query_loot() != canceled;
}

bool plot_options::query_at_creation()
{
    bool query_seed_result = query_seed() != canceled;
    query_fertilizer();
    return query_seed_result;
}

bool unload_options::query_at_creation()
{
    return query_unload() != canceled;
}

bool blueprint_options::query()
{
    return query_con() == changed;
}

bool ignorable_options::query()
{
    return query_ignorable() == changed;
}

bool loot_options::query()
{
    return query_loot() == changed;
}

bool plot_options::query()
{
    plot_options::query_seed_result query_seed_result = query_seed();
    bool query_fertilizer_result = query_fertilizer();
    return query_seed_result == changed || query_fertilizer_result;
}

bool unload_options::query()
{
    return query_unload() == changed;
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

bool study_zone_options::query_at_creation()
{
    return query_study_skills() != query_study_result::canceled;
}

bool study_zone_options::query()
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
    const player_id player = who.world() != nullptr
                             ? cata_mp::partner_identity( *who.world(), who.getID() )
                             : player_id();
    if( player.valid() ) {
        return "player:" + player.str();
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

std::optional<std::string> zone_manager::query_name( const std::string &default_name ) const
{
    return ccb::sim::prompts::prompt_gameplay_text_imgui(
               "clzones::query_name", 55, default_name, _( "Zone name:" ) );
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

    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( types_vec.size() );
    for( size_t i = 0; i < types_vec.size(); ++i ) {
        const zone_type &type = types_vec[i].second;
        options.emplace_back(
            static_cast<int>( i ), types_vec[i].first.str(),
            type.name(), true, -1, wrap60( type.desc() ) );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Select zone type:" );
    cfg.desc_enabled = true;
    const int selected_ret = ccb::sim::prompts::choose_gameplay_menu(
                                 "clzones::query_type", cfg, options );
    if( selected_ret < 0 || static_cast<size_t>( selected_ret ) >= types_vec.size() ) {
        return {};
    }
    size_t index = selected_ret;

    auto iter = types_vec.begin();
    std::advance( iter, index );

    return iter->first;
}

std::string zone_data::new_identity()
{
    return random_identity_hex( 16 );
}

bool zone_data::valid_identity( const std::string &value )
{
    return value.size() == 32 && std::all_of( value.begin(), value.end(), []( char c ) {
        return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' );
    } );
}

zone_data zone_data::make_edit_draft() const
{
    zone_data result = *this;
    result.editing_draft = true;
    // A shared options pointer would leak edits even when the menu is cancelled.
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    options_->serialize( out );
    out.end_object();
    result.options_ = zone_options::create( type );
    result.options_->deserialize( json_loader::from_string( stream.str() ).get_object() );
    result.lifetime_identity = std::make_shared<unsigned char>( 0 );
    result.vehicle_owner = safe_reference<vehicle>();
    return result;
}

bool zone_data::set_name()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr;
    if( mgr == nullptr ) {
        return false;
    }
    const auto maybe_name = mgr->query_name( name );
    if( maybe_name.has_value() ) {
        auto new_name = maybe_name.value();
        if( new_name.empty() ) {
            new_name = _( "<no name>" );
        }
        return set_name( new_name );
    }
    return false;
}

bool zone_data::set_name( zone_manager &mgr, const std::string &new_name )
{
    if( name == new_name ) {
        return false;
    }
    if( !mgr.zone_edited( *this ) ) {
        return false;
    }
    name = new_name;
    return true;
}

bool zone_data::set_name( const std::string &new_name )
{
    if( name == new_name ) {
        return false;
    }
    // WAVE2-CROSS-SHARD: pending game_npcs_followers.cpp:415, apply_world.cpp:57, faction.cpp:595
    zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr;
    if( mgr == nullptr ) {
        return false;
    }
    return set_name( *mgr, new_name );
}

bool zone_data::set_type()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr;
    if( mgr == nullptr ) {
        return false;
    }
    const auto maybe_type = mgr->query_type( is_personal );
    if( maybe_type.has_value() && maybe_type.value() != type ) {
        shared_ptr_fast<zone_options> new_options = zone_options::create( maybe_type.value() );
        if( new_options->query_at_creation() ) {
            if( !mgr->zone_edited( *this ) ) {
                return false;
            }
            type = maybe_type.value();
            options_ = new_options;
            if( !editing_draft ) {
                mgr->cache_data();
            }
            return true;
        }
    }
    // False positive from memory leak detection on shared_ptr_fast
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
    return false;
}

void zone_data::set_position( zone_manager &mgr,
                              const std::pair<tripoint_abs_ms, tripoint_abs_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update,
                              bool suppress_display_update )
{
    if( is_vehicle && manual ) {
        debugmsg( "Tried moving a lootzone bound to a vehicle part" );
        return;
    }

    if( is_personal ) {
        debugmsg( "Tried moving a personal lootzone to absolute location" );
        return;
    }

    bool adjust_display = is_displayed && !suppress_display_update;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    start = position.first;
    end = position.second;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    if( !editing_draft && !skip_cache_update ) {
        mgr.cache_data( update_avatar );
    }
}

void zone_data::set_position( const std::pair<tripoint_abs_ms, tripoint_abs_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update, bool suppress_display_update )
{
    // WAVE2-CROSS-SHARD: pending teleport.cpp:577, vehicle_cargo_tanks.cpp:569, zone_mutations.cpp:263,316
    if( zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr ) {
        set_position( *mgr, position, manual, update_avatar, skip_cache_update, suppress_display_update );
    }
}

void zone_data::set_position( zone_manager &mgr,
                              const std::pair<tripoint_rel_ms, tripoint_rel_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update,
                              bool suppress_display_update )
{
    if( is_vehicle && manual ) {
        debugmsg( "Tried moving a lootzone bound to a vehicle part" );
        return;
    }

    if( !is_personal ) {
        debugmsg( "Tried moving a normal lootzone to relative location" );
        return;
    }

    bool adjust_display = is_displayed && !suppress_display_update;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    personal_start = position.first;
    personal_end = position.second;

    if( adjust_display ) {
        toggle_display( mgr );
    }

    if( !editing_draft && !skip_cache_update ) {
        mgr.cache_data( update_avatar );
    }
}

void zone_data::set_position( const std::pair<tripoint_rel_ms, tripoint_rel_ms> &position,
                              const bool manual, bool update_avatar, bool skip_cache_update, bool suppress_display_update )
{
    // WAVE2-CROSS-SHARD: pending zone_mutations.cpp:263,316
    if( zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr ) {
        set_position( *mgr, position, manual, update_avatar, skip_cache_update, suppress_display_update );
    }
}

void zone_data::set_enabled( zone_manager &mgr, const bool enabled_arg )
{
    if( !mgr.zone_edited( *this ) ) {
        return;
    }
    enabled = enabled_arg;
}

void zone_data::set_enabled( const bool enabled_arg )
{
    // WAVE2-CROSS-SHARD: pending zone_mutations.cpp:115,172
    zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr;
    if( mgr == nullptr ) {
        return;
    }
    set_enabled( *mgr, enabled_arg );
}

void zone_data::set_temporary_disabled( zone_manager &mgr, const bool enabled_arg )
{
    if( temporarily_disabled != enabled_arg && !editing_draft ) {
        mgr.invalidate_zone_queries();
    }
    temporarily_disabled = enabled_arg;
}

void zone_data::set_temporary_disabled( const bool enabled_arg )
{
    if( temporarily_disabled != enabled_arg && !editing_draft ) {
        // WAVE2-CROSS-SHARD: pending zone_mutations.cpp:116,173
        if( zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr ) {
            mgr->invalidate_zone_queries();
        }
    }
    temporarily_disabled = enabled_arg;
}

// This operations can presumably be defined using templates. It should also already exist somewhere else.
static std::pair<tripoint_abs_ms, tripoint_abs_ms> get_corners( tripoint_abs_ms a,
        tripoint_abs_ms b )
{
    const tripoint_abs_ms start = tripoint_abs_ms( std::min( a.x(), b.x() ), std::min( a.y(), b.y() ),
        std::min( a.z(), b.z() ) );
    const tripoint_abs_ms end = tripoint_abs_ms( std::max( a.x(), b.x() ), std::max( a.y(), b.y() ),
        std::max( a.z(), b.z() ) );
    return { start, end };
}

void zone_data::refresh_display( ccb::sim::WorldRuntime *const world ) const
{
    if( editing_draft || world == nullptr ) {
        return;
    }
    if( this->is_vehicle ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "clzones::refresh_display_vehicle",
            colorize( _( "Zones tied to vehicles cannot be displayed" ), c_magenta ) );
        return;
    }

    std::unique_ptr<tinymap> p_update_tmap = std::make_unique<tinymap>( world );
    tinymap &update_tmap = *p_update_tmap;

    std::pair<tripoint_abs_ms, tripoint_abs_ms> bounds = get_corners( get_start_point(),
        get_end_point() );
    const tripoint_abs_ms start = bounds.first;
    const tripoint_abs_ms end = bounds.second;

    const tripoint_abs_omt omt_start_pos = coords::project_to<coords::omt>( start );
    const tripoint_abs_omt omt_end_pos = coords::project_to<coords::omt>( end );
    const tripoint_omt_ms start_remainder = tripoint_omt_ms( ( get_start_point() - coords::project_to
        < coords::ms >
        ( omt_start_pos ) ).raw() );
    const tripoint_omt_ms end_remainder = tripoint_omt_ms( ( get_end_point() - coords::project_to
        < coords::ms >
        ( omt_end_pos ) ).raw() );

    zone_type_id type = this->get_type();

    field_type_str_id field = fd_null;
    static const std::vector<zone_type> &all_zone_types = zone_type::get_all();
    for( const zone_type &zone : all_zone_types ) {
        if( zone.id == type ) {
            field = zone.get_field();
            break;
        }
    }

    if( field != fd_null ) {
        tripoint_omt_ms start_ms;
        tripoint_omt_ms end_ms;

        for( int i = omt_start_pos.x(); i <= omt_end_pos.x(); i++ ) {
            for( int k = omt_start_pos.y(); k <= omt_end_pos.y(); k++ ) {
                //  We assume the Z coordinate will remain fixed
                update_tmap.load( tripoint_abs_omt{ i, k, omt_start_pos.z() }, false );

                start_ms = tripoint_omt_ms( i > omt_start_pos.x() ? 0 : start_remainder.x(),
                                            k > omt_start_pos.y() ? 0 : start_remainder.y(), start_remainder.z() );
                end_ms = tripoint_omt_ms( i < omt_end_pos.x() ? SEEX * 2 - 1 : end_remainder.x(),
                                          k < omt_end_pos.y() ? SEEY * 2 - 1 : end_remainder.y(), end_remainder.z() );

                for( tripoint_omt_ms pt : update_tmap.points_in_rectangle( start_ms, end_ms ) ) {
                    if( is_displayed ) {
                        update_tmap.add_field( pt, field, 1, time_duration::from_turns( 0 ), false );
                    } else {
                        update_tmap.delete_field( pt, field );
                    }
                }
            }
        }
    }
}

void zone_data::toggle_display( zone_manager &mgr )
{
    if( this->is_vehicle ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "clzones::toggle_display_vehicle",
            colorize( _( "Zones tied to vehicles cannot be displayed" ), c_magenta ) );
        return;
    }

    is_displayed = !is_displayed;
    if( editing_draft ) {
        return;
    }

    this->refresh_display( mgr.world() );

    // Take care of the situation where parts of overlapping zones were erased by the toggling.
    if( !is_displayed ) {

        const point_abs_ms start = { std::min( this->start.x(), this->end.x() ),
                                     std::min( this->start.y(), this->end.y() )
                                   };

        const point_abs_ms end = { std::max( this->start.x(), this->end.x() ),
                                   std::max( this->start.y(), this->end.y() )
                                 };

        const inclusive_rectangle<point_abs_ms> zone_rectangle( start, end );

        for( zone_manager::ref_zone_data zone : mgr.get_zones() ) {
            // Assumes zones are a single Z level only. Also, inclusive_cuboid doesn't have an overlap function...
            if( zone.get().get_is_displayed() && zone.get().get_type() == this->get_type() &&
                this->start.z() == zone.get().get_start_point().z() ) {
                const point_abs_ms candidate_begin = zone.get().get_start_point().xy();
                const point_abs_ms candidate_stop = zone.get().get_end_point().xy();

                const point_abs_ms candidate_start = { std::min( candidate_begin.x(),
                                                       candidate_stop.x() ),
                                                       std::min( candidate_begin.y(), candidate_stop.y() )
                                                     };

                const point_abs_ms candidate_end = { std::max( candidate_begin.x(),
                                                     candidate_stop.x() ),
                                                     std::max( candidate_begin.y(), candidate_stop.y() )
                                                   };

                const inclusive_rectangle<point_abs_ms> candidate_rectangle( candidate_start, candidate_end );

                if( zone_rectangle.overlaps( candidate_rectangle ) ) {
                    zone.get().refresh_display( mgr.world() );
                }
            }
        }
    }
}

void zone_data::toggle_display()
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    if( zone_manager *const mgr = g != nullptr ? g->runtime().zones() : nullptr ) {
        toggle_display( *mgr );
    }
}

void zone_data::set_is_vehicle( const bool is_vehicle_arg )
{
    is_vehicle = is_vehicle_arg;
    if( !is_vehicle ) {
        vehicle_owner = safe_reference<vehicle>();
    }
}

void zone_data::set_vehicle_owner( vehicle &owner )
{
    vehicle_owner = owner.get_safe_reference();
}

safe_reference<vehicle> zone_data::get_vehicle_owner() const
{
    return vehicle_owner;
}

tripoint_abs_ms zone_data::get_center_point() const
{
    return midpoint( get_start_point(), get_end_point() );
}

std::string zone_manager::get_name_from_type( const zone_type_id &type ) const
{
    ensure_types_synced();
    const auto &iter = types.find( type );
    if( iter != types.end() ) {
        return iter->second.name();
    }

    return "Unknown Type";
}

bool zone_manager::has_type( const zone_type_id &type ) const
{
    ensure_types_synced();
    return types.count( type ) > 0;
}

bool start_owned_zone_sort( Character &who, zone_scope scope )
{
    if( who.is_dead_state() || who.mind().activity || who.get_moves() <= 0 ||
        ( scope != zone_scope::all && scope != zone_scope::static_only &&
          scope != zone_scope::personal_only ) ) {
        return false;
    }
    zone_manager *const mgr = who.world() != nullptr ? who.world()->zones() : nullptr;
    if( mgr == nullptr ) {
        return false;
    }
    mgr->cache_vzones();
    player_activity activity{ zone_sort_activity_actor( scope ) };
    activity.set_execution( activity_execution::authoritative );
    const character_action_guard lifetime( who );
    who.assign_activity( activity );
    return lifetime && who.mind().activity.id() == activity_id( "ACT_MOVE_LOOT" );
}

zone_query_context zone_query_context::for_character( const Character &who,
        const tripoint_abs_ms &origin, zone_scope scope )
{
    return {
        who.getID(), origin, scope,
        ( who.world() != nullptr && who.world()->controls() != nullptr ?
          who.world()->controls()->controlled( who ) : who.has_native_player_control() ),
        who.world() != nullptr && &who == &who.world()->u()
    };
}

bool zone_data::matches_query( const zone_query_context &query ) const
{
    if( !is_personal ) {
        return query.scope != zone_scope::personal_only;
    }
    return query.scope != zone_scope::static_only && query.personal_allowed &&
           ( personal_owner.is_valid() ? personal_owner == query.owner : query.legacy_personal );
}

std::pair<tripoint_abs_ms, tripoint_abs_ms> zone_data::query_bounds(
    const zone_query_context &query ) const
{
    return is_personal ? std::make_pair( query.origin + personal_start, query.origin + personal_end ) :
           std::make_pair( start, end );
}

namespace
{
bool query_contains( const zone_data &zone, const tripoint_abs_ms &point,
                     const zone_query_context &query )
{
    const auto bounds = zone.query_bounds( query );
    return zone.get_enabled() && zone.matches_query( query ) &&
           inclusive_cuboid<tripoint_abs_ms>( bounds.first, bounds.second ).contains( point );
}

bool query_near( const zone_data &zone, const tripoint_abs_ms &point, int range,
                 const zone_query_context &query )
{
    if( range < 0 || !zone.matches_query( query ) || !zone.get_enabled() ) {
        return false;
    }
    const auto bounds = zone.query_bounds( query );
    if( bounds.first.x() > bounds.second.x() || bounds.first.y() > bounds.second.y() ||
        bounds.first.z() > bounds.second.z() ) {
        return false;
    }
    const tripoint_abs_ms nearest( std::clamp( point.x(), bounds.first.x(), bounds.second.x() ),
                                   std::clamp( point.y(), bounds.first.y(), bounds.second.y() ),
                                   std::clamp( point.z(), bounds.first.z(), bounds.second.z() ) );
    return square_dist( point, nearest ) <= range;
}
} // namespace

bool zone_manager::has_defined( const zone_type_id &type, const faction_id &fac ) const
{
    const auto &type_iter = area_cache.find( zone_data::make_type_hash( type, fac ) );
    return type_iter != area_cache.end();
}

void zone_manager::cache_data( bool update_avatar )
{
    invalidate_zone_queries();
    area_cache.clear();
    if( world() == nullptr ) {
        return;
    }
    avatar &player_character = world()->u();
    tripoint_abs_ms cached_shift = player_character.pos_abs();
    for( zone_data &elem : zones ) {
        if( !elem.get_enabled() || ( elem.get_is_personal() && elem.get_personal_owner().is_valid() &&
                                     elem.get_personal_owner() != player_character.getID() ) ) {
            continue;
        }

        // update the current cached locations for each personal zone
        // if we are flagged to update the locations with this cache
        // but do not update while a zone activity has frozen the shift
        if( elem.get_is_personal() && update_avatar && !personal_shift_frozen ) {
            elem.update_cached_shift( cached_shift );
        }

        const std::string &type_hash = elem.get_type_hash();
        auto &cache = area_cache[type_hash];

        // Draw marked area
        for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                 elem.get_start_point(), elem.get_end_point() ) ) {
            cache.insert( p );
        }
    }
}

void zone_manager::reset_disabled()
{
    bool changed = false;
    for( zone_data &elem : zones ) {
        if( elem.get_temporarily_disabled() ) {
            elem.set_enabled( *this, true );
            elem.set_temporary_disabled( *this, false );
            changed = true;
        }
    }

    if( changed ) {
        cache_data();
    }
}

void zone_manager::cache_avatar_location()
{
    if( personal_shift_frozen || world() == nullptr ) {
        return;
    }

    avatar &player_character = world()->u();
    tripoint_abs_ms cached_shift = player_character.pos_abs();
    for( zone_data &elem : zones ) {
        // update the current cached locations for each personal zone
        if( elem.get_is_personal() && ( !elem.get_personal_owner().is_valid() ||
                                        elem.get_personal_owner() == player_character.getID() ) ) {
            elem.update_cached_shift( cached_shift );
        }
    }
}

void zone_manager::freeze_personal_shift()
{
    personal_shift_frozen = true;
}

void zone_manager::unfreeze_personal_shift()
{
    personal_shift_frozen = false;
}

void zone_manager::cache_vzones( map *pmap )
{
    invalidate_zone_queries();
    vzone_cache.clear();
    map *const here = pmap == nullptr ? zone_map( *this ) : pmap;
    if( here == nullptr ) {
        return;
    }
    auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
    for( zone_data *elem : vzones ) {
        if( !elem->get_enabled() ) {
            continue;
        }

        const std::string &type_hash = elem->get_type_hash();
        auto &cache = vzone_cache[type_hash];

        // TODO: looks very similar to the above cache_data - maybe merge it?

        // Draw marked area
        for( const tripoint_abs_ms &p : tripoint_range<tripoint_abs_ms>(
                 elem->get_start_point(), elem->get_end_point() ) ) {
            cache.insert( p );
        }
    }
}

const std::unordered_set<tripoint_abs_ms> &zone_manager::get_point_set( const zone_type_id &type,
        const faction_id &fac ) const
{
    static const std::unordered_set<tripoint_abs_ms> empty_set;
    const auto &type_iter = area_cache.find( zone_data::make_type_hash( type, fac ) );
    if( type_iter == area_cache.end() ) {
        return empty_set;
    }

    return type_iter->second;
}

std::unordered_set<tripoint_bub_ms> zone_manager::get_point_set_loot( const tripoint_abs_ms &where,
        int radius, const faction_id &fac ) const
{
    return get_point_set_loot( where, radius, false, fac );
}

std::unordered_set<tripoint_bub_ms> zone_manager::get_point_set_loot( const tripoint_abs_ms &where,
        int radius, bool npc_search, const faction_id &fac, const zone_query_context *query ) const
{
    std::unordered_set<tripoint_bub_ms> res;
    map *const here = zone_map( *this );
    if( here == nullptr ) {
        return res;
    }
    if( query ) {
        const auto collect = [&]( const zone_data & zone ) {
            if( zone.get_faction() != fac || zone.get_type().str().compare( 0, 4, "LOOT" ) != 0 ||
                !query_near( zone, where, radius, *query ) ) {
                return;
            }
            const auto bounds = zone.query_bounds( *query );
            const auto offset = []( int value, int64_t amount ) {
                return static_cast<int>( std::clamp<int64_t>( static_cast<int64_t>( value ) + amount,
                    INT_MIN, INT_MAX ) );
            };
            const tripoint_abs_ms low( std::max( bounds.first.x(), offset( where.x(), -int64_t( radius ) ) ),
                                       std::max( bounds.first.y(), offset( where.y(), -int64_t( radius ) ) ),
                                       std::max( bounds.first.z(), offset( where.z(), -int64_t( radius ) ) ) );
            const tripoint_abs_ms high( std::min( bounds.second.x(), offset( where.x(), radius ) ),
                                        std::min( bounds.second.y(), offset( where.y(), radius ) ),
                                        std::min( bounds.second.z(), offset( where.z(), radius ) ) );
            for( const tripoint_abs_ms &point : tripoint_range<tripoint_abs_ms>( low, high ) ) {
                if( !npc_search || !has( zone_type_NO_NPC_PICKUP, point, fac, query ) ) {
                    res.insert( here->get_bub( point ) );
                }
            }
        };
        for( const zone_data &zone : zones ) {
            collect( zone );
        }
        if( query->scope != zone_scope::personal_only ) {
            for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                collect( *zone );
            }
        }
        return res;
    }
    // The cache key is "<type>__FAC__<faction>", so the zone type prefix can be
    // tested directly on the key without unhashing or allocating a substring.
    // Only entries that clear that cheap test pay for constructing the faction id.
    for( const auto &cache : area_cache ) {
        if( !string_starts_with( cache.first, "LOOT" ) ||
            fac != zone_data::unhash_fac( cache.first ) ) {
            continue;
        }
        for( const tripoint_abs_ms &point : cache.second ) {
            if( square_dist( where, point ) <= radius ) {
                res.emplace( here->get_bub( point ) );
            }
        }
    }
    for( const auto &cache : vzone_cache ) {
        if( !string_starts_with( cache.first, "LOOT" ) ||
            fac != zone_data::unhash_fac( cache.first ) ) {
            continue;
        }
        for( const tripoint_abs_ms &point : cache.second ) {
            if( square_dist( where, point ) <= radius ) {
                res.emplace( here->get_bub( point ) );
            }
        }
    }

    if( npc_search ) {
        for( const auto &cache : vzone_cache ) {
            zone_type_id type = zone_data::unhash_type( cache.first );
            if( type == zone_type_NO_NPC_PICKUP ) {
                for( const tripoint_abs_ms &point : cache.second ) {
                    res.erase( here->get_bub( point ) );
                }
            }
        }
    }

    return res;
}

const std::unordered_set<tripoint_abs_ms> &zone_manager::get_vzone_set( const zone_type_id &type,
        const faction_id &fac ) const
{
    static const std::unordered_set<tripoint_abs_ms> empty_set;
    //Only regenerate the vehicle zone cache if any vehicles have moved
    const auto &type_iter = vzone_cache.find( zone_data::make_type_hash( type, fac ) );
    if( type_iter == vzone_cache.end() ) {
        return empty_set;
    }

    return type_iter->second;
}

bool zone_manager::has_terrain( const zone_type_id &type, const tripoint_abs_ms &where,
                                const faction_id &fac, const zone_query_context *query ) const
{
    if( query ) {
        return std::any_of( zones.begin(), zones.end(), [&]( const zone_data & zone ) {
            return zone.get_enabled() && zone.get_type() == type && zone.get_faction() == fac &&
                   query_contains( zone, where, *query );
        } );
    }
    const auto &it = area_cache.find( zone_data::make_type_hash( type, fac ) );
    return it != area_cache.end() && it->second.count( where ) > 0;
}

bool zone_manager::has_vehicle( const zone_type_id &type, const tripoint_abs_ms &where,
                                const faction_id &fac, const zone_query_context *query ) const
{
    if( query && query->scope == zone_scope::personal_only ) {
        return false;
    }
    if( query ) {
        map *const here = zone_map( *this );
        if( here == nullptr ) {
            return false;
        }
        for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
            if( zone->get_type() == type && zone->get_faction() == fac &&
                query_contains( *zone, where, *query ) ) {
                return true;
            }
        }
        return false;
    }
    const auto &it = vzone_cache.find( zone_data::make_type_hash( type, fac ) );
    return it != vzone_cache.end() && it->second.count( where ) > 0;
}

bool zone_manager::has( const zone_type_id &type, const tripoint_abs_ms &where,
                        const faction_id &fac, const zone_query_context *query ) const
{
    return has_terrain( type, where, fac, query ) || has_vehicle( type, where, fac, query );
}

bool zone_manager::has_near( const zone_type_id &type, const tripoint_abs_ms &where, int range,
                             const faction_id &fac, const zone_query_context *query ) const
{
    if( query ) {
        for( const zone_data &zone : zones ) {
            if( zone.get_type() == type && zone.get_faction() == fac &&
                query_near( zone, where, range, *query ) ) {
                return true;
            }
        }
        if( query->scope != zone_scope::personal_only ) {
            if( map *const here = zone_map( *this ) ) {
                for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                    if( zone->get_type() == type && zone->get_faction() == fac &&
                        query_near( *zone, where, range, *query ) ) {
                        return true;
                    }
                }
            }
        }
        return false;
    }
    const auto &point_set = get_point_set( type, fac );
    for( const tripoint_abs_ms &point : point_set ) {
        if( square_dist( point, where ) <= range ) {
            return true;
        }
    }

    const auto &vzone_set = get_vzone_set( type, fac );
    for( const tripoint_abs_ms &point : vzone_set ) {
        if( point.z() == where.z() ) {
            if( square_dist( point, where ) <= range ) {
                return true;
            }
        }
    }

    return false;
}

std::vector<zone_data const *> zone_manager::get_near_zones( const zone_type_id &type,
        const tripoint_abs_ms &where, int range,
        const faction_id &fac ) const
{
    std::vector<zone_data const *> ret;
    for( const zone_data &zone : zones ) {
        if( square_dist( zone.get_center_point(), where ) <= range && zone.get_type() == type &&
            zone.get_faction() == fac ) {
            ret.emplace_back( &zone );
        }
    }

    if( map *const here = zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( const zone_data *zone : vzones ) {
            if( square_dist( zone->get_center_point(), where ) <= range && zone->get_type() == type &&
                zone->get_faction() == fac ) {
                ret.emplace_back( zone );
            }
        }
    }

    return ret;
}

bool zone_manager::has_loot_dest_near( const tripoint_abs_ms &where ) const
{
    for( const auto &ztype : get_types() ) {
        const zone_type_id &type = ztype.first;
        if( type == zone_type_CAMP_FOOD || type == zone_type_FARM_PLOT ||
            type == zone_type_LOOT_UNSORTED || type == zone_type_LOOT_IGNORE ||
            type == zone_type_CONSTRUCTION_BLUEPRINT ||
            type == zone_type_NO_AUTO_PICKUP || type == zone_type_NO_NPC_PICKUP ) {
            continue;
        }
        if( has_near( type, where ) ) {
            return true;
        }
    }
    return false;
}

const zone_data *zone_manager::get_zone_at( const tripoint_abs_ms &where,
        const zone_type_id &type, const faction_id &fac, const zone_query_context *query ) const
{
    std::vector<zone_data const *> ret = get_zones_at( where, type, fac, query );
    if( !ret.empty() ) {
        return ret.front();
    }

    return nullptr;
}

std::vector<zone_data const *> zone_manager::get_zones_at( const tripoint_abs_ms &where,
        const zone_type_id &type, const faction_id &fac, const zone_query_context *query ) const
{
    std::vector<zone_data const *> ret;
    for( const zone_data &zone : zones ) {
        if( ( query ? query_contains( zone, where, *query ) : zone.has_inside( where ) ) &&
            zone.get_type() == type && zone.get_faction() == fac ) {
            ret.emplace_back( &zone );
        }
    }
    if( map *const here = zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here,
                      query ? where.z() : here->get_abs_sub().z() );
        for( const zone_data *zone : vzones ) {
            if( ( query ? query_contains( *zone, where, *query ) : zone->has_inside( where ) ) &&
                zone->get_type() == type && zone->get_faction() == fac ) {
                ret.emplace_back( zone );
            }
        }
    }
    return ret;
}

bool zone_manager::custom_loot_has( const tripoint_abs_ms &where, const item *it,
                                    const zone_type_id &ztype, const faction_id &fac,
                                    std::optional<bool> from_vehicle,
                                    std::unordered_map<const zone_data *, bool> *memo, const zone_query_context *query ) const
{
    std::vector<zone_data const *> const zones = get_zones_at( where, ztype, fac, query );
    if( zones.empty() || !it ) {
        return false;
    }
    item const *const check_it = ccb::domains::items::this_or_single_content( *(it) );
    for( zone_data const *zone : zones ) {
        if( !zone->get_enabled() ) {
            continue;
        }
        if( from_vehicle && zone->get_is_vehicle() != *from_vehicle ) {
            continue;
        }
        if( memo ) {
            const auto cached = memo->find( zone );
            if( cached != memo->end() ) {
                if( cached->second ) {
                    return true;
                }
                continue;
            }
        }

        std::string const filter_string = zone->options().get_mark_value();
        bool has = false;
        if( ztype == zone_type_LOOT_CUSTOM ) {
            const std::function<bool( const item & )> &z = cached_item_filter( filter_string );
            has = z( *check_it ) || ( check_it != it && z( *it ) );
        } else if( ztype == zone_type_LOOT_ITEM_GROUP ) {
            has = item_group::group_contains_item( item_group_id( filter_string ),
                                                   check_it->typeId() ) ||
                  ( check_it != it &&
                    item_group::group_contains_item( item_group_id( filter_string ),
                        it->typeId() ) );
        }
        if( memo ) {
            memo->emplace( zone, has );
        }
        if( has ) {
            return true;
        }
    }

    return false;
}

std::unordered_set<tripoint_abs_ms> zone_manager::get_near( const zone_type_id &type,
        const tripoint_abs_ms &where, int range, const item *it, const faction_id &fac,
        const zone_query_context *query ) const
{
    std::unordered_set<tripoint_abs_ms> selected_points;
    if( query ) {
        // Enumerate only the requested neighborhood, without changing the
        // global avatar cache or expanding a distant personal rectangle.
        const auto offset = []( int value, int64_t amount ) {
            return static_cast<int>( std::clamp<int64_t>( static_cast<int64_t>( value ) + amount,
                INT_MIN, INT_MAX ) );
        };
        for( const zone_data &zone : zones ) {
            if( zone.get_type() != type || zone.get_faction() != fac ||
                !query_near( zone, where, range, *query ) ) {
                continue;
            }
            const auto bounds = zone.query_bounds( *query );
            const tripoint_abs_ms low( std::max( bounds.first.x(), offset( where.x(), -int64_t( range ) ) ),
                                       std::max( bounds.first.y(), offset( where.y(), -int64_t( range ) ) ),
                                       std::max( bounds.first.z(), offset( where.z(), -int64_t( range ) ) ) );
            const tripoint_abs_ms high( std::min( bounds.second.x(), offset( where.x(), range ) ),
                                        std::min( bounds.second.y(), offset( where.y(), range ) ),
                                        std::min( bounds.second.z(), offset( where.z(), range ) ) );
            for( const tripoint_abs_ms &point : tripoint_range<tripoint_abs_ms>( low, high ) ) {
                selected_points.insert( point );
            }
        }
    }
    const auto &point_set = query ? selected_points : get_point_set( type, fac );
    std::unordered_set<tripoint_abs_ms> near_point_set;
    // filtered zone answers the same for every tile it covers, and one zone can
    // cover hundreds of them
    std::unordered_map<const zone_data *, bool> filter_memo;

    for( const tripoint_abs_ms &point : point_set ) {
        if( square_dist( point, where ) <= range ) {
            if( ( type != zone_type_LOOT_CUSTOM && type != zone_type_LOOT_ITEM_GROUP ) ||
                ( it != nullptr && custom_loot_has( point, it, type, fac, std::nullopt,
                                                    &filter_memo, query ) ) ) {
                near_point_set.insert( point );
            }
        }
    }

    if( query && query->scope == zone_scope::personal_only ) {
        return near_point_set;
    }
    std::unordered_set<tripoint_abs_ms> selected_vehicle_points;
    if( query ) {
        if( map *const here = zone_map( *this ) ) {
            for( const zone_data *zone : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
                if( zone->get_type() == type && zone->get_faction() == fac &&
                    query_near( *zone, where, range, *query ) ) {
                    // Native vehicle zones are bound to one cargo mount.
                    selected_vehicle_points.insert( zone->get_start_point() );
                }
            }
        }
    }
    const auto &vzone_set = query ? selected_vehicle_points : get_vzone_set( type, fac );
    for( const tripoint_abs_ms &point : vzone_set ) {
        if( point.z() == where.z() ) {
            if( square_dist( point, where ) <= range ) {
                if( ( type != zone_type_LOOT_CUSTOM && type != zone_type_LOOT_ITEM_GROUP ) ||
                    ( it != nullptr && custom_loot_has( point, it, type, fac, std::nullopt,
                                                        &filter_memo, query ) ) ) {
                    near_point_set.insert( point );
                }
            }
        }
    }

    return near_point_set;
}

std::optional<tripoint_abs_ms> zone_manager::get_nearest( const zone_type_id &type,
        const tripoint_abs_ms &where, int range, const faction_id &fac ) const
{
    if( range < 0 ) {
        return std::nullopt;
    }

    tripoint_abs_ms nearest_pos( INT_MIN, INT_MIN, INT_MIN );
    int nearest_dist = range + 1;
    const std::unordered_set<tripoint_abs_ms> &point_set = get_point_set( type, fac );
    for( const tripoint_abs_ms &p : point_set ) {
        int cur_dist = square_dist( p, where );
        if( cur_dist < nearest_dist ) {
            nearest_dist = cur_dist;
            nearest_pos = p;
            if( nearest_dist == 0 ) {
                return nearest_pos;
            }
        }
    }

    const std::unordered_set<tripoint_abs_ms> &vzone_set = get_vzone_set( type, fac );
    for( const tripoint_abs_ms &p : vzone_set ) {
        int cur_dist = square_dist( p, where );
        if( cur_dist < nearest_dist ) {
            nearest_dist = cur_dist;
            nearest_pos = p;
            if( nearest_dist == 0 ) {
                return nearest_pos;
            }
        }
    }
    if( nearest_dist > range ) {
        return std::nullopt;
    }
    return nearest_pos;
}

zone_type_id zone_manager::get_near_zone_type_for_item( const item &it,
        const tripoint_abs_ms &where, int range, const faction_id &fac,
        const float base_spoil_multiplier, const zone_query_context *query ) const
{
    const item_category &cat = ccb::domains::items::get_category_of_contents( it );

    if( has_near( zone_type_LOOT_CUSTOM, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_CUSTOM, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_CUSTOM;
        }
    }
    if( has_near( zone_type_LOOT_ITEM_GROUP, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_ITEM_GROUP, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_ITEM_GROUP;
        }
    }
    if( it.has_flag( json_flag_FIREWOOD ) ) {
        if( has_near( zone_type_LOOT_WOOD, where, range, fac, query ) ) {
            return zone_type_LOOT_WOOD;
        }
    }
    if( it.is_corpse() ) {
        if( has_near( zone_type_LOOT_CORPSE, where, range, fac, query ) ) {
            return zone_type_LOOT_CORPSE;
        }
    }
    if( it.typeId() == itype_disassembly ) {
        if( has_near( zone_type_DISASSEMBLE, where, range, fac, query ) ) {
            return zone_type_DISASSEMBLE;
        }
    }

    std::optional<zone_type_id> zone_check_first = cat.priority_zone( it );
    if( zone_check_first && has_near( *zone_check_first, where, range, fac, query ) ) {
        return *zone_check_first;
    }

    std::optional<zone_type_id> zone_cat = cat.zone();
    if( zone_cat && has_near( *zone_cat, where, range, fac, query ) ) {
        return *cat.zone();
    }

    if( cat.get_id() == item_category_food ) {

        const item *it_food = nullptr;
        bool perishable = false;
        // Look for food, and whether any contents which will spoil if left out.
        // Food crafts and food without comestible, like MREs, will fall down to LOOT_FOOD.
        it.visit_items( [&it_food, &perishable, base_spoil_multiplier](
        const item * node, const item * parent ) {
            if( node && node->is_food() ) {
                it_food = node;

                if( ccb::domains::items::goes_bad( *(node) ) ) {
                    float spoil_multiplier = base_spoil_multiplier;
                    if( parent ) {
                        const item_pocket *parent_pocket = ccb::domains::items::contained_where( *(parent),  *node );
                        if( parent_pocket ) {
                            spoil_multiplier = std::min( spoil_multiplier,
                                                         parent_pocket->spoil_multiplier() );
                        }
                    }
                    if( spoil_multiplier > 0.0f ) {
                        perishable = true;
                    }
                }
            }
            return VisitResponse::NEXT;
        } );

        if( it_food != nullptr ) {
            if( it_food->get_comestible()->comesttype == "DRINK" ) {
                if( perishable && has_near( zone_type_LOOT_PDRINK, where, range, fac, query ) ) {
                    if( !get_near( zone_type_LOOT_PDRINK, where, range, &it, fac, query ).empty() ) {
                        return zone_type_LOOT_PDRINK;
                    }
                } else if( has_near( zone_type_LOOT_DRINK, where, range, fac, query ) ) {
                    if( !get_near( zone_type_LOOT_DRINK, where, range, &it, fac, query ).empty() ) {
                        return zone_type_LOOT_DRINK;
                    }
                }
            }

            if( perishable && has_near( zone_type_LOOT_PFOOD, where, range, fac, query ) ) {
                if( !get_near( zone_type_LOOT_PFOOD, where, range, &it, fac, query ).empty() ) {
                    return zone_type_LOOT_PFOOD;
                }
            }
        }
        if( !get_near( zone_type_LOOT_FOOD, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_FOOD;
        }
    }

    if( has_near( zone_type_LOOT_DEFAULT, where, range, fac, query ) ) {
        if( !get_near( zone_type_LOOT_DEFAULT, where, range, &it, fac, query ).empty() ) {
            return zone_type_LOOT_DEFAULT;
        }
    }

    return zone_type_id::NULL_ID();
}

std::vector<zone_data> zone_manager::get_zones( const zone_type_id &type,
        const tripoint_abs_ms &where, const faction_id &fac, const zone_query_context *query ) const
{
    auto zones = std::vector<zone_data>();

    for( const zone_data &zone : this->zones ) {
        if( zone.get_type() == type && zone.get_faction() == fac ) {
            if( query ? query_contains( zone, where, *query ) : zone.has_inside( where ) ) {
                zones.emplace_back( zone );
            }
        }
    }

    return zones;
}

const zone_data *zone_manager::get_zone_at( const tripoint_abs_ms &where, bool loot_only,
        const faction_id &fac, const zone_query_context *query ) const
{
    auto const check = [&fac, loot_only, &where, query]( zone_data const & z ) {
        return z.get_faction() == fac &&
               ( !loot_only || z.get_type().str().substr( 0, 4 ) == "LOOT" ) &&
               ( query ? query_contains( z, where, *query ) : z.has_inside( where ) );
    };
    for( auto it = zones.rbegin(); it != zones.rend(); ++it ) {
        if( check( *it ) ) {
            return &*it;
        }
    }
    if( map *const here = zone_map( *this ) ) {
        auto const vzones = ccb::domains::maps::get_vehicle_zones( *here,
                            query ? where.z() : here->get_abs_sub().z() );
        for( zone_data *it : vzones ) {
            if( check( *it ) ) {
                return &*it;
            }
        }
    }
    return nullptr;
}

const zone_data *zone_manager::get_bottom_zone(
    const tripoint_abs_ms &where, const faction_id &fac ) const
{
    for( auto it = zones.rbegin(); it != zones.rend(); ++it ) {
        const zone_data &zone = *it;
        if( zone.get_faction() != fac ) {
            continue;
        }

        if( zone.has_inside( where ) ) {
            return &zone;
        }
    }
    if( map *const here = zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( auto it = vzones.rbegin(); it != vzones.rend(); ++it ) {
            const zone_data *zone = *it;
            if( zone->get_faction() != fac ) {
                continue;
            }

            if( zone->has_inside( where ) ) {
                return zone;
            }
        }
    }

    return nullptr;
}

// CAREFUL: This function has the ability to move the passed in zone reference depending on
// which constructor of the key-value pair we use which depends on new_zone being an rvalue or lvalue and constness.
// If you are passing new_zone from a non-const iterator, be prepared for a move! This
// may break some iterators like map iterators if you are less specific!
zone_data *zone_manager::create_vehicle_loot_zone( vehicle &vehicle,
        const tripoint_rel_ms &mount_point,
        zone_data &new_zone, map *pmap )
{
    //create a vehicle loot zone
    auto *previous_owner = new_zone.get_vehicle_owner().get();
    new_zone.set_is_vehicle( true );
    new_zone.set_vehicle_owner( vehicle );
    auto nz = vehicle.loot_zones.emplace( mount_point, new_zone );
    const vehicle_zone_locator locator{ vehicle.get_safe_reference(), nz->second.get_lifetime_identity() };
    if( map *const here = pmap == nullptr ? zone_map( *this ) : pmap ) {
        ccb::domains::maps::register_vehicle_zone( *here, &vehicle );
    }
    if( !rebind_vehicle_zone_locators( locator ) && previous_owner == nullptr ) {
        added_vzones.push_back( locator );
    }
    cache_vzones( pmap );
    return find_vehicle_zone( locator );
}

zone_data *zone_manager::add( const std::string &name, const zone_type_id &type,
                              const faction_id &fac,
                              const bool invert, const bool enabled, const tripoint_abs_ms &start,
                              const tripoint_abs_ms &end, const shared_ptr_fast<zone_options> &options,
                              bool silent, map *pmap, bool allow_vehicle_binding )
{
    map *const here = pmap == nullptr ? zone_map( *this ) : pmap;
    zone_data new_zone = zone_data( name, type, fac, invert, enabled, start, end, options );
    // only non personal zones can be vehicle zones
    if( allow_vehicle_binding && here != nullptr ) {
        optional_vpart_position const vp = here->veh_at( here->get_bub( start ) );
        if( vp && vp->vehicle().get_owner() == fac && vp.cargo() ) {
            // TODO:Allow for loot zones on vehicles to be larger than 1x1
            if( start == end &&
                ( silent || ccb::sim::prompts::confirm_gameplay_yn(
                      "clzones::bind_vehicle_cargo",
                      _( "Bind this zone to the cargo part here?" ) ) ) ) {
                // TODO: refactor zone options for proper validation code
                if( !silent &&
                    ( type == zone_type_FARM_PLOT || type == zone_type_CONSTRUCTION_BLUEPRINT ) ) {
                    ccb::sim::prompts::notify_gameplay_popup(
                        "clzones::invalid_vehicle_zone",
                        _( "You cannot add that type of zone to a vehicle." ) );
                    return nullptr;
                }

                return create_vehicle_loot_zone( vp->vehicle(), vp->mount_pos3(), new_zone, pmap );
            }
        }
    }

    //Create a regular zone
    zones.push_back( new_zone );

    cache_data();
    return &zones.back();
}

zone_data *zone_manager::add( const std::string &name, const zone_type_id &type,
                              const faction_id &fac,
                              const bool invert, const bool enabled, const tripoint_rel_ms &start,
                              const tripoint_rel_ms &end, const shared_ptr_fast<zone_options> &options, character_id owner )
{
    zone_data new_zone = zone_data( name, type, fac, invert, enabled, start, end, options );

    new_zone.personal_owner = owner.is_valid() ? owner : ( world() != nullptr ? world()->u().getID() :
                              character_id() );

    //Create a regular zone
    zones.push_back( new_zone );
    num_personal_zones++;
    cache_data();
    return &zones.back();
}

bool zone_manager::remove( zone_data &zone, map *pmap )
{
    for( auto it = zones.begin(); it != zones.end(); ++it ) {
        if( &zone == &*it ) {
            if( zone.get_is_displayed() ) {
                zone.toggle_display( *this );
            }
            // if removing a personal zone reduce the number of counted personal zones
            if( it->get_is_personal() ) {
                num_personal_zones--;
            }
            zones.erase( it );
            cache_data();
            return true;
        }
    }

    map *const here = pmap == nullptr ? zone_map( *this ) : pmap;
    if( here == nullptr ) {
        return false;
    }
    const std::optional<vehicle_zone_locator> maybe_locator = make_vehicle_zone_locator( zone, here );
    if( !maybe_locator ) {
        return false;
    }
    const vehicle_zone_locator &locator = *maybe_locator;
    zone_data *current_zone = find_vehicle_zone( locator );
    if( current_zone == nullptr ) {
        return false;
    }

    zone_data old_zone = zone_data( *current_zone );
    std::optional<std::size_t> changed_index;
    //If the zone was previously edited this session
    //Move original data out of changed
    for( std::size_t i = 0; i < changed_vzones.size(); ++i ) {
        if( changed_vzones[i].locator == locator ) {
            old_zone = zone_data( changed_vzones[i].original );
            changed_index = i;
            break;
        }
    }
    bool added = false;
    std::optional<std::size_t> added_index;
    //If the zone was added this session
    //remove from added, and don't add to removed
    for( std::size_t i = 0; i < added_vzones.size(); ++i ) {
        if( added_vzones[i] == locator ) {
            added = true;
            added_index = i;
            break;
        }
    }

    if( !ccb::domains::maps::deregister_vehicle_zone( here,  *current_zone ) ) {
        debugmsg( "Tried to remove a zone from an unloaded vehicle" );
        return false;
    }
    if( changed_index ) {
        changed_vzones.erase( changed_vzones.begin() + *changed_index );
    }
    if( added_index ) {
        added_vzones.erase( added_vzones.begin() + *added_index );
    }
    if( !added ) {
        removed_vzones.push_back( old_zone );
    }
    cache_vzones( pmap );
    return true;
}

void zone_manager::swap( zone_data &a, zone_data &b )
{
    if( a.get_is_vehicle() || b.get_is_vehicle() ) {
        //Current swap mechanic will change which vehicle the zone is on
        // TODO: track and update vehicle zone priorities?
        ccb::sim::prompts::notify_gameplay_popup(
            "clzones::swap_vehicle_zone",
            _( "You cannot change the order of vehicle loot zones." ) );
        return;
    }
    std::swap( a, b );
    invalidate_zone_queries();
}

namespace
{
void _rotate_zone( zone_manager &mgr, map &target_map, zone_data &zone, int turns )
{
    const point dim( SEEX * 2, SEEY * 2 );
    const tripoint_bub_ms a_start( 0, 0, target_map.get_abs_sub().z() );
    const tripoint_bub_ms a_end( SEEX * 2 - 1, SEEY * 2 - 1, a_start.z() );
    const tripoint_bub_ms z_start = target_map.get_bub( zone.get_start_point() );
    const tripoint_bub_ms z_end = target_map.get_bub( zone.get_end_point() );
    const inclusive_cuboid<tripoint_bub_ms> boundary( a_start, a_end );
    if( boundary.contains( z_start ) && boundary.contains( z_end ) ) {
        // don't rotate centered squares
        if( z_start.x() == z_start.y() && z_end.x() == z_end.y() &&
            z_start.x() + z_end.x() == a_end.x() ) {
            return;
        }
        point_bub_ms z_l_start = z_start.xy().rotate( turns, dim );
        point_bub_ms z_l_end = z_end.xy().rotate( turns, dim );
        tripoint_abs_ms first =
            target_map.get_abs( tripoint_bub_ms( std::min( z_l_start.x(), z_l_end.x() ),
                std::min( z_l_start.y(), z_l_end.y() ),
                z_start.z() ) );
        tripoint_abs_ms second =
            target_map.get_abs( tripoint_bub_ms( std::max( z_l_start.x(), z_l_end.x() ),
                std::max( z_l_start.y(), z_l_end.y() ),
                z_end.z() ) );
        zone.set_position( mgr, std::make_pair( first, second ), false, true, false, true );
    }
}

} // namespace

void zone_manager::rotate_zones( map &target_map, const int turns )
{
    if( turns == 0 ) {
        return;
    }

    for( zone_data &zone : zones ) {
        if( !zone.get_is_personal() && target_map.inbounds_z( zone.get_center_point().z() ) ) {
            _rotate_zone( *this, target_map, zone, turns );
        }
    }

    for( int z_level = target_map.supports_zlevels() ? -OVERMAP_DEPTH : target_map.get_abs_sub().z();
         z_level <= ( target_map.supports_zlevels() ? OVERMAP_HEIGHT : target_map.get_abs_sub().z() );
         z_level++ ) {
        for( zone_data *zone : ccb::domains::maps::get_vehicle_zones( target_map,  z_level ) ) {
            _rotate_zone( *this, target_map, *zone, turns );
        }
    }
}

std::vector<zone_manager::ref_zone_data> zone_manager::get_zones( const faction_id &fac )
{
    auto zones = std::vector<ref_zone_data>();

    for( zone_data &zone : this->zones ) {
        if( zone.get_faction() == fac ) {
            zones.emplace_back( zone );
        }
    }

    if( map *const here = zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( zone_data *zone : vzones ) {
            if( zone->get_faction() == fac ) {
                zones.emplace_back( *zone );
            }
        }
    }

    return zones;
}

std::vector<zone_manager::ref_const_zone_data> zone_manager::get_zones(
    const faction_id &fac ) const
{
    auto zones = std::vector<ref_const_zone_data>();

    for( const zone_data &zone : this->zones ) {
        if( zone.get_faction() == fac ) {
            zones.emplace_back( zone );
        }
    }

    if( map *const here = zone_map( *this ) ) {
        auto vzones = ccb::domains::maps::get_vehicle_zones( *here, here->get_abs_sub().z() );
        for( zone_data *zone : vzones ) {
            if( zone->get_faction() == fac ) {
                zones.emplace_back( *zone );
            }
        }
    }

    return zones;
}

bool zone_manager::has_personal_zones() const
{
    // if there are more than 0 personal zones
    return num_personal_zones > 0;
}

bool zone_manager::has_nonpersonal( const zone_type_id &type,
                                    const tripoint_abs_ms &where,
                                    const faction_id &fac ) const
{
    for( const zone_data &z : zones ) {
        if( !z.get_is_personal() && z.get_enabled() && z.get_type() == type &&
            z.get_faction() == fac && z.has_inside( where ) ) {
            return true;
        }
    }

    // Vehicle zones are never personal, but they must still count as non-personal
    // destinations/sources when NPCs are filtering out personal zones.
    if( map *const here = zone_map( *this ) ) {
        for( zone_data *z : ccb::domains::maps::get_vehicle_zones( *here, where.z() ) ) {
            if( z->get_enabled() && z->get_type() == type && z->get_faction() == fac &&
                z->has_inside( where ) ) {
                return true;
            }
        }
    }

    return false;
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

void zone_data::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "identity", identity );
    json.member( "name", name );
    json.member( "type", type );
    json.member( "faction", faction );
    json.member( "invert", invert );
    json.member( "enabled", enabled );
    json.member( "temporarily_disabled", temporarily_disabled );
    json.member( "is_vehicle", is_vehicle );
    json.member( "is_personal", is_personal );
    json.member( "personal_owner", personal_owner );
    json.member( "cached_shift", cached_shift );
    if( is_personal ) {
        json.member( "start", personal_start );
        json.member( "end", personal_end );
    } else {
        json.member( "start", start );
        json.member( "end", end );
    }
    json.member( "is_displayed", is_displayed );
    options_->serialize( json );
    json.end_object();
}

void zone_data::deserialize( const JsonObject &data )
{
    editing_draft = false;
    identity = data.get_string( "identity", "" );
    if( !valid_identity( identity ) ) {
        identity = new_identity();
    }
    lifetime_identity = std::make_shared<unsigned char>( 0 );
    vehicle_owner = safe_reference<vehicle>();
    data.allow_omitted_members();
    data.read( "name", name );
    // handle legacy zone types
    zone_type_id temp_type;
    data.read( "type", temp_type );
    const auto find_result = legacy_zone_types.find( temp_type.str() );
    if( find_result != legacy_zone_types.end() ) {
        type =  find_result->second;
    } else {
        type = temp_type;
    }
    if( data.has_member( "faction" ) ) {
        data.read( "faction", faction );
    } else {
        faction = your_fac;
    }
    data.read( "invert", invert );
    data.read( "enabled", enabled );
    data.read( "temporarily_disabled", temporarily_disabled );
    //Legacy support
    if( data.has_member( "is_vehicle" ) ) {
        data.read( "is_vehicle", is_vehicle );
    } else {
        is_vehicle = false;
    }
    if( data.has_member( "is_personal" ) ) {
        data.read( "is_personal", is_personal );
        data.read( "cached_shift", cached_shift );
    } else {
        is_personal = false;
        cached_shift = tripoint_abs_ms{};
    }
    personal_owner = character_id();
    data.read( "personal_owner", personal_owner );
    //Legacy support
    if( data.has_member( "start_x" ) ) {
        tripoint_abs_ms s;
        tripoint_abs_ms e;
        data.read( "start_x", s.x() );
        data.read( "start_y", s.y() );
        data.read( "start_z", s.z() );
        data.read( "end_x", e.x() );
        data.read( "end_y", e.y() );
        data.read( "end_z", e.z() );
        if( is_personal ) {
            personal_start = tripoint_rel_ms( s.raw() );
            personal_end = tripoint_rel_ms( e.raw() );
        } else {
            start = s;
            end = e;
        }
    } else {
        if( is_personal ) {
            data.read( "start", personal_start );
            data.read( "end", personal_end );
        } else {
            data.read( "start", start );
            data.read( "end", end );
        }
    }
    if( data.has_member( "is_displayed" ) ) {
        data.read( "is_displayed", is_displayed );
    } else {
        is_displayed = false;
    }
    auto new_options = zone_options::create( type );
    new_options->deserialize( data );
    options_ = new_options;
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

bool zone_manager::zone_edited( zone_data &zone )
{
    if( zone.editing_draft ) {
        return true;
    }
    invalidate_zone_queries();
    if( !zone.get_is_vehicle() ) {
        return true;
    }

    map *const here = zone_map( *this );
    const std::optional<vehicle_zone_locator> maybe_locator =
        here != nullptr ? make_vehicle_zone_locator( zone, here ) : std::nullopt;
    if( !maybe_locator || find_vehicle_zone( *maybe_locator ) == nullptr ) {
        debugmsg( "Could not snapshot vehicle zone before editing" );
        return false;
    }
    const vehicle_zone_locator &locator = *maybe_locator;

    //Check if this zone has already been stored
    for( const changed_vehicle_zone &changed_vzone : changed_vzones ) {
        if( changed_vzone.locator == locator ) {
            return true;
        }
    }

    //Add it to the list of changed zones
    changed_vzones.push_back( { locator, zone_data( zone ) } );
    return true;
}

void zone_manager::revert_vzones()
{
    if( map *const here = zone_map( *this ) ) {
        for( zone_data zone : removed_vzones ) {
            //Code is copied from add() to avoid yn query
            const tripoint_bub_ms pos = here->get_bub( zone.get_start_point() );
            if( const std::optional<vpart_reference> vp = here->veh_at( pos ).cargo() ) {
                zone.set_is_vehicle( true );
                zone.set_vehicle_owner( vp->vehicle() );
                vp->vehicle().loot_zones.emplace( vp->mount_pos3(), zone );
                ccb::domains::maps::register_vehicle_zone( *here, &vp->vehicle() );
                cache_vzones();
            }
        }
    }
    for( const changed_vehicle_zone &changed_vzone : changed_vzones ) {
        zone_data *zone = find_vehicle_zone( changed_vzone.locator );
        if( zone == nullptr ) {
            continue;
        }
        *zone = changed_vzone.original;
        if( vehicle *owner = changed_vzone.locator.owner.get() ) {
            owner->zones_dirty = true;
        }
    }
    for( const vehicle_zone_locator &locator : added_vzones ) {
        erase_vehicle_zone( locator );
    }
    cache_vzones();
}

bool zone_manager::same_lifetime_identity( const std::weak_ptr<const void> &lhs,
        const std::weak_ptr<const void> &rhs )
{
    return !lhs.expired() && !rhs.expired() &&
           !lhs.owner_before( rhs ) && !rhs.owner_before( lhs );
}

std::optional<zone_manager::vehicle_zone_locator> zone_manager::make_vehicle_zone_locator(
    zone_data &zone, map *pmap )
{
    if( !zone.get_is_vehicle() ) {
        return std::nullopt;
    }

    const std::weak_ptr<const void> identity = zone.get_lifetime_identity();
    if( identity.expired() ) {
        return std::nullopt;
    }

    safe_reference<vehicle> owner_reference = zone.get_vehicle_owner();
    if( vehicle *owner = owner_reference.get() ) {
        return vehicle_zone_locator{ owner->get_safe_reference(), identity };
    }

    if( pmap == nullptr ) {
        return std::nullopt;
    }

    for( const wrapped_vehicle &wrapped : pmap->get_vehicles() ) {
        vehicle *owner = wrapped.v;
        if( owner == nullptr ) {
            continue;
        }
        for( auto &entry : owner->loot_zones ) {
            if( &entry.second == &zone ) {
                zone.set_vehicle_owner( *owner );
                return vehicle_zone_locator{ owner->get_safe_reference(), identity };
            }
        }
    }

    return std::nullopt;
}

bool zone_manager::rebind_vehicle_zone_locators( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return false;
    }

    bool rebound = false;
    for( vehicle_zone_locator &existing : added_vzones ) {
        if( same_lifetime_identity( existing.identity, locator.identity ) ) {
            existing.owner = locator.owner;
            rebound = true;
        }
    }
    for( changed_vehicle_zone &existing : changed_vzones ) {
        if( same_lifetime_identity( existing.locator.identity, locator.identity ) ) {
            existing.locator.owner = locator.owner;
            existing.original.set_vehicle_owner( *owner );
            rebound = true;
        }
    }
    return rebound;
}

zone_data *zone_manager::find_vehicle_zone( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return nullptr;
    }

    for( auto &entry : owner->loot_zones ) {
        const std::weak_ptr<const void> entry_identity = entry.second.get_lifetime_identity();
        if( same_lifetime_identity( locator.identity, entry_identity ) ) {
            return &entry.second;
        }
    }

    return nullptr;
}

bool zone_manager::erase_vehicle_zone( const vehicle_zone_locator &locator )
{
    vehicle *owner = locator.owner.get();
    if( owner == nullptr || locator.identity.expired() ) {
        return false;
    }

    for( auto it = owner->loot_zones.begin(); it != owner->loot_zones.end(); ++it ) {
        const std::weak_ptr<const void> entry_identity = it->second.get_lifetime_identity();
        if( same_lifetime_identity( locator.identity, entry_identity ) ) {
            owner->loot_zones.erase( it );
            return true;
        }
    }

    return false;
}

void mapgen_place_zone( tripoint_abs_ms const &start, tripoint_abs_ms const &end,
                        zone_type_id const &type,
                        faction_id const &fac, std::string const &name, std::string const &filter,
                        map *pmap )
{
    zone_manager *const mgr = ( pmap != nullptr && pmap->world() != nullptr ) ? pmap->world()->zones() :
                              // STEP3-LEGACY-WRAPPER (LF-ONLY)
                              ( g != nullptr ? g->runtime().zones() : nullptr );
    if( mgr == nullptr ) {
        return;
    }
    auto options = zone_options::create( type );
    tripoint_abs_ms const s_ = std::min( start, end );
    tripoint_abs_ms const e_ = std::max( start, end );
    if( type == zone_type_LOOT_CUSTOM || type == zone_type_LOOT_ITEM_GROUP ) {
        if( options->options_kind() == zone_options_kind::loot ) {
            options->set_mark_value( filter );
        }
    }
    mgr->add( name, type, fac, false, true, s_, e_, options, true, pmap );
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

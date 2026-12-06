#include "domains/systems/test_data.h"

#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/pocket_type.h"  // IWYU pragma: keep // need full type to read from json

// Define the static class varaibles
std::set<itype_id> test_data::legacy_to_hit;
std::set<itype_id> test_data::known_bad;
std::set<itype_id> test_data::known_bad_calorie;
std::set<itype_id> test_data::known_bad_uncraft;
std::vector<pulp_test_data> test_data::pulp_test;
std::vector<std::regex> test_data::overmap_terrain_coverage_whitelist;
std::map<vproto_id, std::vector<double>> test_data::drag_data;
std::map<vproto_id, efficiency_data> test_data::eff_data;
std::map<itype_id, double> test_data::expected_dps;
std::map<spawn_type, std::vector<container_spawn_test_data>> test_data::container_spawn_data;
std::map<std::string, pocket_mod_test_data> test_data::pocket_mod_data;
std::map<std::string, npc_boarding_test_data> test_data::npc_boarding_data;
std::vector<bash_test_set> test_data::bash_tests;
std::map<std::string, item_demographic_test_data> test_data::item_demographics;

void efficiency_data::deserialize( const JsonObject &jo )
{
    jo.read( "forward", forward );
    jo.read( "reverse", reverse );
}

void container_spawn_test_data::deserialize( const JsonObject &jo )
{
    jo.read( "given", given );
    jo.read( "expected", expected_amount );

    if( jo.has_member( "group" ) ) {
        jo.read( "group", group );
    }
    if( jo.has_member( "recipe" ) ) {
        jo.read( "recipe", recipe );
    }
    if( jo.has_member( "vehicle" ) ) {
        jo.read( "vehicle", vehicle );
    }
    if( jo.has_member( "profession" ) ) {
        jo.read( "profession", profession );
    }
    if( jo.has_member( "item" ) ) {
        jo.read( "item", item );
    }
    if( jo.has_member( "charges" ) ) {
        jo.read( "charges", charges );
    }
}

void pocket_mod_test_data::deserialize( const JsonObject &jo )
{
    jo.read( "base_item", base_item );
    jo.read( "mod_item", mod_item );
    jo.read( "expected_pockets", expected_pockets );
}

void npc_boarding_test_data::deserialize( const JsonObject &jo )
{
    jo.read( "vehicle", veh_prototype );
    jo.read( "player_pos", player_pos );
    jo.read( "npc_pos", npc_pos );
    jo.read( "npc_target", npc_target );
}

void bash_test_loadout::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "strength", strength );
    mandatory( jo, false, "expected_ability", expected_smash_ability );
    optional( jo, false, "worn", worn );
    optional( jo, false, "wielded", wielded, std::nullopt );
}

void single_bash_test::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    mandatory( jo, false, "loadout", loadout );
    optional( jo, false, "furn_tries", furn_tries );
    optional( jo, false, "ter_tries", ter_tries );
}

void bash_test_set::deserialize( const JsonObject &jo )
{
    optional( jo, false, "furn", tested_furn );
    optional( jo, false, "ter", tested_ter );
    mandatory( jo, false, "tests", tests );
}

void item_demographic_test_data::deserialize( const JsonObject &jo )
{
    if( !jo.has_member( "type" ) ) {
        for( const JsonMember &member : jo ) {
            std::string name = member.name();
            itype_id itm_id = itype_id( name );
            int item_weight = member.get_int();
            item_weights[itm_id] = item_weight;
        }
        return;
    }
    std::string type;
    jo.read( "type", type );
    groups[type].first = jo.get_int( "weight" );
    JsonObject demo_list = jo.get_object( "items" );
    for( const JsonMember &member : demo_list ) {
        std::string name = member.name();
        itype_id itm_id = itype_id( name );
        int item_weight = member.get_int();
        item_weights[itm_id] = item_weight;
        groups[type].second[itm_id] = item_weight;
    }
}

namespace
{

template<typename T>
void insert_set_array( const JsonObject &jo, const char *key, std::set<T> &dest )
{
    if( jo.has_array( key ) ) {
        std::set<T> loaded;
        jo.read( key, loaded );
        dest.insert( loaded.begin(), loaded.end() );
    }
}

template<typename Map>
void insert_object_map( const JsonObject &jo, const char *key, Map &dest )
{
    if( jo.has_object( key ) ) {
        Map loaded;
        jo.read( key, loaded );
        dest.insert( loaded.begin(), loaded.end() );
    }
}

void load_pulp_testing_data( const JsonObject &jo, std::vector<pulp_test_data> &out )
{
    if( !jo.has_array( "pulp_testing_data" ) ) {
        return;
    }
    for( JsonObject job : jo.get_array( "pulp_testing_data" ) ) {
        std::string name;
        int pulp_time = 0;
        std::vector<itype_id> items;
        std::map<skill_id, int> skills;
        bool profs = false;
        mtype_id corpse;

        job.read( "name", name );
        job.read( "pulp_time", pulp_time );
        job.read( "items", items );
        profs = job.get_bool( "proficiencies", false );
        job.read( "corpse", corpse );

        if( job.has_array( "skills" ) ) {
            for( JsonObject job_skills : job.get_array( "skills" ) ) {
                skills.emplace( job_skills.get_string( "skill" ), job_skills.get_int( "level" ) );
            }
        }

        out.push_back( { name, pulp_time, items, skills, profs, corpse } );
    }
}

void load_overmap_whitelist( const JsonObject &jo, std::vector<std::regex> &out )
{
    if( !jo.has_array( "overmap_terrain_coverage_whitelist" ) ) {
        return;
    }
    std::vector<std::string> entries;
    jo.read( "overmap_terrain_coverage_whitelist", entries );
    for( const std::string &o : entries ) {
        out.emplace_back( o );
    }
}

void load_spawn_data(
    const JsonObject &jo,
    std::map<spawn_type, std::vector<container_spawn_test_data>> &out )
{
    if( !jo.has_object( "spawn_data" ) ) {
        return;
    }
    static constexpr std::pair<const char *, spawn_type> spawn_keys[] = {
        { "group", spawn_type::item_group },
        { "recipe", spawn_type::recipe },
        { "vehicle", spawn_type::vehicle },
        { "profession", spawn_type::profession },
        { "map", spawn_type::map },
    };
    JsonObject spawn_jo = jo.get_object( "spawn_data" );
    for( const auto &[key, stype] : spawn_keys ) {
        if( spawn_jo.has_array( key ) ) {
            std::vector<container_spawn_test_data> loaded;
            spawn_jo.read( key, loaded );
            out[stype].insert( out[stype].end(), loaded.begin(), loaded.end() );
        }
    }
}

void load_item_demographics(
    const JsonObject &jo,
    std::map<std::string, item_demographic_test_data> &out )
{
    if( !jo.has_object( "item_demographics" ) ) {
        return;
    }
    item_demographic_test_data data;
    std::string category;
    const JsonObject demo_obj = jo.get_object( "item_demographics" );
    demo_obj.read( "category", category );
    demo_obj.read( "tests", data.tests );
    demo_obj.read( "ignored_items", data.ignored_items );
    JsonArray demo_list = demo_obj.get_array( "items" );
    while( demo_list.has_more() ) {
        demo_list.read_next( data );
    }
    // This does not support merging, so only add one instance of each category.
    out[category] = data;
}

} // namespace

void test_data::load( const JsonObject &jo )
{
    // It's probably not necessary, but these are set up to
    // extend existing data instead of overwrite it.
    insert_set_array( jo, "legacy_to_hit", legacy_to_hit );
    insert_set_array( jo, "known_bad", known_bad );
    insert_set_array( jo, "known_bad_calorie", known_bad_calorie );
    insert_set_array( jo, "known_bad_uncraft", known_bad_uncraft );
    // yes, we populate the same list for both good and bad uncrafts
    insert_set_array( jo, "known_good_uncraft", known_bad_uncraft );

    load_pulp_testing_data( jo, pulp_test );
    load_overmap_whitelist( jo, overmap_terrain_coverage_whitelist );

    insert_object_map( jo, "drag_data", drag_data );
    insert_object_map( jo, "efficiency_data", eff_data );
    insert_object_map( jo, "expected_dps", expected_dps );

    if( jo.has_object( "bash_test" ) ) {
        bash_test_set loaded;
        optional( jo, false, "bash_test", loaded );
        bash_tests.push_back( loaded );
    }

    load_spawn_data( jo, container_spawn_data );
    insert_object_map( jo, "pocket_mod_data", pocket_mod_data );
    insert_object_map( jo, "npc_boarding_data", npc_boarding_data );
    load_item_demographics( jo, item_demographics );
}

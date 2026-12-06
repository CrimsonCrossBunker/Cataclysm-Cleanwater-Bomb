#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <array>
#include <list>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/item_contents.h"
#include "domains/systems/json.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/weather.h"

static const anatomy_id anatomy_human_anatomy( "human_anatomy" );

namespace ccb::internal::savegame_split
{

std::unordered_map<ter_str_id, std::pair<ter_str_id, furn_str_id>> &ter_migrations()
{
    static std::unordered_map<ter_str_id, std::pair<ter_str_id, furn_str_id>> instance;
    return instance;
}

std::unordered_map<furn_str_id, std::pair<ter_str_id, furn_str_id>> &furn_migrations()
{
    static std::unordered_map<furn_str_id, std::pair<ter_str_id, furn_str_id>> instance;
    return instance;
}

std::unordered_map<trap_str_id, trap_str_id> &tr_migrations()
{
    static std::unordered_map<trap_str_id, trap_str_id> instance;
    return instance;
}

std::unordered_map<field_type_str_id, field_type_str_id> &field_migrations()
{
    static std::unordered_map<field_type_str_id, field_type_str_id> instance;
    return instance;
}

std::set<itype_id> &charge_removal_blacklist()
{
    static std::set<itype_id> instance;
    return instance;
}

std::set<itype_id> &temperature_removal_blacklist()
{
    static std::set<itype_id> instance;
    return instance;
}

tripoint_bub_ms read_legacy_creature_pos( const JsonObject &data )
{
    tripoint_bub_ms pos;
    if( !data.read( "posx", pos.x() ) || !data.read( "posy", pos.y() ) ||
        !data.read( "posz", pos.z() ) ) {
        debugmsg( R"(Bad Creature JSON: neither "location" nor "posx", "posy", "posz" found)" );
    }
    return pos;
}

void split_loaded_stackable_container_contents( std::list<item> &items )
{
    if( std::none_of( items.begin(), items.end(), stackable_container_contents_need_split ) ) {
        return;
    }

    std::list<item> corrected;
    for( item &it : items ) {
        if( stackable_container_contents_need_split( it ) ) {
            item empty_stack;
            split_stackable_container_contents_from_stack( it, empty_stack );
            corrected.emplace_back( std::move( it ) );
            corrected.emplace_back( std::move( empty_stack ) );
        } else {
            corrected.emplace_back( std::move( it ) );
        }
    }
    items = std::move( corrected );
}

void split_loaded_stackable_container_contents( std::vector<item> &items )
{
    const size_t split_count = static_cast<size_t>( std::count_if(
            items.begin(), items.end(), stackable_container_contents_need_split ) );
    if( split_count == 0 ) {
        return;
    }

    std::vector<item> corrected;
    corrected.reserve( items.size() + split_count );
    for( item &it : items ) {
        if( stackable_container_contents_need_split( it ) ) {
            item empty_stack;
            split_stackable_container_contents_from_stack( it, empty_stack );
            corrected.emplace_back( std::move( it ) );
            corrected.emplace_back( std::move( empty_stack ) );
        } else {
            corrected.emplace_back( std::move( it ) );
        }
    }
    items = std::move( corrected );
}

void load_legacy_character_body_parts( Character &who, const JsonObject &data )
{
    // TEMPORARY until 0.F
    if( data.has_array( "hp_cur" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 6> hp_cur;
        data.read( "hp_cur", hp_cur );
        std::array<int, 6> hp_max;
        data.read( "hp_max", hp_max );
        who.set_part_hp_cur( bodypart_id( "head" ), hp_cur[0] );
        who.set_part_hp_max( bodypart_id( "head" ), hp_max[0] );
        who.set_part_hp_cur( bodypart_id( "torso" ), hp_cur[1] );
        who.set_part_hp_max( bodypart_id( "torso" ), hp_max[1] );
        who.set_part_hp_cur( bodypart_id( "arm_l" ), hp_cur[2] );
        who.set_part_hp_max( bodypart_id( "arm_l" ), hp_max[2] );
        who.set_part_hp_cur( bodypart_id( "arm_r" ), hp_cur[3] );
        who.set_part_hp_max( bodypart_id( "arm_r" ), hp_max[3] );
        who.set_part_hp_cur( bodypart_id( "leg_l" ), hp_cur[4] );
        who.set_part_hp_max( bodypart_id( "leg_l" ), hp_max[4] );
        who.set_part_hp_cur( bodypart_id( "leg_r" ), hp_cur[5] );
        who.set_part_hp_max( bodypart_id( "leg_r" ), hp_max[5] );
    }
    if( data.has_array( "damage_bandaged" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 6> damage_bandaged;
        data.read( "damage_bandaged", damage_bandaged );
        who.set_part_damage_bandaged( bodypart_id( "head" ), damage_bandaged[0] );
        who.set_part_damage_bandaged( bodypart_id( "torso" ), damage_bandaged[1] );
        who.set_part_damage_bandaged( bodypart_id( "arm_l" ), damage_bandaged[2] );
        who.set_part_damage_bandaged( bodypart_id( "arm_r" ), damage_bandaged[3] );
        who.set_part_damage_bandaged( bodypart_id( "leg_l" ), damage_bandaged[4] );
        who.set_part_damage_bandaged( bodypart_id( "leg_r" ), damage_bandaged[5] );
    }
    if( data.has_array( "damage_disinfected" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 6> damage_disinfected;
        data.read( "damage_disinfected", damage_disinfected );
        who.set_part_damage_disinfected( bodypart_id( "head" ), damage_disinfected[0] );
        who.set_part_damage_disinfected( bodypart_id( "torso" ), damage_disinfected[1] );
        who.set_part_damage_disinfected( bodypart_id( "arm_l" ), damage_disinfected[2] );
        who.set_part_damage_disinfected( bodypart_id( "arm_r" ), damage_disinfected[3] );
        who.set_part_damage_disinfected( bodypart_id( "leg_l" ), damage_disinfected[4] );
        who.set_part_damage_disinfected( bodypart_id( "leg_r" ), damage_disinfected[5] );
    }
    if( data.has_array( "healed_24h" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 6> healed_total;
        data.read( "healed_24h", healed_total );
        who.set_part_healed_total( bodypart_id( "head" ), healed_total[0] );
        who.set_part_healed_total( bodypart_id( "torso" ), healed_total[1] );
        who.set_part_healed_total( bodypart_id( "arm_l" ), healed_total[2] );
        who.set_part_healed_total( bodypart_id( "arm_r" ), healed_total[3] );
        who.set_part_healed_total( bodypart_id( "leg_l" ), healed_total[4] );
        who.set_part_healed_total( bodypart_id( "leg_r" ), healed_total[5] );
    }
    if( data.has_array( "body_wetness" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 12> body_wetness;
        body_wetness.fill( 0 );
        data.read( "body_wetness", body_wetness );
        who.set_part_wetness( bodypart_id( "torso" ), body_wetness[0] );
        who.set_part_wetness( bodypart_id( "head" ), body_wetness[1] );
        who.set_part_wetness( bodypart_id( "eyes" ), body_wetness[2] );
        who.set_part_wetness( bodypart_id( "mouth" ), body_wetness[3] );
        who.set_part_wetness( bodypart_id( "arm_l" ), body_wetness[4] );
        who.set_part_wetness( bodypart_id( "arm_r" ), body_wetness[5] );
        who.set_part_wetness( bodypart_id( "hand_l" ), body_wetness[6] );
        who.set_part_wetness( bodypart_id( "hand_r" ), body_wetness[7] );
        who.set_part_wetness( bodypart_id( "leg_l" ), body_wetness[8] );
        who.set_part_wetness( bodypart_id( "leg_r" ), body_wetness[9] );
        who.set_part_wetness( bodypart_id( "foot_l" ), body_wetness[10] );
        who.set_part_wetness( bodypart_id( "foot_r" ), body_wetness[11] );
    }
    if( data.has_array( "temp_cur" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<units::temperature, 12> temp_cur;
        temp_cur.fill( BODYTEMP_NORM );
        data.read( "temp_cur", temp_cur );
        who.set_part_temp_cur( bodypart_id( "torso" ), temp_cur[0] );
        who.set_part_temp_cur( bodypart_id( "head" ), temp_cur[1] );
        who.set_part_temp_cur( bodypart_id( "eyes" ), temp_cur[2] );
        who.set_part_temp_cur( bodypart_id( "mouth" ), temp_cur[3] );
        who.set_part_temp_cur( bodypart_id( "arm_l" ), temp_cur[4] );
        who.set_part_temp_cur( bodypart_id( "arm_r" ), temp_cur[5] );
        who.set_part_temp_cur( bodypart_id( "hand_l" ), temp_cur[6] );
        who.set_part_temp_cur( bodypart_id( "hand_r" ), temp_cur[7] );
        who.set_part_temp_cur( bodypart_id( "leg_l" ), temp_cur[8] );
        who.set_part_temp_cur( bodypart_id( "leg_r" ), temp_cur[9] );
        who.set_part_temp_cur( bodypart_id( "foot_l" ), temp_cur[10] );
        who.set_part_temp_cur( bodypart_id( "foot_r" ), temp_cur[11] );
    }
    if( data.has_array( "temp_conv" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<units::temperature, 12> temp_conv;
        temp_conv.fill( BODYTEMP_NORM );
        data.read( "temp_conv", temp_conv );
        who.set_part_temp_conv( bodypart_id( "torso" ), temp_conv[0] );
        who.set_part_temp_conv( bodypart_id( "head" ), temp_conv[1] );
        who.set_part_temp_conv( bodypart_id( "eyes" ), temp_conv[2] );
        who.set_part_temp_conv( bodypart_id( "mouth" ), temp_conv[3] );
        who.set_part_temp_conv( bodypart_id( "arm_l" ), temp_conv[4] );
        who.set_part_temp_conv( bodypart_id( "arm_r" ), temp_conv[5] );
        who.set_part_temp_conv( bodypart_id( "hand_l" ), temp_conv[6] );
        who.set_part_temp_conv( bodypart_id( "hand_r" ), temp_conv[7] );
        who.set_part_temp_conv( bodypart_id( "leg_l" ), temp_conv[8] );
        who.set_part_temp_conv( bodypart_id( "leg_r" ), temp_conv[9] );
        who.set_part_temp_conv( bodypart_id( "foot_l" ), temp_conv[10] );
        who.set_part_temp_conv( bodypart_id( "foot_r" ), temp_conv[11] );
    }
    if( data.has_array( "frostbite_timer" ) ) {
        who.set_anatomy( anatomy_human_anatomy );
        who.set_body();
        std::array<int, 12> frostbite_timer;
        frostbite_timer.fill( 0 );
        data.read( "frostbite_timer", frostbite_timer );
        who.set_part_frostbite_timer( bodypart_id( "torso" ), frostbite_timer[0] );
        who.set_part_frostbite_timer( bodypart_id( "head" ), frostbite_timer[1] );
        who.set_part_frostbite_timer( bodypart_id( "eyes" ), frostbite_timer[2] );
        who.set_part_frostbite_timer( bodypart_id( "mouth" ), frostbite_timer[3] );
        who.set_part_frostbite_timer( bodypart_id( "arm_l" ), frostbite_timer[4] );
        who.set_part_frostbite_timer( bodypart_id( "arm_r" ), frostbite_timer[5] );
        who.set_part_frostbite_timer( bodypart_id( "hand_l" ), frostbite_timer[6] );
        who.set_part_frostbite_timer( bodypart_id( "hand_r" ), frostbite_timer[7] );
        who.set_part_frostbite_timer( bodypart_id( "leg_l" ), frostbite_timer[8] );
        who.set_part_frostbite_timer( bodypart_id( "leg_r" ), frostbite_timer[9] );
        who.set_part_frostbite_timer( bodypart_id( "foot_l" ), frostbite_timer[10] );
        who.set_part_frostbite_timer( bodypart_id( "foot_r" ), frostbite_timer[11] );
    }
}

} // namespace ccb::internal::savegame_split

void serialize( const item_comp &value, JsonOut &jsout )
{
    jsout.start_object();

    jsout.member( "type", value.type );
    jsout.member( "count", value.count );
    jsout.member( "recoverable", value.recoverable );

    jsout.end_object();
}

void deserialize( item_comp &value, const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "type", value.type );
    jo.read( "count", value.count );
    jo.read( "recoverable", value.recoverable );
}

#include <algorithm>
#include <initializer_list>
#include <list>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/bodypart.h"
#include "cata_catch.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/systems/messages.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const ammotype ammo_battery( "battery" );
static const damage_type_id damage_bash( "bash" );
static const flag_id json_flag_IRREMOVABLE( "IRREMOVABLE" );
static const itype_id itype_UPS_ON( "UPS_ON" );
static const itype_id itype_backpack( "backpack" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_battery_bionic( "battery_bionic" );
static const itype_id itype_battery_ups( "battery_ups" );
static const itype_id itype_methanol_fuel_cell( "methanol_fuel_cell" );
static const itype_id itype_rebreather_cartridge_regen( "rebreather_cartridge_regen" );
static const itype_id itype_rm13_armor( "rm13_armor" );
static const itype_id itype_rm13_armor_on( "rm13_armor_on" );
static const itype_id itype_rm13_armor_rebreather_on( "rm13_armor_rebreather_on" );
static const itype_id itype_rm13_battery( "rm13_battery" );
static const sub_bodypart_str_id sub_body_part_torso_upper( "torso_upper" );

TEST_CASE( "rm13_default_battery_can_be_unloaded", "[item][battery][rm13]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    item armor( itype_rm13_armor );
    armor.ammo_set( itype_battery, 5000 );
    REQUIRE( ccb::domains::items::magazine_current( armor ) != nullptr );
    REQUIRE( ccb::domains::items::magazine_current( armor )->typeId() == itype_rm13_battery );
    CHECK_FALSE( ccb::domains::items::magazine_current( armor )->has_flag( json_flag_IRREMOVABLE ) );
    REQUIRE( ccb::domains::items::ammo_remaining_in_pocket( armor,  "battery" ) == 5000 );
    item_location carried = you.i_add( armor );
    REQUIRE( ccb::domains::character::unload( you,  carried, true ) );
    CHECK( ccb::domains::items::magazine_current( *(carried) ) == nullptr );
    CHECK( ccb::domains::items::ammo_remaining_in_pocket( *(carried),  "battery" ) == 0 );
    CHECK( ccb::domains::items::can_reload_with( *(carried),  item( itype_rm13_battery ), true ) );
}

TEST_CASE( "rm13_magazine_wells_hold_one_magazine", "[item][battery][rm13]" )
{
    item armor( itype_rm13_armor );
    ccb::domains::items::dress_magazine_wells( armor,  true, true );
    REQUIRE( ccb::domains::items::magazines_current( armor ).size() == 2 );
    CHECK( ccb::domains::items::ammo_remaining_in_pocket( armor,  "battery" ) == 5000 );
    CHECK_FALSE( ccb::domains::items::pocket_by_id( armor,  "battery" )->can_contain(
                     item( itype_rm13_battery ) ).success() );
    CHECK_FALSE( ccb::domains::items::pocket_by_id( armor,  "rebreather" )->can_contain(
                     item( itype_rebreather_cartridge_regen ) ).success() );
    ccb::domains::items::dress_magazine_wells( armor,  true, true );
    CHECK( ccb::domains::items::magazines_current( armor ).size() == 2 );
}

TEST_CASE( "rm13_item_group_populates_default_magazines", "[item][battery][rm13][item_group]" )
{
    item armor( itype_rm13_armor );
    Item_modifier modifier;
    modifier.with_ammo = 100;
    modifier.with_magazine = 100;
    modifier.modify( armor, "RM13 default magazine regression" );
    REQUIRE( ccb::domains::items::magazines_current( armor ).size() == 2 );
    CHECK( ccb::domains::items::ammo_remaining_in_pocket( armor,  "battery" ) == 5000 );
    REQUIRE( ccb::domains::items::pocket_by_id( armor,  "rebreather" )->magazine_current() != nullptr );
    CHECK( ccb::domains::items::pocket_by_id( armor,  "rebreather" )->magazine_current()->typeId() ==
           itype_rebreather_cartridge_regen );
}

TEST_CASE( "rm13_power_mod_removes_only_battery_well", "[item][battery][toolmod][rm13][save]" )
{
    const itype_id mod = GENERATE( itype_battery_ups, itype_battery_bionic );
    const itype_id armor_type = GENERATE( itype_rm13_armor, itype_rm13_armor_on,
                                          itype_rm13_armor_rebreather_on );
    item armor( armor_type );
    REQUIRE( armor.put_in( item( itype_rebreather_cartridge_regen ),
                           pocket_type::MAGAZINE_WELL ).success() );
    const int rebreather_charges = ccb::domains::items::ammo_remaining_in_pocket( armor,  "rebreather" );
    REQUIRE( armor.put_in( item( mod ), pocket_type::MOD ).success() );
    for( const itype_id &state : {
             armor_type, itype_rm13_armor_on, itype_rm13_armor
         } ) {
        armor.convert( state );
        ccb::domains::items::dress_magazine_wells( armor,  true, false );
        CHECK( ccb::domains::items::pocket_by_id( armor,  "battery" ) == nullptr );
        REQUIRE( ccb::domains::items::pocket_by_id( armor,  "rebreather" ) != nullptr );
        CHECK( ccb::domains::items::ammo_capacity( armor,  ammo_battery ) == 0 );
        CHECK_FALSE( ccb::domains::items::is_chargeable( armor ) );
        CHECK_FALSE( ccb::domains::items::can_reload_with( armor,  item( itype_rm13_battery ), false ) );
        CHECK( ccb::domains::items::can_reload_with( armor,  item( itype_rebreather_cartridge_regen ), false ) );
        CHECK( ccb::domains::items::magazines_current( armor ).size() == 1 );
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( armor,  "rebreather" ) == rebreather_charges );
        std::ostringstream stream;
        JsonOut json( stream );
        armor.serialize( json );
        item restored;
        restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
        armor = restored;
        CHECK( ccb::domains::items::pocket_by_id( armor,  "battery" ) == nullptr );
        CHECK( ccb::domains::items::magazines_current( armor ).size() == 1 );
        CHECK( ccb::domains::items::ammo_remaining_in_pocket( armor,  "rebreather" ) == rebreather_charges );
    }
}

TEST_CASE( "rm13_power_mod_consumes_external_energy", "[item][battery][toolmod][rm13]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    you.inventory_state().worn.wear_item( you, item( itype_backpack ), false, false );
    map &here = get_map();
    const bool ups_power = GENERATE( false, true );
    const bool rebreather = GENERATE( false, true );
    item armor( rebreather ? itype_rm13_armor_rebreather_on : itype_rm13_armor_on );
    REQUIRE( armor.put_in( item( ups_power ? itype_battery_ups : itype_battery_bionic ),
                           pocket_type::MOD ).success() );
    if( rebreather ) {
        item cartridge( itype_rebreather_cartridge_regen );
        cartridge.ammo_set( cartridge.ammo_default() );
        REQUIRE( armor.put_in( cartridge,
                               pocket_type::MAGAZINE_WELL ).success() );
    }
    CHECK( ccb::domains::items::consume_tool_uses( armor,  1, here, you.pos_bub(), &you ) == 0 );
    const int rebreather_before = ccb::domains::items::ammo_remaining_in_pocket( armor,  "rebreather" );
    if( ups_power ) {
        item ups( itype_UPS_ON );
        item battery( ccb::domains::items::magazine_default( ups ) );
        battery.ammo_set( battery.ammo_default(), 10 );
        REQUIRE( ups.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
        you.i_add( ups );
        REQUIRE( ccb::domains::character::available_ups( you ) == 10_kJ );
    } else {
        ccb::domains::character::set_max_power_level( you,  10_kJ );
        you.set_power_level( 10_kJ );
    }
    REQUIRE( ccb::domains::items::consume_tool_uses( armor,  1, here, you.pos_bub(), &you ) == 1 );
    const units::energy remaining = ups_power ? ccb::domains::character::available_ups( you ) : you.get_power_level();
    CHECK( remaining == ( rebreather ? 7_kJ : 9_kJ ) );
    CHECK( ccb::domains::items::ammo_remaining_in_pocket( armor,  "rebreather" ) ==
           rebreather_before - ( rebreather ? 1 : 0 ) );
    CHECK( ccb::domains::items::pocket_by_id( armor,  "battery" ) == nullptr );
    CHECK_FALSE( ccb::domains::items::is_chargeable( armor ) );
}

TEST_CASE( "external_power_mod_removes_battery_only_tool_wells", "[item][battery][toolmod]" )
{
    const itype_id mod = GENERATE( itype_battery_ups, itype_battery_bionic );
    const std::string tool_id = GENERATE( "diving_flashlight_small_hipower", "wearable_light" );
    item tool{ itype_id( tool_id ) };
    REQUIRE( tool.put_in( item( mod ), pocket_type::MOD ).success() );
    CHECK_FALSE( ccb::domains::items::has_pocket_type( tool,  pocket_type::MAGAZINE_WELL ) );
    CHECK( ccb::domains::items::ammo_capacity( tool,  ammo_battery ) == 0 );
    CHECK_FALSE( ccb::domains::items::is_reloadable( tool ) );
    CHECK_FALSE( ccb::domains::items::is_chargeable( tool ) );
}

TEST_CASE( "rm13_power_mod_preserves_preexisting_battery", "[item][battery][toolmod][rm13][save]" )
{
    item armor( itype_rm13_armor );
    armor.ammo_set( itype_battery, 1234 );
    REQUIRE( armor.put_in( item( itype_battery_ups ), pocket_type::MOD ).success() );
    for( const itype_id &state : {
             itype_rm13_armor, itype_rm13_armor_on, itype_rm13_armor
         } ) {
        armor.convert( state );
        CHECK( ccb::domains::items::pocket_by_id( armor,  "battery" ) == nullptr );
        const std::list<item *> batteries = armor.all_items_top( pocket_type::MIGRATION );
        REQUIRE( batteries.size() == 1 );
        CHECK( batteries.front()->typeId() == itype_rm13_battery );
        CHECK( batteries.front()->ammo_remaining() == 1234 );
        std::ostringstream stream;
        JsonOut json( stream );
        armor.serialize( json );
        item restored;
        restored.deserialize( json_loader::from_string( stream.str() ).get_object() );
        armor = restored;
    }
}

TEST_CASE( "rm13_hit_uses_the_installed_power_source", "[item][battery][toolmod][rm13][armor]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    you.inventory_state().worn.wear_item( you, item( itype_backpack ), false, false );
    const itype_id source = GENERATE( itype_rm13_battery, itype_battery_ups, itype_battery_bionic );
    const bool rebreather = GENERATE( false, true );
    const bool subpart = GENERATE( false, true );
    const int stored = GENERATE( 0, 10 );
    const float hit_damage = GENERATE( 0.25f, 3.0f, 10.0f, 11.0f );
    item armor( rebreather ? itype_rm13_armor_rebreather_on : itype_rm13_armor_on );
    if( source == itype_rm13_battery ) {
        armor.ammo_set( itype_battery, stored );
    } else {
        REQUIRE( armor.put_in( item( source ), pocket_type::MOD ).success() );
        if( source == itype_battery_ups ) {
            item ups( itype_UPS_ON );
            item battery( ccb::domains::items::magazine_default( ups ) );
            battery.ammo_set( battery.ammo_default(), stored );
            REQUIRE( ups.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
            you.i_add( ups );
        } else {
            ccb::domains::character::set_max_power_level( you,  10_kJ );
            you.set_power_level( stored * 1_kJ );
        }
    }
    if( rebreather ) {
        item cartridge( itype_rebreather_cartridge_regen );
        cartridge.ammo_set( cartridge.ammo_default() );
        REQUIRE( armor.put_in( cartridge, pocket_type::MAGAZINE_WELL ).success() );
    }
    const std::optional<std::list<item>::iterator> worn =
        you.inventory_state().worn.wear_item( you, armor, false, false );
    REQUIRE( worn.has_value() );
    item &worn_armor = **worn;
    REQUIRE( worn_armor.active );
    REQUIRE( ccb::domains::items::energy_remaining( worn_armor,  &you ) == stored * 1_kJ );
    const int rebreather_before = ccb::domains::items::ammo_remaining_in_pocket( worn_armor,  "rebreather" );
    damage_unit hit( damage_bash, hit_damage );
    const bodypart_id torso( "torso" );
    if( subpart ) {
        const sub_bodypart_id upper_torso = sub_body_part_torso_upper.id();
        ccb::domains::character::armor_absorb( you,  hit, worn_armor, torso, upper_torso, 0, false );
    } else {
        ccb::domains::character::armor_absorb( you,  hit, worn_armor, torso, 0, false );
    }
    const bool sufficient = stored >= hit_damage;
    CHECK( worn_armor.active == sufficient );
    CHECK( worn_armor.typeId() == ( sufficient ? armor.typeId() : itype_rm13_armor ) );
    CHECK( ccb::domains::items::energy_remaining( worn_armor,  &you ) ==
           units::from_kilojoule( sufficient ? stored - hit_damage : stored ) );
    CHECK( ccb::domains::items::ammo_remaining_in_pocket( worn_armor,  "rebreather" ) == rebreather_before );
}

TEST_CASE( "ups_available_energy_includes_partial_battery_charges", "[item][battery][rm13][ups]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    you.inventory_state().worn.wear_item( you, item( itype_backpack ), false, false );
    item ups( itype_UPS_ON );
    item battery( ccb::domains::items::magazine_default( ups ) );
    battery.ammo_set( battery.ammo_default(), 1 );
    REQUIRE( ups.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( ups );
    REQUIRE( ccb::domains::character::available_ups( you ) == 1_kJ );
    CHECK( ccb::domains::character::consume_ups( you,  250_J ) == 250_J );
    CHECK( ccb::domains::character::available_ups( you ) == 750_J );
    CHECK( ccb::domains::character::consume_ups( you,  750_J ) == 750_J );
    CHECK( ccb::domains::character::available_ups( you ) == 0_J );
}

TEST_CASE( "rm13_external_power_requirements_do_not_request_batteries",
           "[item][battery][toolmod][rm13][messages]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    const itype_id mod = GENERATE( itype_battery_ups, itype_battery_bionic );
    const bool rebreather = GENERATE( false, true );
    item armor( rebreather ? itype_rm13_armor_rebreather_on : itype_rm13_armor );
    REQUIRE( armor.put_in( item( mod ), pocket_type::MOD ).success() );
    const std::string source = mod == itype_battery_ups ? "UPS" : "bionic";
    const std::string requirements = ccb::domains::items::format_consumption_requirements( armor );
    CHECK( requirements.find( source ) != std::string::npos );
    CHECK( requirements.find( "battery" ) == std::string::npos );
    if( mod == itype_battery_ups ) {
        CHECK( requirements.find( rebreather ? "3 charges from some UPS" :
                                  "1 charge from some UPS" ) == 0 );
    } else {
        CHECK( requirements.find( rebreather ? "3 kJ of bionic power" :
                                  "1 kJ of bionic power" ) == 0 );
    }
    if( rebreather ) {
        CHECK( requirements.find( " + " ) != std::string::npos );
    }
    Messages::clear_messages();
    const itype_id original_type = armor.typeId();
    CHECK_FALSE( you.invoke_item( &armor, "transform" ) );
    CHECK( armor.typeId() == original_type );
    REQUIRE( Messages::size() > 0 );
    for( const std::pair<std::string, std::string> &message : Messages::recent_messages( 0 ) ) {
        INFO( message.second );
        CHECK( message.second.find( source ) != std::string::npos );
        CHECK( message.second.find( "battery" ) == std::string::npos );
    }
}

TEST_CASE( "ups_fuel_sources_keep_charge_based_availability", "[item][battery][ups]" )
{
    clear_avatar();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    you.inventory_state().worn.wear_item( you, item( itype_backpack ), false, false );
    item ups( itype_methanol_fuel_cell );
    item fuel( ccb::domains::items::magazine_default( ups ) );
    fuel.ammo_set( fuel.ammo_default(), 2 );
    REQUIRE( ups.put_in( fuel, pocket_type::MAGAZINE_WELL ).success() );
    REQUIRE_FALSE( ccb::domains::items::uses_energy( ups ) );
    REQUIRE( ups.ammo_remaining() == 2 );
    you.i_add( ups );
    CHECK( ccb::domains::character::available_ups( you ) == 2_kJ );
    const units::energy requested = GENERATE( 250_J, 1_kJ, 3_kJ );
    CHECK( ccb::domains::character::consume_ups( you,  requested ) == std::min( requested, 2_kJ ) );
    CHECK( ccb::domains::character::available_ups( you ) == ( requested > 1_kJ ? 0_kJ : 1_kJ ) );
    CHECK( ccb::domains::character::consume_ups( you,  2_kJ ) == ( requested > 1_kJ ? 0_kJ : 1_kJ ) );
    CHECK( ccb::domains::character::available_ups( you ) == 0_kJ );
    CHECK( ccb::domains::character::consume_ups( you,  1_kJ ) == 0_kJ );
}

TEST_CASE( "rm13_hits_exhaust_fuel_ups", "[item][battery][toolmod][rm13][armor][ups]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    REQUIRE( you.wear_item( item( itype_backpack ), false, false ) );
    item ups( itype_methanol_fuel_cell );
    item fuel( ccb::domains::items::magazine_default( ups ) );
    fuel.ammo_set( fuel.ammo_default(), 2 );
    REQUIRE( ups.put_in( fuel, pocket_type::MAGAZINE_WELL ).success() );
    you.i_add( ups );
    item armor( itype_rm13_armor_on );
    REQUIRE( armor.put_in( item( itype_battery_ups ), pocket_type::MOD ).success() );
    const std::optional<std::list<item>::iterator> worn = you.wear_item( armor, false, false );
    REQUIRE( worn );
    item &worn_armor = **worn;
    const bool subpart = GENERATE( false, true );
    for( int hit = 0; hit < 3; ++hit ) {
        damage_unit damage( damage_bash, 1.0f );
        if( subpart ) {
            ccb::domains::character::armor_absorb( you,  damage, worn_armor, bodypart_id( "torso" ),
                              sub_body_part_torso_upper.id(), 0, false );
        } else {
            ccb::domains::character::armor_absorb( you,  damage, worn_armor, bodypart_id( "torso" ), 0, false );
        }
        CHECK( ccb::domains::character::available_ups( you ) == std::max( 1 - hit, 0 ) * 1_kJ );
        CHECK( worn_armor.active == ( hit < 2 ) );
    }
}

TEST_CASE( "rm13_external_power_activation_does_not_require_a_battery",
           "[item][battery][toolmod][rm13][messages]" )
{
    clear_avatar();
    clear_map();
    avatar &you = get_avatar();
    you.set_power_level( 0_kJ );
    you.inventory_state().worn.wear_item( you, item( itype_backpack ), false, false );
    const bool ups_power = GENERATE( false, true );
    const bool rebreather = GENERATE( false, true );
    item armor( itype_rm13_armor );
    REQUIRE( armor.put_in( item( ups_power ? itype_battery_ups : itype_battery_bionic ),
                           pocket_type::MOD ).success() );
    if( ups_power ) {
        item ups( itype_UPS_ON );
        item battery( ccb::domains::items::magazine_default( ups ) );
        battery.ammo_set( battery.ammo_default(), 10 );
        REQUIRE( ups.put_in( battery, pocket_type::MAGAZINE_WELL ).success() );
        you.i_add( ups );
    } else {
        ccb::domains::character::set_max_power_level( you,  10_kJ );
        you.set_power_level( 10_kJ );
    }
    if( rebreather ) {
        item cartridge( itype_rebreather_cartridge_regen );
        cartridge.ammo_set( cartridge.ammo_default() );
        REQUIRE( armor.put_in( cartridge, pocket_type::MAGAZINE_WELL ).success() );
    }
    const std::optional<std::list<item>::iterator> worn =
        you.inventory_state().worn.wear_item( you, armor, false, false );
    REQUIRE( worn.has_value() );
    item &worn_armor = **worn;
    Messages::clear_messages();
    std::string method = "transform";
    if( !rebreather ) {
        for( const auto &[key, fn] : worn_armor.type->use_methods ) {
            if( key != "transform" ) {
                method = key;
                break;
            }
        }
    }
    you.invoke_item( &worn_armor, method );
    CHECK( worn_armor.active );
    CHECK( worn_armor.typeId() ==
           ( rebreather ? itype_rm13_armor_rebreather_on : itype_rm13_armor_on ) );
    CHECK( ccb::domains::items::pocket_by_id( worn_armor,  "battery" ) == nullptr );
    for( const std::pair<std::string, std::string> &message : Messages::recent_messages( 0 ) ) {
        INFO( message.second );
        CHECK( message.second.find( "battery" ) == std::string::npos );
    }
}

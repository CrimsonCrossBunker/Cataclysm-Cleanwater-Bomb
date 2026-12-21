#include "domains/worldgen/overmap_city_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/regional_settings.h"

static const overmap_special_id overmap_special_abandonedwarehouse_1( "abandonedwarehouse_1" );
static const overmap_special_id overmap_special_apartments_con_new( "apartments_con_new" );
static const overmap_special_id overmap_special_apartments_mod_new( "apartments_mod_new" );
static const overmap_special_id overmap_special_bank( "bank" );
static const overmap_special_id overmap_special_hospital( "hospital" );
static const overmap_special_id overmap_special_house_01( "house_01" );
static const overmap_special_id overmap_special_house_02( "house_02" );
static const overmap_special_id overmap_special_house_03( "house_03" );
static const overmap_special_id overmap_special_house_gardener( "house_gardener" );
static const overmap_special_id overmap_special_museum( "museum" );
static const overmap_special_id overmap_special_office_cubical( "office_cubical" );
static const overmap_special_id overmap_special_office_doctor( "office_doctor" );
static const overmap_special_id overmap_special_office_skyscraper( "office_skyscraper" );
static const overmap_special_id overmap_special_office_tower( "office_tower" );
static const overmap_special_id overmap_special_office_tower_large( "office_tower_large" );
static const overmap_special_id overmap_special_parking_lot_2x2( "parking_lot_2x2" );
static const overmap_special_id overmap_special_playground( "playground" );
static const overmap_special_id overmap_special_public_works( "public_works" );
static const overmap_special_id overmap_special_recyclecenter( "recyclecenter" );
static const overmap_special_id overmap_special_s_apt( "s_apt" );
static const overmap_special_id overmap_special_s_apt_2( "s_apt_2" );
static const overmap_special_id overmap_special_s_bookstore( "s_bookstore" );
static const overmap_special_id overmap_special_s_clothes( "s_clothes" );
static const overmap_special_id overmap_special_s_garage( "s_garage" );
static const overmap_special_id overmap_special_s_garage_1( "s_garage_1" );
static const overmap_special_id overmap_special_s_grocery( "s_grocery" );
static const overmap_special_id overmap_special_s_hardware( "s_hardware" );
static const overmap_special_id overmap_special_s_library( "s_library" );
static const overmap_special_id overmap_special_s_library_2( "s_library_2" );
static const overmap_special_id overmap_special_s_pharm( "s_pharm" );
static const overmap_special_id overmap_special_s_restaurant( "s_restaurant" );
static const overmap_special_id overmap_special_s_restaurant_fast( "s_restaurant_fast" );
static const overmap_special_id overmap_special_school( "school" );
static const overmap_special_id overmap_special_shopping_plaza( "shopping_plaza" );
static const overmap_special_id overmap_special_small_office( "small_office" );
static const overmap_special_id overmap_special_small_storage_units( "small_storage_units" );
static const overmap_special_id overmap_special_storage_units_medium( "storage_units_medium" );
static const overmap_special_id overmap_special_urban_35_hospital( "urban_35_hospital" );
static const overmap_special_id
overmap_special_urban_9_house_garage_loft( "urban_9_house_garage_loft" );
static const overmap_special_id overmap_special_urban_library( "urban_library" );
static const overmap_special_id overmap_special_warehouse( "warehouse" );

namespace ccb::internal::overmap_city
{

namespace
{

enum class retail_category {
    dining_sitdown,
    dining_fast,
    coffee_donut,
    bakery,
    personal_care,
    grocery_convenience,
    pharmacy_butcher,
    medical_office,
    bank,
    general_retail,
    automotive,
    civic_fitness,
    gun_retail,
    niche
};

struct shop_entry {
    const char *id;
    retail_category cat;
    int weight;
};

constexpr shop_entry retail_catalog[] = {
    { "s_restaurant", retail_category::dining_sitdown, 36 },
    { "s_restaurant_1", retail_category::dining_sitdown, 36 },
    { "s_restaurant_2", retail_category::dining_sitdown, 36 },
    { "s_restaurant_3", retail_category::dining_sitdown, 36 },
    { "s_restaurant_foodplace", retail_category::dining_sitdown, 32 },
    { "s_diner", retail_category::dining_sitdown, 34 },
    { "s_pizza_parlor", retail_category::dining_sitdown, 30 },
    { "s_pizza_parlor_1", retail_category::dining_sitdown, 30 },
    { "bar", retail_category::dining_sitdown, 28 },
    { "bar_1", retail_category::dining_sitdown, 28 },
    { "s_restaurant_fast", retail_category::dining_fast, 48 },
    { "s_restaurant_fast_1", retail_category::dining_fast, 48 },
    { "s_restaurant_coffee", retail_category::coffee_donut, 24 },
    { "s_restaurant_coffee_1", retail_category::coffee_donut, 24 },
    { "s_restaurant_coffee_2", retail_category::coffee_donut, 22 },
    { "s_teashop", retail_category::coffee_donut, 6 },
    { "s_teashop_1", retail_category::coffee_donut, 6 },
    { "bakery", retail_category::bakery, 26 },
    { "candy_shop", retail_category::bakery, 8 },
    { "candy_shop_1", retail_category::bakery, 8 },
    { "icecream_shop", retail_category::bakery, 10 },
    { "barber_shop", retail_category::personal_care, 52 },
    { "salon", retail_category::personal_care, 62 },
    { "s_cosmetic", retail_category::personal_care, 14 },
    { "s_laundromat", retail_category::personal_care, 22 },
    { "s_laundromat_1", retail_category::personal_care, 22 },
    { "s_grocery", retail_category::grocery_convenience, 32 },
    { "s_grocery_1", retail_category::grocery_convenience, 32 },
    { "cs_market_small", retail_category::grocery_convenience, 40 },
    { "s_pharm", retail_category::pharmacy_butcher, 30 },
    { "s_pharm_1", retail_category::pharmacy_butcher, 30 },
    { "s_butcher", retail_category::pharmacy_butcher, 10 },
    { "s_butcher_1", retail_category::pharmacy_butcher, 10 },
    { "s_liquor", retail_category::pharmacy_butcher, 24 },
    { "office_doctor", retail_category::medical_office, 22 },
    { "office_doctor_1", retail_category::medical_office, 18 },
    { "office_dentist", retail_category::medical_office, 22 },
    { "veterinarian", retail_category::medical_office, 14 },
    { "small_office", retail_category::medical_office, 40 },
    { "office_cubical", retail_category::medical_office, 28 },
    { "office_cubical_1", retail_category::medical_office, 28 },
    { "bank", retail_category::bank, 18 },
    { "bank_1", retail_category::bank, 18 },
    { "s_clothes", retail_category::general_retail, 18 },
    { "s_clothes_1", retail_category::general_retail, 14 },
    { "s_clothes_4", retail_category::general_retail, 14 },
    { "s_clothes_6", retail_category::general_retail, 14 },
    { "dollarstore", retail_category::general_retail, 18 },
    { "dollarstore_1", retail_category::general_retail, 18 },
    { "s_hardware", retail_category::general_retail, 14 },
    { "s_hardware_1", retail_category::general_retail, 12 },
    { "s_electronics", retail_category::general_retail, 12 },
    { "s_electronicstore", retail_category::general_retail, 12 },
    { "s_bookstore", retail_category::general_retail, 8 },
    { "s_bookstore_1", retail_category::general_retail, 6 },
    { "craft_shop", retail_category::general_retail, 10 },
    { "s_thrift", retail_category::general_retail, 12 },
    { "furniture", retail_category::general_retail, 10 },
    { "s_petstore", retail_category::general_retail, 10 },
    { "s_jewelry_shop", retail_category::general_retail, 8 },
    { "s_sports", retail_category::general_retail, 14 },
    { "s_music", retail_category::general_retail, 6 },
    { "s_games", retail_category::general_retail, 6 },
    { "s_gas_1", retail_category::automotive, 42 },
    { "s_garage", retail_category::automotive, 32 },
    { "s_garage_1", retail_category::automotive, 32 },
    { "s_garage_2", retail_category::automotive, 24 },
    { "cs_tire_shop", retail_category::automotive, 18 },
    { "s_cardealer", retail_category::automotive, 14 },
    { "gym_fitness", retail_category::civic_fitness, 18 },
    { "gym_fitness_1", retail_category::civic_fitness, 14 },
    { "church", retail_category::civic_fitness, 14 },
    { "post_office", retail_category::civic_fitness, 10 },
    { "s_daycare", retail_category::civic_fitness, 12 },
    { "police", retail_category::civic_fitness, 8 },
    { "fire_station", retail_category::civic_fitness, 8 },
    { "s_gun_a", retail_category::gun_retail, 10 },
    { "s_hunting", retail_category::gun_retail, 7 },
    { "pawn", retail_category::gun_retail, 10 },
    { "mil_surplus", retail_category::gun_retail, 4 },
    { "s_dive_shop", retail_category::niche, 1 },
    { "headshop", retail_category::niche, 4 },
    { "dispensary", retail_category::niche, 4 },
    { "stripclub", retail_category::niche, 2 },
    { "cs_sex_shop", retail_category::niche, 3 },
    { "s_arcade", retail_category::niche, 4 },
    { "bowling_alley", retail_category::niche, 4 }
};

bool has_code_prefix( std::string_view code, std::string_view prefix )
{
    return code.compare( 0, prefix.size(), prefix ) == 0;
}

bool code_in( std::string_view code, std::initializer_list<std::string_view> list )
{
    return std::find( list.begin(), list.end(), code ) != list.end();
}

int scale_retail_weight( const shop_entry &entry, const urban_region_profile &p,
                         urban_zone zone, bool mixed_downtown, bool rural_town )
{
    int w = entry.weight;
    switch( entry.cat ) {
        case retail_category::dining_sitdown:
        case retail_category::dining_fast:
            w = ( w * p.dining_scale ) / 100;
            return mixed_downtown ? ( w * 115 ) / 100 : w;
        case retail_category::coffee_donut:
            w = ( w * p.coffee_scale ) / 100;
            return zone == urban_zone::downtown ? ( w * 130 ) / 100 : w;
        case retail_category::bakery:
            return ( w * p.bakery_scale ) / 100;
        case retail_category::personal_care:
            return zone == urban_zone::downtown ? ( w * 65 ) / 100 : w;
        case retail_category::grocery_convenience:
            if( std::string_view( entry.id ) == "cs_market_small" ) {
                w = ( w * p.bodega_scale ) / 100;
            }
            return zone == urban_zone::downtown ? ( w * 65 ) / 100 : w;
        case retail_category::pharmacy_butcher:
            if( p.bodega_scale > 150 ) {
                w = ( w * 135 ) / 100;
            }
            return zone == urban_zone::downtown ? ( w * 60 ) / 100 : w;
        case retail_category::medical_office:
            if( zone == urban_zone::downtown ) {
                return ( entry.weight >= 28 ? w * 320 : w * 140 ) / 100;
            }
            return rural_town ? ( w * 60 ) / 100 : w;
        case retail_category::bank:
            w = ( w * p.bank_scale ) / 100;
            return zone == urban_zone::downtown ? ( w * 230 ) / 100 : w;
        case retail_category::general_retail:
            return zone == urban_zone::downtown ? ( w * 90 ) / 100 : w;
        case retail_category::automotive:
            w = ( w * p.auto_scale ) / 100;
            if( zone == urban_zone::downtown ) {
                return ( w * 30 ) / 100;
            }
            return rural_town ? ( w * 145 ) / 100 : w;
        case retail_category::civic_fitness:
            return rural_town ? ( w * 135 ) / 100 : w;
        case retail_category::gun_retail:
            if( p.gun_scale == 0 && ( std::string_view( entry.id ) == "s_gun_a" ||
                                      std::string_view( entry.id ) == "mil_surplus" ) ) {
                return 0;
            }
            w = ( w * p.gun_scale ) / 100;
            return zone == urban_zone::downtown ? ( w * 40 ) / 100 : w;
        case retail_category::niche:
            if( std::string_view( entry.id ) == "s_dive_shop" ) {
                w = p.dive_weight;
            }
            return ( zone == urban_zone::downtown || rural_town ) ? ( w + 1 ) / 2 : w;
    }
    return w;
}

} // namespace

urban_region_profile region_profile_for( std::string_view code, const std::string &city_name )
{
    urban_region_profile p;
    if( has_code_prefix( code, "MX-" ) ) {
        p.gun_scale = 0;
        p.bank_scale = 50;
        p.coffee_scale = 75;
        p.bakery_scale = 220;
        p.bodega_scale = 200;
        p.auto_scale = 70;
        p.dining_scale = 125;
        p.multifamily_core = 46;
        p.multifamily_edge = 22;
    } else if( has_code_prefix( code, "CA-" ) ) {
        p.gun_scale = 25;
        p.bank_scale = 105;
        p.coffee_scale = 240;
        p.bakery_scale = 140;
        p.bodega_scale = 115;
        p.auto_scale = 95;
        p.multifamily_core = 36;
        p.multifamily_edge = 18;
    } else if( code_in( code, {
        "US-NJ", "US-CA", "US-MA", "US-NY", "US-CT", "US-RI", "US-MD", "US-IL", "US-HI", "US-DC", "US-DE"
    } ) ) {
        p.gun_scale = 28;
    } else if( code_in( code, {
        "US-TX", "US-FL", "US-GA", "US-AL", "US-MS", "US-LA", "US-SC", "US-TN", "US-KY", "US-AR",
        "US-MO", "US-KS", "US-OK", "US-NE", "US-SD", "US-ND", "US-MT", "US-WY", "US-ID", "US-UT",
        "US-AZ", "US-AK", "US-WV", "US-NH", "US-ME", "US-VT"
    } ) ) {
        p.gun_scale = 180;
    }

    if( code_in( code, { "US-MA", "US-RI", "US-NH", "US-CT", "US-ME", "US-VT" } ) ) {
        p.coffee_scale = std::max( p.coffee_scale, 210 );
        p.bakery_scale = std::max( p.bakery_scale, 140 );
        p.bodega_scale = 135;
        p.multifamily_core = 54;
        p.multifamily_edge = 28;
    } else if( code_in( code, { "US-WA", "US-OR", "US-CA", "US-NY", "US-NJ" } ) ) {
        p.coffee_scale = std::max( p.coffee_scale, 150 );
        p.bakery_scale = std::max( p.bakery_scale, 130 );
        p.bodega_scale = std::max( p.bodega_scale, 150 );
        p.multifamily_core = 52;
        p.multifamily_edge = 26;
    } else if( code_in( code, { "US-TX", "US-AZ", "US-FL", "US-OK", "US-KS", "US-NE", "US-GA" } ) ) {
        p.auto_scale = 120;
        p.multifamily_core = 28;
        p.multifamily_edge = 12;
    }

    if( code_in( code, { "US-FL", "US-HI", "US-CA", "MX-ROO", "MX-BCS", "MX-SIN", "MX-VER" } ) ) {
        p.dive_weight = 5;
    }

    if( city_name == "New York" || city_name == "Jersey City" || city_name == "Newark" ) {
        p.gun_scale = 18;
        p.bank_scale = 145;
        p.bodega_scale = 220;
        p.auto_scale = 45;
        p.multifamily_core = 72;
        p.multifamily_edge = 42;
    } else if( city_name == "Boston" || city_name == "Philadelphia" || city_name == "Montreal" ||
               city_name == "Montréal" || city_name == "San Francisco" ) {
        p.bank_scale = std::max( p.bank_scale, 130 );
        p.bodega_scale = std::max( p.bodega_scale, 175 );
        p.auto_scale = 55;
        p.multifamily_core = 60;
        p.multifamily_edge = 34;
    } else if( city_name == "Chicago" || city_name == "Toronto" || city_name == "Vancouver" ||
               city_name == "Seattle" || city_name == "Washington" || city_name == "Miami" ||
               city_name == "Mexico City" || city_name == "Ciudad de México" ) {
        p.bank_scale = std::max( p.bank_scale, 130 );
        p.bodega_scale = std::max( p.bodega_scale, 155 );
        p.auto_scale = ( city_name == "Mexico City" || city_name == "Ciudad de México" ) ? 65 : 75;
        p.multifamily_core = 52;
        p.multifamily_edge = 28;
    } else if( city_name == "Charlotte" || city_name == "Atlanta" || city_name == "Dallas" ||
               city_name == "Houston" || city_name == "Minneapolis" ) {
        p.bank_scale = std::max( p.bank_scale, 125 );
    }
    return p;
}

overmap_special_id pick_regional_retail( const ccb::sim::WorldRuntime *world,
        const urban_region_profile &p, urban_zone zone,
        bool mixed_downtown, bool rural_town )
{
    constexpr std::size_t catalog_size = std::size( retail_catalog );
    static const std::array<overmap_special_id, catalog_size> resolved = [] {
        std::array<overmap_special_id, catalog_size> ids;
        for( std::size_t i = 0; i < catalog_size; ++i )
        {
            ids[i] = overmap_special_id( retail_catalog[i].id );
        }
        return ids;
    }();
    int total = 0;
    std::array<int, catalog_size> weights{};
    for( std::size_t i = 0; i < catalog_size; ++i ) {
        if( !resolved[i].is_valid() ) {
            continue;
        }
        weights[i] = std::max( 0, scale_retail_weight( retail_catalog[i], p, zone, mixed_downtown,
            rural_town ) );
        total += weights[i];
    }
    if( total <= 0 ) {
        return overmap_special_s_restaurant;
    }
    int roll = ccb::sim::random::range( world, 0, total - 1 );
    for( std::size_t i = 0; i < catalog_size; ++i ) {
        if( roll < weights[i] ) {
            return resolved[i];
        }
        roll -= weights[i];
    }
    return overmap_special_s_restaurant;
}

overmap_special_id pick_atlas_house( const ccb::sim::WorldRuntime *world,
                                     const urban_region_profile &p,
                                     const overmap_special_id &regional_house, bool dense,
                                     const region_settings_city &city_spec )
{
    static const std::array<overmap_special_id, 10> multifamily_pool = { {
            overmap_special_s_apt, overmap_special_s_apt_2,
            overmap_special_id( "multi_unit_two_story_basement" ),
            overmap_special_id( "multi_unit_three_story_basement" ),
            overmap_special_id( "duplex" ), overmap_special_id( "house_duplex2" ),
            overmap_special_id( "house_duplex3" ), overmap_special_id( "house_duplex4" ),
            overmap_special_id( "house_duplex5" ), overmap_special_id( "house_duplex6" )
        }
    };
    const int mf_pct = dense ? p.multifamily_core : p.multifamily_edge;
    if( ccb::sim::random::range( world, 1, 100 ) <= mf_pct ) {
        return random_entry( world, multifamily_pool );
    }
    if( !regional_house.is_null() && ccb::sim::random::chance( world, 4 ) ) {
        return regional_house;
    }
    return city_spec.pick_house( world );
}

const urban_buildings &buildings_for( urban_zone zone )
{
    static const std::array<urban_buildings, 5> buildings = { {
            {   {
                    overmap_special_apartments_mod_new, overmap_special_apartments_con_new,
                    overmap_special_urban_9_house_garage_loft
                },
                {
                    overmap_special_house_01, overmap_special_house_02,
                    overmap_special_house_03, overmap_special_house_gardener,
                    overmap_special_id( "bungalow01" ), overmap_special_id( "bungalow02" ),
                    overmap_special_id( "house_two_story_basement" ), overmap_special_id( "house_porch" ),
                    overmap_special_id( "house_patio" ), overmap_special_id( "house_modern_1" ),
                    overmap_special_id( "house_garage" ), overmap_special_id( "house_garage2" )
                }
            },
            {   {
                    overmap_special_id( "strip_mall" ), overmap_special_shopping_plaza,
                    overmap_special_id( "Gas Station" ), overmap_special_parking_lot_2x2,
                    overmap_special_id( "garage_gas_city" )
                },
                {
                    overmap_special_s_grocery, overmap_special_s_restaurant,
                    overmap_special_id( "s_restaurant_coffee" ), overmap_special_id( "bakery" ),
                    overmap_special_id( "barber_shop" ), overmap_special_id( "salon" ),
                    overmap_special_s_clothes, overmap_special_s_pharm,
                    overmap_special_s_hardware, overmap_special_s_bookstore
                }
            },
            {   {
                    overmap_special_office_tower, overmap_special_office_skyscraper,
                    overmap_special_office_tower_large, overmap_special_apartments_mod_new,
                    overmap_special_apartments_con_new, overmap_special_id( "hotel_1" ),
                    overmap_special_id( "hotel_2" )
                },
                {
                    overmap_special_small_office, overmap_special_office_cubical,
                    overmap_special_id( "office_cubical_1" ), overmap_special_s_restaurant_fast,
                    overmap_special_id( "s_restaurant_coffee" ), overmap_special_s_restaurant,
                    overmap_special_bank, overmap_special_id( "barber_shop" ),
                    overmap_special_s_pharm, overmap_special_id( "cs_market_small" )
                }
            },
            {   { overmap_special_public_works, overmap_special_storage_units_medium },
                {
                    overmap_special_warehouse, overmap_special_abandonedwarehouse_1,
                    overmap_special_s_garage, overmap_special_s_garage_1,
                    overmap_special_id( "s_garage_2" ), overmap_special_id( "cs_tire_shop" ),
                    overmap_special_recyclecenter, overmap_special_small_storage_units
                }
            },
            {   {
                    overmap_special_school, overmap_special_urban_library,
                    overmap_special_hospital, overmap_special_urban_35_hospital
                },
                {
                    overmap_special_s_library, overmap_special_s_library_2,
                    overmap_special_id( "church" ), overmap_special_id( "post_office" ),
                    overmap_special_museum, overmap_special_office_doctor,
                    overmap_special_id( "office_dentist" ), overmap_special_playground
                }
            },
        }
    };
    return buildings[static_cast<std::size_t>( zone )];
}

namespace
{
std::string normalize_city_name( std::string_view raw )
{
    std::string out;
    out.reserve( raw.size() );
    bool prev_space = true;
    for( char ch : raw ) {
        if( ch == ' ' || ch == '\t' ) {
            if( !prev_space ) {
                out.push_back( ' ' );
                prev_space = true;
            }
        } else {
            out.push_back( ch );
            prev_space = false;
        }
    }
    if( !out.empty() && out.back() == ' ' ) {
        out.pop_back();
    }
    return out;
}

int city_park_override_per_mille( std::string_view raw_city_name, std::string_view code )
{
    const std::string city_name = normalize_city_name( raw_city_name );
    // Empirical municipal parkland share benchmarks (TPL ParkScore 2024-2025 & Canadian municipal data).
    if( ( city_name == "Washington" || city_name == "Washington, D.C." ) &&
        code == "US-DC" ) {
        return 215;
    }
    if( city_name == "New York" || city_name == "Minneapolis" || city_name == "St. Paul" ||
        city_name == "Saint Paul" || city_name == "San Francisco" || city_name == "Seattle" ||
        city_name == "Portland" || city_name == "Boston" || city_name == "Cincinnati" ||
        city_name == "Irvine" || city_name == "Ottawa" ) {
        return 155;
    }
    if( city_name == "Victoria" ) {
        return code == "CA-BC" ? 135 : -1;
    }
    if( city_name == "Toronto" || city_name == "Vancouver" || city_name == "Calgary" ) {
        return 135;
    }
    if( city_name == "Montreal" || city_name == "Montr\u00e9al" || city_name == "Edmonton" ||
        city_name == "San Antonio" ) {
        return 96;
    }
    if( city_name == "Winnipeg" ) {
        return 75;
    }
    if( city_name == "Las Vegas" ) {
        return code == "US-NV" ? 52 : -1;
    }
    static constexpr std::array<std::string_view, 10> low_park_cities = {
        "Phoenix", "Mesa", "Fresno", "Oklahoma City", "El Paso",
        "Tucson", "Bakersfield", "Lubbock", "Guadalajara", "Monterrey"
    };
    if( std::find( low_park_cities.begin(), low_park_cities.end(),
                   city_name ) != low_park_cities.end() ) {
        return 52;
    }
    return -1;
}

int jurisdiction_park_base_per_mille( std::string_view code )
{
    if( code == "US-DC" ) {
        return 210;
    }
    if( code_in( code, {
        "US-MN", "US-OR", "US-WA", "US-NY", "US-MA", "US-VT", "US-NH", "US-ME", "US-CT",
        "US-RI", "US-MD", "US-CO", "US-AK", "CA-BC", "CA-ON", "CA-AB", "CA-NS", "CA-NB",
        "CA-NL", "CA-PE"
    } ) ) {
        return 125;
    }
    if( code_in( code, {
        "US-CA", "US-NJ", "US-PA", "US-VA", "US-WI", "US-MI", "US-OH", "US-IL", "US-IN",
        "US-IA", "US-MO", "US-KY", "US-TN", "US-NC", "US-SC", "US-GA", "US-FL", "US-DE",
        "US-WV", "US-HI", "US-MT", "US-ID", "US-UT", "CA-QC"
    } ) ) {
        return 98;
    }
    if( code_in( code, {
        "US-TX", "US-OK", "US-KS", "US-NE", "US-SD", "US-ND", "US-WY", "US-AR", "US-LA",
        "US-MS", "US-AL", "CA-MB", "CA-SK"
    } ) ) {
        return 78;
    }
    if( code_in( code, { "US-AZ", "US-NV", "US-NM" } ) ) {
        return 58;
    }
    if( has_code_prefix( code, "MX-" ) ) {
        return 54;
    }
    return 94;
}
} // namespace

int regional_park_per_mille( const north_america::place &owner, point_abs_omt pos )
{
    const std::string_view code = north_america::jurisdiction_at( project_to<coords::ms>( pos ) );
    const int override_val = city_park_override_per_mille( owner.name, code );
    if( override_val >= 0 ) {
        return override_val;
    }
    int rate = jurisdiction_park_base_per_mille( code );
    const std::string eco = north_america::ecoregion_code( pos );
    auto starts_with = [&eco]( std::string_view prefix ) {
        return eco.compare( 0, prefix.size(), prefix ) == 0;
    };
    if( eco == "9.3" || eco == "9.4" || eco == "9.6" ||
        starts_with( "10." ) || starts_with( "12." ) || starts_with( "14." ) ) {
        rate -= 14;
    } else if( starts_with( "4." ) || eco == "5.1" || eco == "5.2" ||
               starts_with( "6." ) || starts_with( "7." ) || eco == "8.1" || eco == "8.4" ) {
        rate += 10;
    }
    return std::clamp( rate, 42, 220 );
}

} // namespace ccb::internal::overmap_city

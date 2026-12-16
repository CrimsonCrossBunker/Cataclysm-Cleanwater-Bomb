#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mongroup.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/items/item_combat_ops.h"

#include "sim/world/world_runtime.h"
#include "domains/game/init.h"
static const itype_id itype_american_flag( "american_flag" );
static const itype_id itype_national_flag( "national_flag" );

namespace
{

bool is_civic_flagpole( const map &here, const tripoint_bub_ms &pos )
{
    if( !here.inbounds( pos ) ) {
        return false;
    }
    static const furn_str_id flagpole( "f_flagpole" );
    static const furn_str_id wooden_flagpole( "f_wooden_flagpole" );
    static const furn_str_id indoor_flagpole( "f_indoor_flagpole" );
    static const furn_str_id indoor_wooden_flagpole( "f_indoor_flagpole_wooden" );
    const furn_id pole = here.furn( pos );
    return pole == flagpole || pole == wooden_flagpole ||
           pole == indoor_flagpole || pole == indoor_wooden_flagpole;
}

/**
 * Place a vending machine with content.
 * "item_group": the item group that is used to generate the content of the vending machine.
 */
class jmapgen_vending_machine : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        bool reinforced;
        mapgen_value<item_group_id> group_id;
        bool lootable;
        bool powered;
        bool networked;
        jmapgen_vending_machine( const JsonObject &jsi, std::string_view/*context*/ ) :
            reinforced( jsi.get_bool( "reinforced", false ) )
            , lootable( jsi.get_bool( "lootable", false ) )
            , powered( jsi.get_bool( "powered", false ) )
            , networked( jsi.get_bool( "networked", false ) ) {
            if( jsi.has_member( "item_group" ) ) {
                group_id = mapgen_value<item_group_id>( jsi.get_member( "item_group" ) );
            } else {
                group_id = mapgen_value<item_group_id>( "default_vending_machine" );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            dat.m.furn_set( r, furn_str_id::NULL_ID() );
            item_group_id chosen_id = group_id.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            dat.m.place_vending( r, chosen_id, reinforced, lootable, powered, networked );
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            group_id.check( oter_name, parameters );
        }
};

/**
 * Place a toilet with (dirty) water in it.
 * "amount": number of water charges to place.
 */
class jmapgen_toilet : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        jmapgen_int amount;
        jmapgen_toilet( const JsonObject &jsi, std::string_view/*context*/ ) :
            amount( jsi, "amount", 0, 0 ) {
        }
        mapgen_phase phase() const override {
            return mapgen_phase::furniture;
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            const int charges = amount.get( dat.m.world() );
            dat.m.furn_set( r, furn_str_id::NULL_ID() );
            if( charges == 0 ) {
                dat.m.place_toilet( r );
            } else {
                dat.m.place_toilet( r, charges );
            }
        }
};

/**
 * Place a gas pump with fuel in it.
 * "amount": number of fuel charges to place.
 */
class jmapgen_gaspump : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        jmapgen_int amount;
        mapgen_value<itype_id> fuel;
        jmapgen_gaspump( const JsonObject &jsi, std::string_view/*context*/ ) :
            amount( jsi, "amount", 0, 0 ) {
            if( jsi.has_member( "fuel" ) ) {
                jsi.read( "fuel", fuel );
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            fuel.check( oter_name, parameters );
            static const std::unordered_set<itype_id> valid_fuels = {
                itype_id::NULL_ID(),
                ccb::internal::mapgen_split::itype_gasoline,
                ccb::internal::mapgen_split::itype_diesel,
                ccb::internal::mapgen_split::itype_jp8,
                ccb::internal::mapgen_split::itype_avgas
            };
            for( const itype_id &possible_fuel : fuel.all_possible_results( parameters ) ) {
                if( !valid_fuels.count( possible_fuel ) ) {
                    debugmsg( "invalid fuel %s in %s", possible_fuel.str(), oter_name );
                }
            }
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const tripoint_bub_ms r( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                     dat.zlevel() + z.get( dat.m.world() ) );
            int charges = amount.get( dat.m.world() ) * 100;
            dat.m.furn_set( r, furn_str_id::NULL_ID() );
            if( charges == 0 ) {
                charges = ccb::sim::random::range( dat.m.world(),  10000, 50000 );
            }
            itype_id chosen_fuel = fuel.get( dat );
            if( chosen_fuel.is_null() ) {
                dat.m.place_gas_pump( r, charges );
            } else {
                dat.m.place_gas_pump( r, charges, chosen_fuel );
            }
        }
};

/**
 * Place a specific liquid into the map.
 */
class jmapgen_liquid_item : public jmapgen_piece
{
    public:
        jmapgen_int amount;
        mapgen_value<itype_id> liquid;
        jmapgen_int chance;
        jmapgen_liquid_item( const JsonObject &jsi, std::string_view/*context*/ ) :
            amount( jsi, "amount", -1, -1 )
            , liquid( jsi.get_member( "liquid" ) )
            , chance( jsi, "chance", 1, 1 ) {
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            if( ccb::sim::random::chance( dat.m.world(),  chance.get( dat.m.world() ) ) ) {
                itype_id chosen_id = liquid.get( dat );
                if( chosen_id.is_null() ) {
                    return;
                }
                itype_id migrated = item_controller->migrate_id( chosen_id );
                item newliquid( migrated, calendar::start_of_cataclysm_for( dat.m.world() ) );

                if( amount.val > -1 ) {
                    if( amount.valmax > -1 ) {
                        newliquid.charges = amount.get( dat.m.world() );
                    } else {
                        newliquid.charges = amount.val;
                    }
                    if( migrated == ccb::internal::mapgen_split::itype_gasoline ||
                        migrated == ccb::internal::mapgen_split::itype_avgas ||
                        migrated == ccb::internal::mapgen_split::itype_diesel ||
                        migrated == ccb::internal::mapgen_split::itype_jp8 ) {
                        newliquid.charges *= 100;
                    }
                }
                if( newliquid.charges > 0 ) {
                    dat.m.add_item_or_charges(
                        tripoint_bub_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                         dat.zlevel() + z.get( dat.m.world() ) ), newliquid );
                }
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int & /*z*/
                  ) const override {
            liquid.check( oter_name, parameters );
        }
};

/**
 * Place a corpse of a random monster from a monster group into the map.
 */
class jmapgen_corpse : public jmapgen_piece
{
    public:
        mongroup_id group;
        time_duration age;
        jmapgen_corpse( const JsonObject &jsi, std::string_view/*context*/ ) :
            group( jsi.get_member( "group" ) )
            , age( time_duration::from_days( jsi.get_int( "age", 0 ) ) ) {
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            const std::vector<mtype_id> monster_group =
                MonsterGroupManager::GetMonstersFromGroup( group, true );
            if( monster_group.empty() ) {
                return;
            }
            const mtype_id &corpse_type = random_entry_ref( dat.m.world(),  monster_group );
            item corpse = item::make_corpse( corpse_type,
                                             std::max( calendar::now( dat.m.world() ) - age,
                                                     calendar::start_of_cataclysm_for( dat.m.world() ) ) );
            dat.m.add_item_or_charges( tripoint_bub_ms( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                       dat.zlevel() + z.get( dat.m.world() ) ),
                                       corpse );
        }
};

/**
 * Place items from an item group.
 */
class jmapgen_item_group : public jmapgen_piece
{
    public:
        item_group_id group_id;
        jmapgen_int chance;
        std::string faction;
        jmapgen_item_group( const JsonObject &jsi, std::string_view context ) :
            chance( jsi, "chance", 100, 100 ) {
            JsonValue group = jsi.get_member( "item" );
            group_id = item_group::load_item_group( group, "collection",
                                                    str_cat( "mapgen item group ", context ) );
            if( jsi.has_int( "prob" ) ) {
                debugmsg( "prob definition in group %s with context %s should be replaced with chance where chance is a percent and defaults to 100",
                          group_id.c_str(), context );
            }
            repeat = jmapgen_int( jsi, "repeat", 1, 1 );
            if( jsi.has_string( "faction" ) ) {
                faction = jsi.get_string( "faction" );
            }
        }
        jmapgen_item_group( const item_group_id &group, const jmapgen_int &placement_chance )
            : group_id( group ), chance( placement_chance ) {}
        void check( const std::string &context, const mapgen_parameters &,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/ ) const override {
            if( !group_id.is_valid() ) {
                debugmsg( "Invalid item_group_id \"%s\" in %s", group_id.str(), context );
            }
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            dat.m.place_items( group_id, chance.get( dat.m.world() ), point_bub_ms( x.val, y.val ),
                               point_bub_ms( x.valmax,
                                             y.valmax ),
                               dat.zlevel() + z.get( dat.m.world() ), true,
                               calendar::start_of_cataclysm_for( dat.m.world() ), 0, 0, faction );
        }
};

/**
 * Place a specific item.
 */
class jmapgen_spawn_item : public jmapgen_piece
{
    public:
        mapgen_value<itype_id> type;
        std::string variant;
        std::string faction;
        jmapgen_int amount;
        jmapgen_int chance;
        std::set<flag_id> flags;
        jmapgen_spawn_item( const JsonObject &jsi, std::string_view/*context*/ ) :
            type( jsi.get_member( "item" ) )
            , amount( jsi, "amount", 1, 1 )
            , chance( jsi, "chance", 100, 100 )
            , flags( jsi.get_tags<flag_id>( "custom-flags" ) ) {
            if( jsi.has_string( "variant" ) ) {
                variant = jsi.get_string( "variant" );
            }
            if( jsi.has_string( "faction" ) ) {
                faction = jsi.get_string( "faction" );
            }
            repeat = jmapgen_int( jsi, "repeat", 1, 1 );
        }
        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            itype_id chosen_id = type.get( dat );
            if( chosen_id.is_null() ) {
                return;
            }
            chosen_id = item_controller->migrate_id( chosen_id );

            const int c = chance.get( dat.m.world() );

            const float spawn_rate = options_manager::get_option<float>(
                                         dat.m.world() != nullptr ? dat.m.world()->options() : nullptr,
                                         "ITEM_SPAWNRATE" );
            int spawn_count = ( c == 100 ) ? 1 : roll_remainder( dat.m.world(),  c * spawn_rate / 100.0f );
            const std::string &civic_variant = north_america::civic_flag_variant();
            const bool can_localize = chosen_id == itype_american_flag && variant.empty() &&
                                      !civic_variant.empty() && itype_national_flag.is_valid();
            for( int i = 0; i < spawn_count; i++ ) {
                const tripoint_bub_ms pos( x.get( dat.m.world() ), y.get( dat.m.world() ),
                                           dat.zlevel() + z.get( dat.m.world() ) );
                const bool localize = can_localize && is_civic_flagpole( dat.m, pos );
                dat.m.spawn_item( pos, localize ? itype_national_flag : chosen_id, amount.get( dat.m.world() ), 0,
                                  calendar::start_of_cataclysm_for( dat.m.world() ), 0, flags,
                                  localize ? civic_variant : variant, faction );
            }
        }

        void check( const std::string &oter_name, const mapgen_parameters &parameters,
                    const jmapgen_int &/*x*/, const jmapgen_int &/*y*/, const jmapgen_int &/*z*/
                  ) const override {
            type.check( oter_name, parameters );
        }
};

/**
 * Place an item in furniture (expected to be used with NOITEM SEALED furniture like plants).
 */
class jmapgen_sealed_item : public jmapgen_piece_with_has_vehicle_collision
{
    public:
        mapgen_value<furn_id> furniture;
        jmapgen_int chance;
        std::optional<jmapgen_spawn_item> item_spawner;
        std::optional<jmapgen_item_group> item_group_spawner;
        bool regional_crop;
        jmapgen_sealed_item( const JsonObject &jsi, const std::string &context )
            : furniture( jsi.get_member( "furniture" ) )
            , chance( jsi, "chance", 100, 100 )
            , regional_crop( jsi.get_bool( "regional_crop", false ) ) {
            if( jsi.has_object( "item" ) ) {
                JsonObject item_obj = jsi.get_object( "item" );
                item_spawner = jmapgen_spawn_item( item_obj, "item for " + context );
            }
            if( jsi.has_object( "items" ) ) {
                JsonObject items_obj = jsi.get_object( "items" );
                item_group_spawner = jmapgen_item_group( items_obj, "items for " + context );
            }
        }

        bool check_depends_on_coords() const override {
            return true;
        }
        void check( const std::string &context, const mapgen_parameters &params,
                    const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z ) const override {
            std::string short_summary =
                string_format( "sealed_item special in json mapgen for %s", context );
            if( !item_spawner && !item_group_spawner ) {
                debugmsg( "%s specifies neither an item nor an item group.  "
                          "It should specify at least one.",
                          short_summary );
                return;
            }

            for( const furn_str_id &f : furniture.all_possible_results( params ) ) {
                std::string summary =
                    string_format( "%s using furniture %s", short_summary, f.str() );

                if( !f.is_valid() ) {
                    debugmsg( "%s which is not valid furniture", summary );
                    return;
                }

                const furn_t &furn = *f;

                if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                    if( item_spawner && item_group_spawner ) {
                        debugmsg( "%s (with flag PLANT) specifies both an item and an item group.  "
                                  "It should specify exactly one.",
                                  summary );
                        return;
                    }

                    if( item_spawner ) {
                        item_spawner->check( context, params, x, y, z );
                        int count = item_spawner->amount.get();
                        if( count != 1 ) {
                            debugmsg( "%s (with flag PLANT) spawns %d items; it should spawn "
                                      "exactly one.", summary, count );
                            return;
                        }
                        int item_chance = item_spawner->chance.get();
                        if( item_chance != 100 ) {
                            debugmsg( "%s (with flag PLANT) spawns an item with probability %d%%; "
                                      "it should always spawn.  You can move the \"chance\" up to "
                                      "the sealed_item instead of the \"item\" within.",
                                      summary, item_chance );
                            return;
                        }
                        for( const itype_id &t :
                             item_spawner->type.all_possible_results( params ) ) {
                            const itype *spawned_type = item::find_type( t );
                            if( !spawned_type->seed ) {
                                debugmsg( "%s (with flag PLANT) spawns item type %s which is not a "
                                          "seed.", summary, spawned_type->get_id().str() );
                                return;
                            }
                        }
                    }

                    if( item_group_spawner ) {
                        item_group_spawner->check( context, params, x, y, z );
                        int ig_chance = item_group_spawner->chance.get();
                        if( ig_chance != 100 ) {
                            debugmsg( "%s (with flag PLANT) spawns item group %s with chance %d.  "
                                      "It should have chance 100.  You can move the \"chance\" up "
                                      "to the sealed_item instead of the \"items\" within.",
                                      summary, item_group_spawner->group_id.str(), ig_chance );
                            return;
                        }
                        item_group_id group_id = item_group_spawner->group_id;
                        for( const itype *type :
                             item_group::every_possible_item_from( group_id ) ) {
                            if( !type->seed ) {
                                debugmsg( "%s (with flag PLANT) spawns item group %s which can "
                                          "spawn item %s which is not a seed.",
                                          summary, group_id.str(), type->get_id().str() );
                                return;
                            }
                        }
                    }
                }
            }
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &context ) const override {
            const int c = chance.get( dat.m.world() );

            const float spawn_rate = options_manager::get_option<float>(
                                         dat.m.world() != nullptr ? dat.m.world()->options() : nullptr,
                                         "ITEM_SPAWNRATE" );
            if( !ccb::sim::random::ratio( dat.m.world(), ( c == 100 ) ? 1 : c * spawn_rate / 100.0f, 1 ) ) {
                return;
            }

            const jmapgen_int px( x.get( dat.m.world() ) );
            const jmapgen_int py( y.get( dat.m.world() ) );
            const jmapgen_int pz( z.get( dat.m.world() ) );
            const tripoint_bub_ms pos( px.get( dat.m.world() ), py.get( dat.m.world() ),
                                       dat.zlevel() + pz.get( dat.m.world() ) );
            const furn_id chosen_furn = furniture.get( dat );
            dat.m.furn_set( pos, furn_str_id::NULL_ID() );
            static const furn_str_id field_seedling( "f_plant_seedling" );
            static const furn_str_id field_seed( "f_plant_seed" );
            const bool is_crop_field = chosen_furn->has_flag( ter_furn_flag::TFLAG_PLANT ) &&
                                       dat.terrain_type()->get_travel_cost_type() ==
                                       oter_travel_cost_type::crop_field;
            if( ( regional_crop || is_crop_field ) && pos.z() == 0 &&
                north_america::active( dat.m.world() ) &&
                chosen_furn->has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                const point_abs_omt field = project_to<coords::omt>( dat.m.get_abs( pos ) ).xy();
                std::optional<field_crop> crop = regional_field_crop( dat.m.world(), field );
                if( !crop && item_spawner && !is_crop_field ) {
                    crop = regional_field_crop( dat.m.world(), field, item_spawner->type.get( dat ) );
                }
                if( crop && crop->seed.is_valid() ) {
                    const std::optional<time_point> sown = regional_field_sowing(
                            dat.m.world(), *crop, field, calendar::start_of_cataclysm_for( dat.m.world() ) );
                    if( !sown ) {
                        return;
                    }
                    item seed( crop->seed, std::max( *sown, calendar::turn_zero ) );
                    if( seed.is_seed() ) {
                        if( seed.count_by_charges() ) {
                            seed.charges = 1;
                        }
                        // The historical simulation can start before the game's turn zero.
                        seed.set_var( "crop_field_sown", to_turn<int>( *sown ) );
                        seed.set_var( "crop_field_history_v4", true );
                        seed.set_var( "crop_photoperiod_v1", true );
                        if( crop->photoperiod_sensitivity ) {
                            seed.set_var( "crop_photoperiod_sensitivity", *crop->photoperiod_sensitivity );
                        }
                        if( crop->seed == itype_id( "seed_red_winter_wheat" ) ) {
                            seed.set_var( "crop_winter_wheat_v2", true );
                        }
                        iexamine::set_plant_last_water_check( seed, *sown );
                        dat.m.add_item( pos, std::move( seed ) );
                        dat.m.furn_set( pos, chosen_furn == field_seedling.id() ?
                                        field_seed.id() : chosen_furn );
                        return;
                    }
                }
                if( is_crop_field ) {
                    return;
                }
            }
            if( item_spawner ) {
                item_spawner->apply( dat, px, py, pz, context );
            }
            if( item_group_spawner ) {
                if( chosen_furn->has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                    item seed = item_group::item_from( item_group_spawner->group_id,
                                                       calendar::start_of_cataclysm_for( dat.m.world() ),
                                                       dat.m.world() );
                    if( !seed.is_seed() ) {
                        return;
                    }
                    seed.set_owner( faction_id( item_group_spawner->faction ) );
                    dat.m.add_item( pos, std::move( seed ) );
                } else {
                    item_group_spawner->apply( dat, px, py, pz, context );
                }
            }
            dat.m.furn_set( pos, chosen_furn );
        }
};

} // namespace

/** Place items from an item group */
class jmapgen_loot : public jmapgen_piece
{
        friend jmapgen_objects;

    public:
        explicit jmapgen_loot( const JsonObject &jsi ) :
            result_group( Item_group::Type::G_COLLECTION, 100, jsi.get_int( "ammo", 0 ),
                          jsi.get_int( "magazine", 0 ), "mapgen loot entry" )
            , chance( jsi.get_int( "chance", 100 ) ) {
            const item_group_id group( jsi.get_string( "group", std::string() ) );
            itype_id ity;
            jsi.read( "item", ity );

            if( group.is_empty() == ity.is_empty() ) {
                jsi.throw_error( "must provide either item or group" );
            }
            if( !group.is_empty() && !item_group::group_is_defined( group ) ) {
                ccb::internal::mapgen_split::set_mapgen_defer( jsi, "group", "no such item group" );
            }
            if( !ity.is_empty() && !item::type_is_defined( ity ) ) {
                ccb::internal::mapgen_split::set_mapgen_defer(
                    jsi, "item", "no such item type '" + ity.str() + "'" );
            }

            if( group.is_empty() ) {
                std::string variant;
                if( jsi.has_string( "variant" ) ) {
                    variant = jsi.get_string( "variant" );
                }
                result_group.add_item_entry( item_controller->migrate_id( ity ), 100, variant );
            } else {
                result_group.add_group_entry( group, 100 );
            }
        }

        void apply( const mapgendata &dat, const jmapgen_int &x, const jmapgen_int &y, const jmapgen_int &z,
                    const std::string &/*context*/ ) const override {
            if( ccb::sim::random::range( dat.m.world(),  0, 99 ) < chance ) {
                const Item_spawn_data *const isd = &result_group;
                std::vector<item> spawn;
                spawn.reserve( 20 );
                isd->create( spawn, calendar::start_of_cataclysm_for( dat.m.world() ),
                             spawn_flags::use_spawn_rate, dat.m.world() );
                const tripoint_bub_ms pos( ccb::sim::random::range( dat.m.world(),  x.val, x.valmax ),
                                           ccb::sim::random::range( dat.m.world(),  y.val, y.valmax ),
                                           dat.zlevel() + z.get( dat.m.world() ) );
                const std::string &civic_variant = north_america::civic_flag_variant();
                if( !civic_variant.empty() && is_civic_flagpole( dat.m, pos ) &&
                    itype_national_flag.is_valid() ) {
                    for( item &it : spawn ) {
                        if( it.typeId() == itype_american_flag && !ccb::domains::items::has_itype_variant( it,  false ) ) {
                            ccb::domains::items::set_itype_variant( it.convert( itype_national_flag ),  civic_variant,
                                                                    dat.m.world() );
                        }
                    }
                }
                dat.m.spawn_items( pos, spawn );
            }
        }

    private:
        Item_group result_group;
        int chance;
};

template<>
void jmapgen_objects::load_objects<jmapgen_loot>(
    const JsonArray &parray, std::string_view/*context*/ )
{
    for( JsonObject jsi : parray ) {
        jmapgen_place where( jsi );
        where.offset( m_offset );

        if( !check_bounds( where, jsi ) ) {
            jsi.allow_omitted_members();
            continue;
        }

        auto loot = make_shared_fast<jmapgen_loot>( jsi );
        const float rate = std::max( options_manager::get_option<float>(
                                         DynamicDataLoader::get_instance().options(),  "ITEM_SPAWNRATE" ), 1.0f );

        if( where.repeat.valmax != 1 ) {
            where.repeat.val = std::max( static_cast<int>( where.repeat.val * rate ), 1 );
            where.repeat.valmax = std::max( static_cast<int>( where.repeat.valmax * rate ), 1 );
        } else if( loot->chance != 100 ) {
            loot->chance = std::max( std::min( static_cast<int>( loot->chance * rate ), 100 ), 1 );
        }

        add( where, loot );
    }
}

namespace ccb::internal::mapgen_split
{

void load_item_object( jmapgen_objects &objects, const JsonObject &jo,
                       const std::string &member_name, const std::string &context )
{
    if( member_name == "place_item" ) {
        objects.load_objects<jmapgen_spawn_item>( jo, member_name, context );
    } else if( member_name == "place_vendingmachines" ) {
        objects.load_objects<jmapgen_vending_machine>( jo, member_name, context );
    } else if( member_name == "place_toilets" ) {
        objects.load_objects<jmapgen_toilet>( jo, member_name, context );
    } else if( member_name == "place_liquids" ) {
        objects.load_objects<jmapgen_liquid_item>( jo, member_name, context );
    } else if( member_name == "place_corpses" ) {
        objects.load_objects<jmapgen_corpse>( jo, member_name, context );
    } else if( member_name == "place_gaspumps" ) {
        objects.load_objects<jmapgen_gaspump>( jo, member_name, context );
    } else if( member_name == "place_items" ) {
        objects.load_objects<jmapgen_item_group>( jo, member_name, context );
    } else if( member_name == "place_loot" ) {
        objects.load_objects<jmapgen_loot>( jo, member_name, context );
    }
}

void load_item_palette( mapgen_palette &pal, const JsonObject &jo,
                        const std::string &member_name, const std::string &context )
{
    if( member_name == "vendingmachines" ) {
        pal.load_place_mapings<jmapgen_vending_machine>(
            jo, member_name, pal.format_placings, context );
    } else if( member_name == "toilets" ) {
        pal.load_place_mapings<jmapgen_toilet>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "gaspumps" ) {
        pal.load_place_mapings<jmapgen_gaspump>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "items" ) {
        pal.load_place_mapings<jmapgen_item_group>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "item" ) {
        pal.load_place_mapings<jmapgen_spawn_item>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "sealed_item" ) {
        pal.load_place_mapings<jmapgen_sealed_item>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "liquids" ) {
        pal.load_place_mapings<jmapgen_liquid_item>( jo, member_name, pal.format_placings, context );
    } else if( member_name == "corpses" ) {
        pal.load_place_mapings<jmapgen_corpse>( jo, member_name, pal.format_placings, context );
    }
}

shared_ptr_fast<const jmapgen_piece> make_jmapgen_item_group(
    const item_group_id &group, const jmapgen_int &chance )
{
    return make_shared_fast<jmapgen_item_group>( group, chance );
}

} // namespace ccb::internal::mapgen_split

#pragma once
#ifndef CATA_SRC_IEXAMINE_H
#define CATA_SRC_IEXAMINE_H

#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "coords_fwd.h"
#include "calendar.h"
#include "ret_val.h"
#include "translation.h"
#include "type_id.h"

class Character;
class JsonObject;
class item;
class item_location;
class map;
class npc;
class time_duration;
class time_point;
class vpart_reference;
struct appliance_conversion_selection;
struct furn_t;
struct islot_seed;
struct itype;

using seed_tuple = std::tuple<itype_id, std::string, int>;

struct iexamine_actor {
    const std::string type;
    translation name;

    explicit iexamine_actor( const std::string &type ) : type( type ) {}

    virtual void load( const JsonObject &, const std::string & ) = 0;
    virtual void call( Character &, const tripoint_bub_ms & ) const = 0;
    virtual void finalize() const = 0;
    virtual bool try_execute_appliance_conversion( Character &/*who*/, map &/*here*/,
            const tripoint_bub_ms &/*tile*/, const appliance_conversion_selection &/*choice*/ ) const {
        return false;
    }

    virtual std::unique_ptr<iexamine_actor> clone() const = 0;

    virtual ~iexamine_actor() = default;

    std::string get_name() const {
        return name.translated();
    }
};

enum fuel_station_fuel_type {
    FUEL_TYPE_NONE,
    FUEL_TYPE_GASOLINE,
    FUEL_TYPE_DIESEL
};

namespace iexamine
{

bool can_hack( Character &you );

bool try_start_hacking( Character &you, const tripoint_bub_ms &examp );

void egg_sack_generic( Character &you, const tripoint_bub_ms &examp, const mtype_id &montype );

void none( Character &you, const tripoint_bub_ms &examp );

bool always_false( const map &here, const tripoint_bub_ms &examp );
bool always_false( const tripoint_bub_ms &examp );
bool false_and_debugmsg( const map &here, const tripoint_bub_ms &examp );
// WAVE2-CROSS-SHARD: pending src/mapdata.cpp:849,865,938 / src/action.cpp:701,707 (Shard D)
bool false_and_debugmsg( const tripoint_bub_ms &examp );
bool always_true( const map &here, const tripoint_bub_ms &examp );
bool always_true( const tripoint_bub_ms &examp );
bool harvestable_now( const map &here, const tripoint_bub_ms &examp );
// WAVE2-CROSS-SHARD: pending src/mapdata.cpp:849,865,938 / src/action.cpp:701,707 (Shard D)
bool harvestable_now( const tripoint_bub_ms &examp );

void gaspump( Character &you, const tripoint_bub_ms &examp );
void atm( Character &you, const tripoint_bub_ms &examp );
void vending( Character &you, const tripoint_bub_ms &examp );
void iso_recycler( Character &you, const tripoint_bub_ms &examp );
void elevator( Character &you, const tripoint_bub_ms &examp );
void genemill( Character &you, const tripoint_bub_ms &examp );
void nanofab( Character &you, const tripoint_bub_ms &examp );
void nanoforge( Character &you, const tripoint_bub_ms &examp );
void controls_gate( Character &you, const tripoint_bub_ms &examp );
void cardreader( Character &you, const tripoint_bub_ms &examp );
void cardreader_robofac( Character &you, const tripoint_bub_ms &examp );
void cardreader_foodplace( Character &you, const tripoint_bub_ms &examp );
void intercom( Character &you, const tripoint_bub_ms &examp );
void intercom_balthazar( Character &you, const tripoint_bub_ms &examp );
void cvdmachine( Character &you, const tripoint_bub_ms &examp );
void change_appearance( Character &you, const tripoint_bub_ms &examp );
void rubble( Character &you, const tripoint_bub_ms &examp );
void chainfence( Character &you, const tripoint_bub_ms &examp );
void bars( Character &you, const tripoint_bub_ms &examp );
void deployed_furniture( Character &you, const tripoint_bub_ms &pos );
void portable_structure( Character &you, const tripoint_bub_ms &examp );
void pit( Character &you, const tripoint_bub_ms &examp );
void pit_covered( Character &you, const tripoint_bub_ms &examp );
void thin_ice( Character &you, const tripoint_bub_ms &examp );
void safe( Character &you, const tripoint_bub_ms &examp );
void gunsafe_el( Character &you, const tripoint_bub_ms &examp );
void harvest_furn_nectar( Character &you, const tripoint_bub_ms &examp );
void harvest_furn( Character &you, const tripoint_bub_ms &examp );
void harvest_ter_nectar( Character &you, const tripoint_bub_ms &examp );
void harvest_ter( Character &you, const tripoint_bub_ms &examp );
void fertilize_terrain( Character &you, const tripoint_bub_ms &examp );
void harvested_plant( Character &you, const tripoint_bub_ms &examp );
void locked_object( Character &you, const tripoint_bub_ms &examp );
void locked_object_pickable( Character &you, const tripoint_bub_ms &examp );
void bulletin_board( Character &you, const tripoint_bub_ms &examp );
void pedestal_wyrm( Character &you, const tripoint_bub_ms &examp );
void pedestal_temple( Character &you, const tripoint_bub_ms &examp );
void door_peephole( Character &you, const tripoint_bub_ms &examp );
void fswitch( Character &you, const tripoint_bub_ms &examp );
void flower_tulip( Character &you, const tripoint_bub_ms &examp );
void flower_spurge( Character &you, const tripoint_bub_ms &examp );
void flower_poppy( Character &you, const tripoint_bub_ms &examp );
void flower_cactus( Character &you, const tripoint_bub_ms &examp );
void flower_bluebell( Character &you, const tripoint_bub_ms &examp );
void flower_dahlia( Character &you, const tripoint_bub_ms &examp );
void flower_marloss( Character &you, const tripoint_bub_ms &examp );
void fungus( Character &you, const tripoint_bub_ms &examp );
void dirtmound( Character &you, const tripoint_bub_ms &examp );
void aggie_plant( Character &you, const tripoint_bub_ms &examp );
void tree_hickory( Character &you, const tripoint_bub_ms &examp );
void tree_maple( Character &you, const tripoint_bub_ms &examp );
void tree_maple_tapped( Character &you, const tripoint_bub_ms &examp );
void shrub_marloss( Character &you, const tripoint_bub_ms &examp );
void tree_marloss( Character &you, const tripoint_bub_ms &examp );
void shrub_wildveggies( Character &you, const tripoint_bub_ms &examp );
void part_con( Character &you, const tripoint_bub_ms &examp );
void water_source( Character &, const tripoint_bub_ms &examp );
void finite_water_source( Character &, const tripoint_bub_ms &examp );
void kiln_empty( Character &you, const tripoint_bub_ms &examp );
void kiln_full( Character &you, const tripoint_bub_ms &examp );
void stook_empty( Character &, const tripoint_bub_ms &examp );
void stook_full( Character &, const tripoint_bub_ms &examp );
void arcfurnace_empty( Character &you, const tripoint_bub_ms &examp );
void arcfurnace_full( Character &you, const tripoint_bub_ms &examp );
void autoclave_empty( Character &you, const tripoint_bub_ms &examp );
void autoclave_full( Character &, const tripoint_bub_ms &examp );
void fireplace( Character &you, const tripoint_bub_ms &examp );
void fvat_empty( Character &you, const tripoint_bub_ms &examp );
void fvat_full( Character &you, const tripoint_bub_ms &examp );
void compost_empty( Character &you, const tripoint_bub_ms &examp );
void compost_full( Character &you, const tripoint_bub_ms &examp );
void keg( Character &you, const tripoint_bub_ms &examp );
void reload_furniture( Character &you, const tripoint_bub_ms &examp );
void curtains( Character &you, const tripoint_bub_ms &examp );
void sign( Character &you, const tripoint_bub_ms &examp );
void pay_gas( Character &you, const tripoint_bub_ms &examp );
void ledge( Character &you, const tripoint_bub_ms &examp );
void autodoc( Character &you, const tripoint_bub_ms &examp );
void attunement_altar( Character &you, const tripoint_bub_ms &examp );
void translocator( Character &you, const tripoint_bub_ms &examp );
void quern_examine( Character &you, const tripoint_bub_ms &examp );
void smoker_options( Character &you, const tripoint_bub_ms &examp );
void open_safe( Character &you, const tripoint_bub_ms &examp );
void workbench( Character &you, const tripoint_bub_ms &examp );
void workbench_internal( Character &you, const tripoint_bub_ms &examp,
                         const std::optional<vpart_reference> &part );
void workout( Character &you, const tripoint_bub_ms &examp );
void invalid( Character &you, const tripoint_bub_ms &examp );

bool pour_into_keg( map &here, const tripoint_bub_ms &pos, item &liquid, bool silent );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool pour_into_keg( const tripoint_bub_ms &pos, item &liquid, bool silent );
std::optional<tripoint_bub_ms> getGasPumpByNumber( const map &here, const tripoint_bub_ms &p,
        int number );
bool toPumpFuel( map &here, const tripoint_bub_ms &src, const tripoint_bub_ms &dst, int units );
std::optional<tripoint_bub_ms> getNearFilledGasTank( map &here, const tripoint_bub_ms &center,
        int &fuel_units, fuel_station_fuel_type &fuel_type );

bool has_keg( const map &here, const tripoint_bub_ms &pos );
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool has_keg( const tripoint_bub_ms &pos );

std::list<item> get_harvest_items( const itype &type, int plant_count,
                                   int seed_count, bool byproducts,
                                   const time_point &now = calendar::turn_zero );

// Planting functions
std::vector<seed_tuple> get_seed_entries( const std::vector<item_location> &seed_inv );
int query_seed( const std::vector<seed_tuple> &seed_entries );
void plant_seed( Character &you, const tripoint_bub_ms &examp, const itype_id &seed_id );
void clear_overgrown( Character &you, const tripoint_bub_ms &examp );
void harvest_plant_ex( Character &you, const tripoint_bub_ms &examp );
void harvest_plant( Character &you, const tripoint_bub_ms &examp, bool from_activity );
void fertilize_plant( Character &you, const tripoint_bub_ms &tile, const itype_id &fertilizer );
itype_id choose_fertilizer( Character &you, const std::string &pname, bool ask_player );
ret_val<void> can_fertilize( Character &you, const tripoint_bub_ms &tile,
                             const itype_id &fertilizer );

// Irrigation helpers
int get_plant_max_water( const furn_t &furn );
float get_plant_water_consumption_multiplier( const furn_t &furn );
item *get_seed_at( map &here, const tripoint_bub_ms &p );
// Sync the plant tile (grow_plant) and return the seed item, or nullptr if none.
// This is the common pattern for callers that need authoritative plant state.
item *sync_and_get_seed_at( map &here, const tripoint_bub_ms &p );
bool is_plant_fertilized( const item &seed );
void set_plant_fertilized( item &seed, bool fertilized );
int get_plant_water( const item &seed );
void set_plant_water( item &seed, int water );
int get_seed_water_consumption( const item &seed );
time_point get_plant_last_water_check( const item &seed );
void set_plant_last_water_check( item &seed, const time_point &turn );
// Authoritative plant progress.  Value is in BASE growth units: one base unit is
// the amount of growth a plant with furniture multiplier 1.0 gets in one turn at
// CROP_GROWTH_SPEED 1.0.  Natural growth adds elapsed * growth_multiplier *
// CROP_GROWTH_SPEED to this variable, but the stored value itself is independent
// of the current world speed option.
int get_plant_effective_growth_turns( const item &seed );
void set_plant_effective_growth_turns( item &seed, int turns );
// Set the authoritative effective growth time (in base growth units) and keep
// the seed's birthday in sync so that age() remains consistent with it.
void set_plant_effective_growth_time( item &seed, time_duration effective,
                                      float growth_multiplier, float crop_growth_speed,
                                      const ccb::sim::WorldRuntime *rt = nullptr );
void water_plant( Character &you, const tripoint_bub_ms &examp );
bool can_water_plant( Character &you, const tripoint_bub_ms &examp );
int rain_water_for_weather( const weather_type_id &weather );
std::string plant_water_description( map &here, const tripoint_bub_ms &p );

// Plant growth helpers
int get_plant_current_stage_idx( const map &here, const tripoint_bub_ms &p,
                                 const std::vector<std::pair<flag_id, time_duration>> &growth_stages );
int get_plant_mature_stage_idx( const islot_seed &seed_data );
int get_plant_harvest_stage_idx( const islot_seed &seed_data );
int get_plant_overgrown_stage_idx( const islot_seed &seed_data );
time_duration get_plant_stage_threshold( const islot_seed &seed_data, int stage_idx );
time_duration get_plant_effective_growth_time( const item &seed, float growth_multiplier,
        const time_point &now );
std::string plant_age_description( const item &seed, float growth_multiplier,
                                   const time_point &now );

// Unified plant stage / maturity helpers based on effective growth time.
int get_plant_stage_idx_from_effective_time( const islot_seed &seed_data,
        const time_duration &effective_time );
int get_plant_current_stage_idx_from_effective( map &here, const tripoint_bub_ms &p );
bool is_plant_harvestable( map &here, const tripoint_bub_ms &p );
bool is_plant_mature( map &here, const tripoint_bub_ms &p );
bool is_plant_overgrown( map &here, const tripoint_bub_ms &p );

// Run plant lifecycle EOCs with standard context variables.
void run_plant_eocs(
    const std::vector<effect_on_condition_id> &eocs,
    Character &alpha,
    map &here,
    const tripoint_bub_ms &plant_pos,
    const item &seed,
    const std::string &old_stage,
    const std::string &new_stage,
    const std::map<std::string, std::string> &string_context = {},
    const std::map<std::string, double> &num_context = {} );

// Run one complete plant lifecycle phase: furniture EOCs, seed EOCs, then Lua-first handlers.
void run_plant_lifecycle_event(
    std::string_view phase,
    Character &alpha,
    map &here,
    const tripoint_bub_ms &plant_pos,
    const item &seed,
    const std::string &old_stage,
    const std::string &new_stage,
    const std::map<std::string, std::string> &string_context = {},
    const std::map<std::string, double> &num_context = {},
    std::optional<furn_str_id> source_furniture = std::nullopt );

// Skill training common functions
void practice_survival_while_foraging( Character &who );

} // namespace iexamine

namespace iexamine_helper
{
bool can_drink_nectar( const Character &you );
bool drink_nectar( Character &you );
void handle_harvest( Character &you, const itype_id &itemid, bool force_drop );
void handle_harvest( Character &you, item_location source, bool force_drop );
} // namespace iexamine_helper

using iexamine_examine_function = void ( * )( Character &, const tripoint_bub_ms & );
using iexamine_can_examine_function = bool ( * )( const tripoint_bub_ms & );
using iexamine_can_examine_map_function = bool ( * )( const map &, const tripoint_bub_ms & );
struct iexamine_functions {
    iexamine_can_examine_function can_examine = nullptr;
    iexamine_examine_function examine = nullptr;
    translation examine_name;
    iexamine_can_examine_map_function can_examine_on_map = nullptr;

    std::string get_name() const {
        return examine_name.translated();
    };
};

std::optional<iexamine_functions> find_iexamine_functions( const std::string &function_name );
iexamine_functions iexamine_functions_from_string( const std::string &function_name );

// Find the best available intercom operator for a faction.
// Prefers on-shift, awake operators. Falls back to any awake operator.
// Returns nullptr if no operator is found.
npc *find_intercom_operator( const ccb::sim::WorldRuntime *rt, const trait_id &marker_trait,
                             const faction_id &fac_id );
npc *find_intercom_operator( const trait_id &marker_trait,
                             const faction_id &fac_id );

#endif // CATA_SRC_IEXAMINE_H

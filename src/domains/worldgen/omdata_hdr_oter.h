#pragma once
#ifndef CATA_SRC_OMDATA_HDR_OTER_H
#define CATA_SRC_OMDATA_HDR_OTER_H

//terrain flags enum! this is for tracking the indices of each flag.
enum class oter_flags : int {
    known_down = 0,
    known_up,
    no_rotate,    // this tile doesn't have four rotated versions (north, east, south, west)
    should_not_spawn,
    water,
    river_tile,
    has_sidewalk,
    road,
    highway,
    highway_reserved,
    highway_special,
    bridge,
    ignore_rotation_for_adjacency,
    line_drawing, // does this tile have 8 versions, including straights, bends, tees, and a fourway?
    subway_connection,
    requires_predecessor,
    lake,
    lake_shore,
    ocean,
    ocean_shore,
    stream,
    ravine,
    ravine_edge,
    pp_generate_riot_damage,
    pp_generate_ruined,
    generic_loot,
    risk_extreme,
    risk_high,
    risk_low,
    source_ammo,
    source_animals,
    source_books,
    source_chemistry,
    source_clothing,
    source_construction,
    source_cooking,
    source_drink,
    source_electronics,
    source_fabrication,
    source_farming,
    source_food,
    source_forage,
    source_fuel,
    source_gun,
    source_luxury,
    source_medicine,
    source_people,
    source_safety,
    source_tailoring,
    source_vehicles,
    source_weapon,
    num_oter_flags
};

template<>
struct enum_traits<oter_flags> {
    static constexpr oter_flags last = oter_flags::num_oter_flags;
};

enum class oter_travel_cost_type : int {
    other,
    impassable,
    highway,
    road,
    field,
    crop_field,
    dirt_road,
    trail,
    forest,
    shore,
    swamp,
    water,
    air,
    structure,
    roof,
    basement,
    tunnel,
    last
};

template<>
struct enum_traits<oter_travel_cost_type> {
    static constexpr oter_travel_cost_type first = static_cast<oter_travel_cost_type>( 0 );
    static constexpr oter_travel_cost_type last = oter_travel_cost_type::last;
};

class oter_vision
{
    public:
        struct blended_omt {
            oter_id id;
            std::string sym;
            nc_color color;
            std::string name;
        };

        struct level {
            translation name;
            uint32_t symbol = 0;
            nc_color color = c_black;
            std::string looks_like;
            bool blends_adjacent;

            void deserialize( const JsonObject &jo );
        };
        const level *viewed( om_vision_level ) const;

        static void load_oter_vision( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        static void reset();
        static void check_oter_vision();
        static const std::vector<oter_vision> &get_all();

        oter_vision_id get_id() const;

        void load( const JsonObject &jo, std::string_view src );
        void check() const;

        static blended_omt get_blended_omt_info( overmapbuffer &omb, const tripoint_abs_omt &omp,
                om_vision_level vision );

    private:
        friend class generic_factory<oter_vision>;
        friend struct mod_tracker;
        friend class cata::lua_platform::content_transaction;
        oter_vision_id id;
        std::vector<std::pair<oter_vision_id, mod_id>> src;
        bool was_loaded = false;

        std::vector<level> levels;
};

struct oter_lua_handler {
    std::string mod_id;
    std::string handler_id;
};

struct oter_type_t {
        friend class cata::lua_platform::world_content_transaction;
    public:
        static const oter_type_t null_type;

        string_id<oter_type_t> id;
        std::vector<std::pair<string_id<oter_type_t>, mod_id>> src;
    private:
        friend struct oter_t;
        translation name;
        uint32_t symbol = 0;
        nc_color color = c_black;
    public:
        overmap_land_use_code_id land_use_code = overmap_land_use_code_id::NULL_ID();
        string_id<map_data_summary> default_map_data;
        std::vector<std::string> looks_like;
        enum class see_costs : uint8_t {
            all_clear, // no vertical or horizontal obstacles
            none, // no horizontal obstacles
            low, // low horizontal obstacles or few higher ones
            medium, // medium horizontal obstacles
            spaced_high, //
            high, // 0.9
            full_high, // 0.99
            opaque, // cannot see through
            last
        };
        static double see_cost_value( see_costs cost );

        see_costs see_cost = see_costs::none;     // Affects how far the player can see in the overmap
        oter_travel_cost_type travel_cost_type =
            oter_travel_cost_type::other;  // Affects the pathfinding and travel times
        std::string extras = "none";
        int mondensity = 0;
        effect_on_condition_id entry_EOC;
        effect_on_condition_id exit_EOC;
        std::optional<oter_lua_handler> lua_entry_handler;
        // Spawns are added to the submaps *once* upon mapgen of the submaps
        overmap_static_spawns static_spawns;
        bool was_loaded = false;
        std::optional<ter_str_id> uniform_terrain;

        oter_vision_id vision_levels;

        std::vector<pp_generator_id> post_process_generators;

        std::string get_symbol() const;

        uint32_t get_uint32_symbol() const {
            return symbol;
        }

        nc_color get_color() const {
            return color;
        }

        oter_type_t() = default;

        oter_id get_first() const;
        oter_id get_rotated( om_direction::type dir ) const;
        oter_id get_linear( size_t n ) const;

        bool has_flag( oter_flags flag ) const {
            return flags[flag];
        }

        void set_flag( oter_flags flag, bool value = true ) {
            flags.set( flag, value );
        }

        void load( const JsonObject &jo, std::string_view src );
        void check() const;
        void finalize();

        bool is_rotatable() const {
            return !has_flag( oter_flags::no_rotate ) && !has_flag( oter_flags::line_drawing );
        }

        bool is_linear() const {
            return has_flag( oter_flags::line_drawing );
        }

        bool has_connections() const {
            return !connect_group.empty();
        }

        bool connects_to( const oter_type_id &other ) const {
            return has_connections() && connect_group == other->connect_group;
        }

    private:
        enum_bitset<oter_flags> flags;
        std::vector<oter_id> directional_peers;
        std::string connect_group; // Group for connection when rendering overmap tiles

        void register_terrain( const oter_t &peer, size_t n, size_t max_n );
};

template<>
struct enum_traits<oter_type_t::see_costs> {
    static constexpr oter_type_t::see_costs last = oter_type_t::see_costs::last;
};

namespace io
{
template<>
std::string enum_to_string<oter_type_t::see_costs>( oter_type_t::see_costs );
} // namespace io

struct oter_t {
    private:
        const oter_type_t *type;

    public:
        oter_str_id id;         // definitive identifier.
        std::vector < std::pair < oter_str_id, mod_id>> src;

        oter_t();
        explicit oter_t( const oter_type_t &type );
        oter_t( const oter_type_t &type, om_direction::type dir );
        oter_t( const oter_type_t &type, size_t line );

        const string_id<oter_type_t> &get_type_id() const {
            return type->id;
        }

        std::string get_mapgen_id() const;
        oter_id get_rotated( om_direction::type dir ) const;

        bool blends_adjacent( om_vision_level vision ) const;

        std::string get_name( om_vision_level ) const;
        std::string get_symbol( om_vision_level, bool from_land_use_code = false ) const;
        uint32_t get_uint32_symbol() const;
        nc_color get_color( om_vision_level, bool from_land_use_code = false ) const;

        std::string get_tileset_id( om_vision_level vision ) const;

        // dir is only meaningful for rotatable, non-linear terrain.  If you
        // need an answer that also works for linear terrain, call
        // get_rotation() instead.
        om_direction::type get_dir() const {
            return dir;
        }

        size_t get_line() const {
            return line;
        }
        void get_rotation_and_subtile( int &rotation, int &subtile ) const;
        int get_rotation() const;

        double get_see_cost() const {
            return oter_type_t::see_cost_value( type->see_cost );
        }
        bool can_see_down_through() const {
            return type->see_cost == oter_type_t::see_costs::all_clear;
        }
        oter_travel_cost_type get_travel_cost_type() const {
            return type->travel_cost_type;
        }

        const std::string &get_extras() const {
            return type->extras;
        }

        int get_mondensity() const {
            return type->mondensity;
        }

        effect_on_condition_id get_entry_EOC() const {
            return type->entry_EOC;
        }

        effect_on_condition_id get_exit_EOC() const {
            return type->exit_EOC;
        }

        const std::optional<oter_lua_handler> &get_lua_entry_handler() const {
            return type->lua_entry_handler;
        }

        const overmap_static_spawns &get_static_spawns() const {
            return type->static_spawns;
        }

        const std::vector<pp_generator_id> &get_post_process_generators() const {
            return type->post_process_generators;
        }

        overmap_land_use_code_id get_land_use_code() const {
            return type->land_use_code;
        }

        bool type_is( const int_id<oter_type_t> &type_id ) const;
        bool type_is( const oter_type_t &type ) const;

        bool has_connection( om_direction::type dir ) const;

        bool has_flag( oter_flags flag ) const {
            return type->has_flag( flag );
        }

        bool is_rotatable() const {
            return type->is_rotatable();
        }

        bool is_linear() const {
            return type->is_linear();
        }

        bool is_river() const {
            return type->has_flag( oter_flags::river_tile );
        }

        bool is_wooded() const {
            return type->land_use_code == land_use_code_forest ||
                   type->land_use_code == land_use_code_wetland ||
                   type->land_use_code == land_use_code_wetland_forest ||
                   type->land_use_code == land_use_code_wetland_saltwater;
        }

        bool is_water() const {
            return type->has_flag( oter_flags::water );
        }
        bool is_lake() const {
            return type->has_flag( oter_flags::lake );
        }

        bool is_lake_shore() const {
            return type->has_flag( oter_flags::lake_shore );
        }

        bool is_ocean() const {
            return type->has_flag( oter_flags::ocean );
        }

        bool is_ocean_shore() const {
            return type->has_flag( oter_flags::ocean_shore );
        }

        bool is_ravine() const {
            return type->has_flag( oter_flags::ravine );
        }

        bool is_ravine_edge() const {
            return type->has_flag( oter_flags::ravine_edge );
        }

        bool has_uniform_terrain() const {
            return !!type->uniform_terrain;
        }

        std::optional<ter_str_id> get_uniform_terrain() const {
            return type->uniform_terrain;
        }

        bool is_road() const {
            return type->has_flag( oter_flags::road );
        }

        bool is_highway() const {
            return type->has_flag( oter_flags::highway );
        }

        bool is_highway_reserved() const {
            return type->has_flag( oter_flags::highway_reserved );
        }

        bool is_highway_special() const {
            return type->has_flag( oter_flags::highway_special );
        }

    private:
        om_direction::type dir = om_direction::type::none;
        uint32_t symbol;
        uint32_t symbol_alt;
        size_t line = 0;         // Index of line. Only valid in case of line drawing.
};

#endif // CATA_SRC_OMDATA_HDR_OTER_H

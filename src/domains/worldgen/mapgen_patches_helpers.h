#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_PATCHES_HELPERS_H
#define CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_PATCHES_HELPERS_H

class mapgen_function_json : public mapgen_function_json_base, public virtual mapgen_function
{
    public:
        void setup() override;
        void finalize_parameters() override;
        void check() const override;
        void check_with_cache(
            ccb::internal::mapgen_split::mapgen_check_cache *active_cache ) const override;
        void check_consistent_with( const oter_t & ) const override;
        bool expects_predecessor() const override;
        void generate( mapgendata & ) override;
        mapgen_parameters get_mapgen_params( mapgen_parameter_scope ) const override;
        mapgen_function_json( JsonObject &&jsobj, dbl_or_var w,
                              const std::string &context,
                              const point_rel_omt &grid_offset, const point_rel_omt &grid_total );
        ~mapgen_function_json() override = default;

        cata::value_ptr<mapgen_value<ter_id>> fill_ter;
        oter_id predecessor_mapgen;

        const mapgen_value<ter_id> *get_fill_ter() const override {
            return fill_ter.get();
        }

    protected:
        bool setup_internal( const JsonObject &jo ) override;

    private:
        jmapgen_int rotation;
        oter_str_id fallback_predecessor_mapgen_;
};

class update_mapgen_function_json : public mapgen_function_json_base
{
    public:
        update_mapgen_function_json( JsonObject &&jsobj, const std::string &context );
        update_mapgen_function_json( const update_mapgen_function_json & );
        update_mapgen_function_json( update_mapgen_function_json && );
        update_mapgen_function_json &operator=( const update_mapgen_function_json & );
        update_mapgen_function_json &operator=( update_mapgen_function_json && );
        ~update_mapgen_function_json() override;

        void setup();
        bool setup_update( const JsonObject &jo );
        void finalize_parameters();
        void check( ccb::internal::mapgen_split::mapgen_check_cache *active_cache = nullptr ) const;
        // Returns an empty string on success and the name of a colliding "vehicle" on failure.
        ret_val<void> update_map(
            ccb::sim::WorldRuntime *rt,
            const tripoint_abs_omt &omt_pos, const mapgen_arguments &, const tripoint_rel_ms &offset,
            mission *miss, bool verify = false, bool mirror_horizontal = false,
            bool mirror_vertical = false, int rotation = 0 ) const;
        /** Apply only the map-local portion; no player/cache/roof side effects. */
        ret_val<void> update_map_platform_transaction(
            ccb::sim::WorldRuntime *rt,
            const tripoint_abs_omt &omt_pos, const mapgen_arguments &,
            const tripoint_rel_ms &offset, mission *miss, bool verify = false,
            bool mirror_horizontal = false, bool mirror_vertical = false,
            int rotation = 0 ) const;
        // Returns an empty string on success and the name of a colliding "vehicle" on failure.
        ret_val<void> update_map( const mapgendata &md,
                                  const tripoint_rel_ms &offset = tripoint_rel_ms::zero,
                                  bool verify = false ) const;

    protected:
        bool setup_internal( const JsonObject &/*jo*/ ) override;
        cata::value_ptr<mapgen_value<ter_id>> fill_ter;

    private:
        ret_val<void> update_map_internal(
            ccb::sim::WorldRuntime *rt,
            const tripoint_abs_omt &omt_pos, const mapgen_arguments &,
            const tripoint_rel_ms &offset, mission *miss, bool verify,
            bool mirror_horizontal, bool mirror_vertical, int rotation,
            bool platform_transaction ) const;
};

// A typed update assembled by Lua. It uses the same placement phases and
// smallmap lifecycle as registered updates without a JSON definition.
class mapgen_function_json_nested;

class mapgen_patch final : private update_mapgen_function_json
{
    public:
        mapgen_patch();
        mapgen_patch( const mapgen_patch & );
        mapgen_patch( mapgen_patch && );
        mapgen_patch &operator=( const mapgen_patch & );
        mapgen_patch &operator=( mapgen_patch && );
        ~mapgen_patch() override;
        void keep_orientation();
        void preserve_tile_contents();
        void erase_before_terrain();
        void add_terrain( const jmapgen_place &where, const ter_str_id &id );
        void add_terrain( const jmapgen_place &where, const std::vector<std::pair<ter_str_id, int>> &choices );
        void add_furniture( const jmapgen_place &where, const furn_str_id &id );
        void add_furniture( const jmapgen_place &where, const std::vector<std::pair<furn_str_id, int>> &choices );
        void add_monster_group( const jmapgen_place &where, const mongroup_id &group,
                                const jmapgen_int &pack_size, bool one_or_none,
                                bool mission_target, const std::optional<translation> &name );
        void add_monster( const jmapgen_place &where, const mtype_id &monster,
                          const jmapgen_int &chance, bool one_or_none );
        void add_npc( const jmapgen_place &where, const npc_template_id &id, bool mission_target,
                      const std::string &unique_id );
        void remove_npc( const npc_template_id &id, const std::string &unique_id );
        void clear_items( const point &first, const point &last );
        void set_faction_owner( const jmapgen_place &where, const faction_id &owner );
        void add_item_group( const jmapgen_place &where, const item_group_id &group,
                             const jmapgen_int &chance );
        void add_named_stamp( const jmapgen_place &where,
                              const std::vector<std::pair<nested_mapgen_id, int>> &choices );
        void add_stamp( const jmapgen_place &where, const mapgen_patch &layout, int chance );
        std::shared_ptr<mapgen_function_json_nested> freeze_nested( int size,
                const std::string &context ) const;
        std::unique_ptr<update_mapgen_function_json> freeze_update( const std::string &context ) const;
        ret_val<void> run( ccb::sim::WorldRuntime *rt, const tripoint_abs_omt &position,
                           mission *active_mission, bool cancel_on_collision ) const;

    private:
        void add_piece( const jmapgen_place &where,
                        const shared_ptr_fast<const jmapgen_piece> &piece,
                        const point &local_extent = point::zero );
        point extent_{ -1, -1 };
        int min_z_offset_ = 0;
        int max_z_offset_ = 0;
};

class mapgen_function_json_nested : public mapgen_function_json_base
{
    public:
        void setup();
        void finalize_parameters();
        void check( ccb::internal::mapgen_split::mapgen_check_cache *active_cache = nullptr ) const;
        mapgen_function_json_nested( JsonObject &&jsobj, const std::string &context );
        mapgen_function_json_nested( const std::string &context, int size,
                                     jmapgen_objects placements, std::vector<jmapgen_setmap> setmap,
                                     const enum_bitset<jmapgen_flags> &flags );
        ~mapgen_function_json_nested() override = default;

        void nest( const mapgendata &md, const tripoint_rel_ms &offset,
                   const std::string &outer_context ) const;
    protected:
        bool setup_internal( const JsonObject &jo ) override;

    private:
        jmapgen_int rotation;
};

class nested_mapgen
{
    public:
        const weighted_int_list<std::shared_ptr<mapgen_function_json_nested>> &funcs() const {
            return funcs_;
        }
        void add( const std::shared_ptr<mapgen_function_json_nested> &p, int weight );
        void remove( const std::shared_ptr<mapgen_function_json_nested> &p );
        // Returns a set containing every relative coordinate of a point that
        // might have something placed by this mapgen
        std::unordered_set<point_rel_ms> all_placement_coords() const;
    private:
        weighted_int_list<std::shared_ptr<mapgen_function_json_nested>> funcs_;
};

class update_mapgen
{
    public:
        const std::vector<std::unique_ptr<update_mapgen_function_json>> &funcs() const {
            return funcs_;
        }
        void add( std::unique_ptr<update_mapgen_function_json> &&p );
        void remove( const update_mapgen_function_json *p );
    private:
        std::vector<std::unique_ptr<update_mapgen_function_json>> funcs_;
};

/////////////////////////////////////////////////////////
///// global per-terrain mapgen function lists
/*
 * Load mapgen function of any type from a json object
 */
std::shared_ptr<mapgen_function> load_mapgen_function( const JsonObject &jio,
        const std::string &id_base, const point_rel_omt &offset, const point_rel_omt &total );
void load_and_add_mapgen_function(
    const JsonObject &jio, const std::string &id_base, const point_rel_omt &offset,
    const point_rel_omt &total );
/*
 * Load the above directly from a file via init, as opposed to riders attached to overmap_terrain. Added check
 * for oter_mapgen / oter_mapgen_weights key, multiple possible ( i.e., [ "house_w_1", "duplex" ] )
 */
void load_mapgen( const JsonObject &jo );
void reset_mapgens();
/**
 * Attempts to register the built-in function @p key as mapgen for the overmap terrain @p key.
 * If there is no matching function, it does nothing (no error message) and returns -1.
 * Otherwise it returns the index of the added entry in the vector of @ref oter_mapgen.
 */
// @TODO this should go away. It is only used for old built-in mapgen. Mapgen should be done via JSON.
int register_mapgen_function( const std::string &key );
/**
 * Check that @p key is present in @ref oter_mapgen.
 */
bool has_mapgen_for( const std::string &key );
/**
 * Verify that the properties of a particular mapgen match the properties of
 * its overmap_terrain */
void check_mapgen_consistent_with( const std::string &key, const oter_t & );
/**
 * Check whether @p key is a valid update_mapgen id.
 */
bool has_update_mapgen_for( const update_mapgen_id & );
/*
 * Sets the above after init, and initializes mapgen_function_json instances as well
 */
void calculate_mapgen_weights(); // throws

void check_mapgen_definitions( const ccb::sim::WorldRuntime *rt );

/// move to building_generation
enum room_type {
    room_null,
    room_closet,
    room_lobby,
    room_chemistry,
    room_teleport,
    room_goo,
    room_cloning,
    room_vivisect,
    room_bionics,
    room_dorm,
    room_living,
    room_bathroom,
    room_kitchen,
    room_bedroom,
    room_backyard,
    room_study,
    room_split
};

// helpful functions
bool connects_to( const oter_id &there, int dir );
// wrappers for map:: functions
void line( map *m, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2, int z );
void line( tinymap *m, const ter_id &type, const point_omt_ms &p1, const point_omt_ms &p2 );
void line_furn( map *m, const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2,
                int z );
void line_furn( tinymap *m, const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2 );
void fill_background( map *m, const ter_id &type );
void fill_background( map *m, ter_id( *f )() );
void square( map *m, const ter_id &type, const point_bub_ms &p1, const point_bub_ms &p2 );
void square( map *m, ter_id( *f )(), const point_bub_ms &p1, const point_bub_ms &p2 );
void square( map *m, const weighted_int_list<ter_id> &f, const point_bub_ms &p1,
             const point_bub_ms &p2 );
void square_furn( map *m, const furn_id &type, const point_bub_ms &p1, const point_bub_ms &p2 );
void square_furn( tinymap *m, const furn_id &type, const point_omt_ms &p1, const point_omt_ms &p2 );
void rough_circle( map *m, const ter_id &type, const point_bub_ms &, int rad );
void rough_circle_furn( map *m, const furn_id &type, const point_bub_ms &, int rad );
void circle( map *m, const ter_id &type, double x, double y, double rad );
void circle( map *m, const ter_id &type, const point_bub_ms &, int rad );
void circle_furn( map *m, const furn_id &type, const point_bub_ms &, int rad );
void add_corpse( map *m, const point_bub_ms & );

extern std::map<nested_mapgen_id, nested_mapgen> nested_mapgens;
extern std::map<update_mapgen_id, update_mapgen> update_mapgens;

#endif // CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_PATCHES_HELPERS_H

#pragma once
#ifndef CATA_SRC_CLZONES_H
#define CATA_SRC_CLZONES_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/character/character_id.h"
#include "core/world_services_fwd.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/game/game_types.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/translation.h"
#include "domains/systems/translation_cache.h"
#include "domains/systems/type_id.h"

class cata_path;
class Character;
class JsonObject;
class JsonOut;
class JsonValue;
class input_context;
class item;
class map;
class vehicle;
class talker;
class const_talker;
class zone_manager;
struct construction;

namespace ccb
{
namespace sim
{
class WorldRuntime;
} // namespace sim
} // namespace ccb

namespace cata::lua_platform
{
class content_transaction;
class presentation_content_transaction;
} // namespace cata::lua_platform

inline const faction_id your_fac( "your_followers" );
const std::string type_fac_hash_str = "__FAC__";

extern const std::vector<zone_type_id> ignorable_zone_types;

class zone_type
{
    private:
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::presentation_content_transaction;
        translation name_;
        translation desc_;
        field_type_str_id field_;
    public:

        zone_type_id id;
        std::vector<std::pair<zone_type_id, mod_id>> src;
        bool was_loaded = false;

        zone_type() = default;
        explicit zone_type( const translation &name, const translation &desc,
                            const field_type_str_id &field ) : name_( name ),
            desc_( desc ), field_( field ) {}

        std::string name() const;
        std::string desc() const;
        field_type_str_id get_field() const;

        bool can_be_personal = false;
        bool hidden = false;

        static void load_zones( const JsonObject &jo, const std::string &src );
        static void finalize_all();
        static void reset();
        static std::uint64_t revision() noexcept;
        void load( const JsonObject &jo, std::string_view );
        /**
         * All zone types in the game.
         */
        static const std::vector<zone_type> &get_all();
        bool is_valid() const;
};

enum class zone_options_kind {
    none,
    plot,
    blueprint,
    loot,
    unload,
    study,
    ignorable,
};

#include "domains/map/clzones_hdr_options.h" // IWYU pragma: export

/**
 * These are zones the player can designate.
 */
enum class zone_scope { all, static_only, personal_only };

// Per-operation query state. Personal areas stay anchored at the initiating
// character's position while that character travels to do the work.
struct zone_query_context {
    character_id owner;
    tripoint_abs_ms origin;
    zone_scope scope = zone_scope::all;
    bool personal_allowed = false;
    bool legacy_personal = false;

    static zone_query_context for_character( const Character &who,
            const tripoint_abs_ms &origin, zone_scope scope = zone_scope::all );
};

bool start_owned_zone_sort( Character &who, zone_scope scope );

class zone_data
{
    private:
        friend class map;
        friend class vehicle;
        friend class zone_manager;
        friend class zone_edit_session;
        friend struct zone_edit_definition;

        static std::string new_identity();
        // Persistent logical identity; independent of container position and gameplay RNG.
        std::string identity = new_identity();
        bool editing_draft = false; // NOLINT(cata-serialize)
        std::string name;
        zone_type_id type;
        faction_id faction;
        bool invert;
        bool enabled;
        // if the zone has been turned off for an action
        bool temporarily_disabled; // NOLINT(cata-serialize)
        bool is_vehicle;
        tripoint_abs_ms start;
        tripoint_abs_ms end;
        //centered on the player
        bool is_personal;
        character_id personal_owner;
        tripoint_rel_ms personal_start;
        tripoint_rel_ms personal_end;
        // for personal zones a cached value for the global shift to where the player was at activity start
        tripoint_abs_ms cached_shift;
        shared_ptr_fast<zone_options> options_;
        bool is_displayed;
        // Transient object identity for generation-safe native handles.  Copies
        // and moves of the same logical zone retain the anchor, while a newly
        // constructed or deserialized zone receives a distinct identity.
        std::shared_ptr<const void> lifetime_identity =
            std::make_shared<unsigned char>( 0 ); // NOLINT(cata-serialize)
        safe_reference<vehicle> vehicle_owner; // NOLINT(cata-serialize)

    public:
        void set_vehicle_owner( vehicle &owner );
        safe_reference<vehicle> get_vehicle_owner() const;

        const std::string &get_identity() const {
            return identity;
        }
        static bool valid_identity( const std::string &value );
        // Owns its option data. Editing this copy cannot change caches or map fields.
        zone_data make_edit_draft() const;

        zone_data() {
            type = zone_type_id( "" );
            invert = false;
            enabled = false;
            temporarily_disabled = false;
            is_vehicle = false;
            is_personal = false;
            start = tripoint_abs_ms::zero;
            end = tripoint_abs_ms::zero;
            personal_start = tripoint_rel_ms::zero;
            personal_end = tripoint_rel_ms::zero;
            cached_shift = tripoint_abs_ms::zero;
            options_ = nullptr;
            is_displayed = false;
        }

        zone_data( const std::string &_name, const zone_type_id &_type, const faction_id &_faction,
                   bool _invert, const bool _enabled,
                   const shared_ptr_fast<zone_options> &_options = nullptr,
                   bool _is_displayed = false ) {
            name = _name;
            type = _type;
            faction = _faction;
            invert = _invert;
            enabled = _enabled;
            temporarily_disabled = false;
            is_vehicle = false;
            is_displayed = _is_displayed;

            // ensure that supplied options is of correct class
            if( _options == nullptr || !zone_options::is_valid( type, *_options ) ) {
                options_ = zone_options::create( type );
            } else {
                options_ = _options;
            }
        }

        zone_data( const std::string &_name, const zone_type_id &_type, const faction_id &_faction,
                   bool _invert, const bool _enabled,
                   const tripoint_abs_ms &_start, const tripoint_abs_ms &_end,
                   const shared_ptr_fast<zone_options> &_options = nullptr,
                   bool _is_displayed = false )
            : zone_data( _name, _type, _faction, _invert, _enabled, _options, _is_displayed ) {
            is_personal = false;
            start = _start;
            end = _end;
        }

        zone_data( const std::string &_name, const zone_type_id &_type, const faction_id &_faction,
                   bool _invert, const bool _enabled,
                   const tripoint_rel_ms &_start, const tripoint_rel_ms &_end,
                   const shared_ptr_fast<zone_options> &_options = nullptr,
                   bool _is_displayed = false )
            : zone_data( _name, _type, _faction, _invert, _enabled, _options, _is_displayed ) {
            is_personal = true;
            personal_start = _start;
            personal_end = _end;
        }

        // returns true if name is changed
        bool set_name( zone_manager &mgr );
        bool set_name( zone_manager &mgr, const std::string &new_name );
        // returns true if type is changed
        bool set_type( zone_manager &mgr, Character &player_character );
        // We need to be able to suppress the display of zones when the movement is part of a map rotation, as the underlying
        // field is automatically rotated by the map rotation itself.
        // One version for personal zones and one for the rest
        void set_position( zone_manager &mgr,
                           const std::pair<tripoint_abs_ms, tripoint_abs_ms> &position,
                           bool manual = true, bool update_avatar = true,
                           bool skip_cache_update = false, bool suppress_display_update = false );
        void set_position( zone_manager &mgr,
                           const std::pair<tripoint_rel_ms, tripoint_rel_ms> &position,
                           bool manual = true, bool update_avatar = true,
                           bool skip_cache_update = false, bool suppress_display_update = false );
        void set_enabled( zone_manager &mgr, bool enabled_arg );
        void set_temporary_disabled( zone_manager &mgr, bool enabled_arg );
        // Displays/removes display fields based on the current is_displayed value.
        // Can be used to "repair" the display when an overlapping field has removed its
        // part of the shared area, as well as for the actual setting/removal of the fields.
        void refresh_display( ccb::sim::WorldRuntime *world ) const;
        void toggle_display( zone_manager &mgr );
        void set_is_vehicle( bool is_vehicle_arg );

        static std::string make_type_hash( const zone_type_id &_type, const faction_id &_fac ) {
            return _type.c_str() + type_fac_hash_str + _fac.c_str();
        }
        static zone_type_id unhash_type( const std::string_view hash_type ) {
            size_t end = hash_type.find( type_fac_hash_str );
            if( end != std::string::npos && end < hash_type.size() ) {
                return zone_type_id( hash_type.substr( 0, end ) );
            }
            return zone_type_id( "" );
        }
        static faction_id unhash_fac( const std::string_view hash_type ) {
            size_t start = hash_type.find( type_fac_hash_str ) + type_fac_hash_str.size();
            if( start != std::string::npos ) {
                return faction_id( hash_type.substr( start ) );
            }
            return faction_id( "" );
        }
        std::string get_name() const {
            return name;
        }
        const faction_id &get_faction() const {
            return faction;
        }
        std::string get_type_hash() const {
            return make_type_hash( type, faction );
        }
        const zone_type_id &get_type() const {
            return type;
        }
        bool get_invert() const {
            return invert;
        }
        bool get_enabled() const {
            return enabled;
        }
        bool get_temporarily_disabled() const {
            return temporarily_disabled;
        }

        bool get_is_displayed() const {
            return is_displayed;
        }

        bool get_is_vehicle() const {
            return is_vehicle;
        }
        bool get_is_personal() const {
            return is_personal;
        }
        character_id get_personal_owner() const {
            return personal_owner;
        }
        bool matches_query( const zone_query_context &query ) const;
        std::pair<tripoint_abs_ms, tripoint_abs_ms> query_bounds( const zone_query_context &query ) const;
        std::weak_ptr<const void> get_lifetime_identity() const {
            return lifetime_identity;
        }
        tripoint_abs_ms get_start_point() const {
            if( is_personal ) {
                return cached_shift + personal_start;
            }
            return start;
        }
        tripoint_abs_ms get_end_point() const {
            if( is_personal ) {
                return cached_shift + personal_end;
            }
            return end;
        }
        tripoint_rel_ms get_personal_start_point() const {
            return personal_start;
        }
        tripoint_rel_ms get_personal_end_point() const {
            return personal_end;
        }
        void update_cached_shift( const tripoint_abs_ms &player_loc ) {
            cached_shift = player_loc;
        }
        tripoint_abs_ms get_center_point() const;
        bool has_options() const {
            return options_->has_options();
        }
        const zone_options &options() const {
            return *options_;
        }
        zone_options &options() {
            return *options_;
        }
        // check if the entry is inside
        // if cached is set to true, use the cached location instead of the current player location
        // for personal zones. This is used when checking for a zone DURING an activity which can otherwise
        // cause issues of zones moving around
        bool has_inside( const tripoint_abs_ms &p ) const {
            // if it is personal then the zone is local
            if( is_personal ) {
                return inclusive_cuboid<tripoint_abs_ms>(
                           cached_shift + personal_start, cached_shift + personal_end ).contains( p );
            }
            return inclusive_cuboid<tripoint_abs_ms>( start, end ).contains( p );
        }
        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );
};

class zone_manager
{
        friend class zone_edit_session;
    public:
        using ref_zone_data = std::reference_wrapper<zone_data>;
        using ref_const_zone_data = std::reference_wrapper<const zone_data>;

    private:
        static const int MAX_DISTANCE = MAX_VIEW_DISTANCE;
        uint64_t cache_revision = 0; // NOLINT(cata-serialize)

        struct vehicle_zone_locator {
            safe_reference < vehicle > owner;
            std::weak_ptr < const void > identity;

            bool operator==( const vehicle_zone_locator &rhs ) const {
                vehicle *lhs_owner = owner.get();
                vehicle *rhs_owner = rhs.owner.get();
                return lhs_owner != nullptr && lhs_owner == rhs_owner &&
                       !identity.expired() && !rhs.identity.expired() &&
                       !identity.owner_before( rhs.identity ) &&
                       !rhs.identity.owner_before( identity );
            }
        };

        struct changed_vehicle_zone {
            vehicle_zone_locator locator;
            zone_data original;
        };

        std::vector < zone_data > zones;
        //Containers for Revert functionality for Vehicle Zones
        //Locator for added zone to be removed
        std::vector < vehicle_zone_locator > added_vzones; // NOLINT(cata-serialize)
        //Locator and copy of original data
        std::vector < changed_vehicle_zone > changed_vzones; // NOLINT(cata-serialize)
        //copy of original data to be re-added
        std::vector < zone_data > removed_vzones; // NOLINT(cata-serialize)

        mutable std::map < zone_type_id, zone_type > types; // NOLINT(cata-serialize)
        mutable std::uint64_t types_revision_ = 0; // NOLINT(cata-serialize)
        void ensure_types_synced() const;

        // a count of the number of personal zones the character has
        int num_personal_zones = 0; // NOLINT(cata-serialize)
        // when true, personal zones' cached_shift is not updated by cache_data/cache_avatar_location
        bool personal_shift_frozen = false; // NOLINT(cata-serialize)

        // NOLINTNEXTLINE(cata-serialize)
        std::unordered_map < std::string, std::unordered_set < tripoint_abs_ms>> area_cache;
        // NOLINTNEXTLINE(cata-serialize)
        std::unordered_map < std::string, std::unordered_set < tripoint_abs_ms>> vzone_cache;
        const std::unordered_set < tripoint_abs_ms > &get_point_set( const zone_type_id &type,
                const faction_id &fac = your_fac ) const;
        const std::unordered_set < tripoint_abs_ms > &get_vzone_set( const zone_type_id &type,
                const faction_id &fac = your_fac ) const;
        static bool same_lifetime_identity( const std::weak_ptr < const void > &lhs,
                                            const std::weak_ptr < const void > &rhs );
        static zone_data *find_vehicle_zone( const vehicle_zone_locator &locator );
        static bool erase_vehicle_zone( const vehicle_zone_locator &locator );
        static std::optional < vehicle_zone_locator > make_vehicle_zone_locator( zone_data &zone,
                map *pmap );
        bool rebind_vehicle_zone_locators( const vehicle_zone_locator &locator );

        // compiled zone filters, keyed by filter string. compiling costs far
        // more than running. cleared on a language change, which rebakes
        // translated body part and layer names, and by clear()
        // NOLINTNEXTLINE(cata-serialize)
        mutable std::unordered_map < std::string, std::function < bool( const item & )>> filter_cache;
        mutable int filter_cache_lang_version = INVALID_LANGUAGE_VERSION; // NOLINT(cata-serialize)

        const std::function < bool( const item & ) > &cached_item_filter(
            const std::string &filter ) const;
    public:
        zone_manager();
        ~zone_manager() = default;
        zone_manager( zone_manager && ) = default;
        zone_manager( const zone_manager & ) = default;
        zone_manager &operator=( zone_manager && ) = default;
        zone_manager &operator=( const zone_manager & ) = default;

        void clear();
        uint64_t revision() const {
            return cache_revision;
        }
        void invalidate_zone_queries() {
            ++cache_revision;
        }

        // For addition of regular and vehicle zones
        zone_data *add( const std::string &name, const zone_type_id &type, const faction_id &faction,
                        bool invert, bool enabled,
                        const tripoint_abs_ms &start, const tripoint_abs_ms &end,
                        const shared_ptr_fast < zone_options > &options = nullptr,
                        bool silent = false, map *pmap = nullptr,
                        bool allow_vehicle_binding = true );

        // For addition of personal zones
        zone_data *add( const std::string &name, const zone_type_id &type, const faction_id &faction,
                        bool invert, bool enabled,
                        const tripoint_rel_ms &start, const tripoint_rel_ms &end,
                        const shared_ptr_fast < zone_options > &options = nullptr,
                        character_id owner = character_id() );

        // get first matching zone
        const zone_data *get_zone_at( const tripoint_abs_ms &where, const zone_type_id &type,
                                      const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        // get all matching zones (useful for LOOT_CUSTOM and LOOT_ITEM_GROUP)
        std::vector < zone_data const * > get_zones_at( const tripoint_abs_ms &where,
                const zone_type_id &type,
                const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        zone_data *create_vehicle_loot_zone( vehicle &vehicle, const tripoint_rel_ms &mount_point,
                                             zone_data &new_zone, map *pmap = nullptr );

        bool remove( zone_data &zone, map *pmap = nullptr );

        unsigned int size() const {
            return zones.size();
        }
        const std::map < zone_type_id, zone_type > &get_types() const {
            ensure_types_synced();
            return types;
        }
        void refresh_types();
        std::string get_name_from_type( const zone_type_id &type ) const;
        bool has_type( const zone_type_id &type ) const;
        bool has_defined( const zone_type_id &type, const faction_id &fac = your_fac ) const;
        void cache_data( bool update_avatar = true );
        void reset_disabled();
        void cache_avatar_location();
        void freeze_personal_shift();
        void unfreeze_personal_shift();
        void cache_vzones( map *pmap = nullptr );
        bool has( const zone_type_id &type, const tripoint_abs_ms &where,
                  const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        bool has_terrain( const zone_type_id &type, const tripoint_abs_ms &where,
                          const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        bool has_vehicle( const zone_type_id &type, const tripoint_abs_ms &where,
                          const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        bool has_near( const zone_type_id &type, const tripoint_abs_ms &where,
                       int range = MAX_DISTANCE, const faction_id &fac = your_fac,
                       const zone_query_context *query = nullptr ) const;
        bool has_loot_dest_near( const tripoint_abs_ms &where ) const;
        // `memo` stores per-zone filter results for one query, so a multi-tile
        // zone is only matched against `it` once
        bool custom_loot_has( const tripoint_abs_ms &where, const item *it,
                              const zone_type_id &ztype, const faction_id &fac = your_fac,
                              std::optional < bool > from_vehicle = std::nullopt,
                              std::unordered_map < const zone_data *, bool > *memo = nullptr,
                              const zone_query_context *query = nullptr ) const;
        std::vector < zone_data const * > get_near_zones( const zone_type_id &type,
                const tripoint_abs_ms &where, int range,
                const faction_id &fac = your_fac ) const;
        std::unordered_set < tripoint_abs_ms > get_near(
            const zone_type_id &type, const tripoint_abs_ms &where, int range = MAX_DISTANCE,
            const item *it = nullptr, const faction_id &fac = your_fac,
            const zone_query_context *query = nullptr ) const;
        std::optional < tripoint_abs_ms > get_nearest(
            const zone_type_id &type, const tripoint_abs_ms &where, int range = MAX_DISTANCE,
            const faction_id &fac = your_fac ) const;
        zone_type_id get_near_zone_type_for_item( const item &it, const tripoint_abs_ms &where,
                int range = MAX_DISTANCE, const faction_id &fac = your_fac,
                float base_spoil_multiplier = 1.0f, const zone_query_context *query = nullptr ) const;
        std::vector < zone_data > get_zones( const zone_type_id &type, const tripoint_abs_ms &where,
                                             const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        const zone_data *get_zone_at( const tripoint_abs_ms &where, bool loot_only = false,
                                      const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;
        const zone_data *get_bottom_zone( const tripoint_abs_ms &where,
                                          const faction_id &fac = your_fac ) const;
        std::optional < std::string > query_name( const std::string &default_name = "" ) const;
        std::optional < zone_type_id > query_type( bool personal = false ) const;
        void swap( zone_data &a, zone_data &b );
        void rotate_zones( map &target_map, int turns );
        // list of tripoints of zones that are loot zones only
        std::unordered_set < tripoint_bub_ms > get_point_set_loot(
            const tripoint_abs_ms &where, int radius, const faction_id &fac = your_fac ) const;
        std::unordered_set < tripoint_bub_ms > get_point_set_loot(
            const tripoint_abs_ms &where, int radius, bool npc_search,
            const faction_id &fac = your_fac, const zone_query_context *query = nullptr ) const;

        // 'direct' access to zone_manager::zones, giving direct access was nono
        std::vector < ref_zone_data > get_zones( const faction_id &fac = your_fac );
        std::vector < ref_const_zone_data > get_zones( const faction_id &fac = your_fac ) const;

        bool has_personal_zones() const;
        // Returns true if at least one enabled non-personal zone of the
        // given type and faction contains the point.
        bool has_nonpersonal( const zone_type_id &type, const tripoint_abs_ms &where,
                              const faction_id &fac = your_fac ) const;

        bool save_zones( std::string const &suffix = {} );
        bool save_world_zones( std::string const &suffix = {} );
        void load_zones( std::string const &suffix = {} );
        void load_world_zones( std::string const &suffix = {} );
        bool zone_edited( zone_data &zone );
        void revert_vzones();
        void serialize( JsonOut &json ) const;
        void deserialize( const JsonValue &jv );

        /**
         * Read a zones file and extract only personal zones.
         * Returns them serialized as a JSON string.
         * @param zones_file path to the .zones.json file
         * @param out_count receives the number of personal zones found
         */
        static std::string copy_personal_zones( const cata_path &zones_file, int &out_count );

        /**
         * Read a zones file, replace all personal zones with the ones from
         * the JSON string (produced by copy_personal_zones), preserving
         * non-personal zones.
         * @param zones_file path to the .zones.json file
         * @param personal_zones_json JSON string of personal zones array
         * @returns true on success
         */
        static bool paste_personal_zones( const cata_path &zones_file,
                                          const std::string &personal_zones_json );

        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
    private:
        ccb::sim::WorldBinding world_; // NOLINT(cata-serialize)
};

void mapgen_place_zone( tripoint_abs_ms const &start, tripoint_abs_ms const &end,
                        zone_type_id const &type,
                        faction_id const &fac, std::string const &name,
                        std::string const &filter, map *pmap );
// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/ mapgen_place_zone callers without map*
void mapgen_place_zone( tripoint_abs_ms const &start, tripoint_abs_ms const &end,
                        zone_type_id const &type,
                        faction_id const &fac = your_fac, std::string const &name = {},
                        std::string const &filter = {} );
#endif // CATA_SRC_CLZONES_H

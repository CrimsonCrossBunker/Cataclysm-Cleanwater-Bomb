#pragma once
#ifndef CATA_SRC_IEXAMINE_ACTORS_H
#define CATA_SRC_IEXAMINE_ACTORS_H

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <functional>

#include "domains/map/coords_fwd.h"
#include "domains/iexamine/iexamine.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/systems/translation.h"

class Character;
class item_location;

struct const_dialogue;

struct appliance_conversion_selection {
    tripoint_abs_ms origin;
    tool_activity_target target;
    itype_id appliance;
    std::optional<double> direction;

    void serialize( JsonOut &out ) const;
    void deserialize( const JsonObject &data );
};

class appliance_convert_examine_actor : public iexamine_actor
{
    private:
        std::optional<furn_str_id> furn_set = std::nullopt;
        std::optional<ter_str_id> ter_set = std::nullopt;
        itype_id appliance_item;

    public:
        explicit appliance_convert_examine_actor( const std::string &type = "appliance_convert" )
            : iexamine_actor( type ) {}

        void load( const JsonObject &jo, const std::string & ) override;
        void call( Character &you, const tripoint_bub_ms &examp ) const override;
        void finalize() const override;
        bool try_execute_appliance_conversion( Character &who, map &here,
                const tripoint_bub_ms &tile,
                const appliance_conversion_selection &choice ) const override;
        static bool execute( Character &who, map &here, const appliance_conversion_selection &choice );

        std::unique_ptr<iexamine_actor> clone() const override;
};

class cardreader_examine_actor : public iexamine_actor
{
    private:
        std::vector<flag_id> allowed_flags;
        bool consume = true;
        bool allow_hacking = true;
        bool despawn_monsters = true;

        // Option 1: walk the map, do some stuff
        int radius = 3;
        std::map<ter_str_id, ter_str_id> terrain_changes;
        std::map<furn_str_id, furn_str_id> furn_changes;
        // Option 2: Regenerate entire current overmap tile
        update_mapgen_id mapgen_id;

        std::optional<int> omt_allowed_radius;

        bool map_regen = false;

        bool query = true;
        std::string query_msg;

        std::string success_msg;
        std::string redundant_msg;

        std::optional<item_location> select_card_to_consume(
            ccb::sim::WorldRuntime *rt, const std::vector<item_location> &cards ) const;
        std::vector<item_location> get_cards( Character &you, const tripoint_bub_ms &examp ) const;

    public:
        explicit cardreader_examine_actor( const std::string &type = "cardreader" )
            : iexamine_actor( type ) {}

        void load( const JsonObject &jo, const std::string & ) override;
        void call( Character &you, const tripoint_bub_ms &examp ) const override;
        void finalize() const override;

        std::unique_ptr<iexamine_actor> clone() const override;
};

std::unique_ptr<iexamine_actor> make_lua_examine_actor( std::string target_kind,
        std::string target_id, std::string owner, std::string handler, std::string label = {} );

class eoc_examine_actor : public iexamine_actor
{
    private:
        std::vector<effect_on_condition_id> eocs;
    public:
        explicit eoc_examine_actor( const std::string &type = "effect_on_condition" )
            : iexamine_actor( type ) {}

        void load( const JsonObject &jo, const std::string &src ) override;
        void call( Character &you, const tripoint_bub_ms &examp ) const override;
        void finalize() const override;

        std::unique_ptr<iexamine_actor> clone() const override;
};

class mortar_examine_actor : public iexamine_actor
{
    private:
        std::vector<ammotype> ammo_type;
        int range;
        std::function<bool( const_dialogue const & )> condition;
        bool has_condition = false;
        translation condition_fail_msg;
        dbl_or_var aim_deviation;
        duration_or_var aim_duration;
        duration_or_var flight_time;
        std::vector<effect_on_condition_id> eocs;

    public:
        explicit mortar_examine_actor( const std::string &type = "mortar" ): iexamine_actor( type ) {}

        void load( const JsonObject &jo, const std::string &src ) override;
        void call( Character &you, const tripoint_bub_ms &examp ) const override;
        void finalize() const override;

        std::unique_ptr<iexamine_actor> clone() const override;
};

#endif // CATA_SRC_IEXAMINE_ACTORS_H

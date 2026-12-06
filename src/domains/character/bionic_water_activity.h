#pragma once
#ifndef CATA_SRC_BIONIC_WATER_ACTIVITY_H
#define CATA_SRC_BIONIC_WATER_ACTIVITY_H

#include <optional>

#include "activities/activity_actor.h"
#include "core/item_fwd.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/systems/units.h"

struct unload_liquid_choice;

item_location resolve_bionic_water_source( Character &who, const item_source &source );
std::optional<item_source> query_bionic_water_source( Character &who );
bool run_local_bionic_water( Character &who );

// Water remains on the corpse between choices. The activity owns only source
// identity and the once-per-activation charge, including cancellation refunds.
class bionic_water_activity_actor : public activity_actor
{
    public:
        bionic_water_activity_actor( item_source source, unsigned int uid, units::energy cost );
        const activity_id &get_type() const override;
        void start( player_activity &act, Character &who ) override;
        void do_turn( player_activity &act, Character &who ) override;
        void finish( player_activity &act, Character &who ) override;
        void canceled( player_activity &act, Character &who ) override;
        std::unique_ptr<activity_actor> clone() const override;
        void serialize( JsonOut &out ) const override;
        static std::unique_ptr<activity_actor> deserialize( JsonValue &input );

        bool prepare( Character &who );
        std::optional<item> preview( Character &who ) const;
        int64_t source_uid() const;
        bool apply_choice( Character &who, const unload_liquid_choice &choice,
                           bool allow_consequences );
        bool on_bionic_water_transfer_result( Character &who, bool transferred,
                                              units::energy refund ) override;
        bool prepare_bionic_water_turn( Character &who, std::optional<item> &water_out,
                                        std::int64_t &source_uid_out ) override;
        bool apply_bionic_water_choice( Character &who, const unload_liquid_choice &choice,
                                        bool allow_consequences ) override;
        void handle_host_operation(
            Character &who, map &here, const std::string &operation,
            const JsonObject &request, activity_host_op_context &ctx ) override;
        void write_host_status(
            Character &who, const player_activity &act,
            bool active, bool needs_placement, JsonOut &out ) const override;

    private:
        item_source corpse;
        unsigned int bionic_uid = 0;
        units::energy refundable_power = 0_kJ;
};

#endif // CATA_SRC_BIONIC_WATER_ACTIVITY_H

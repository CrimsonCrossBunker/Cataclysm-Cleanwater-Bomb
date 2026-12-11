#pragma once
#ifndef CATA_SRC_SIM_INSPECT_INSPECTOR_H
#define CATA_SRC_SIM_INSPECT_INSPECTOR_H

#include <optional>
#include <string>

#include "core/arch_layer.h"
#include "protocol/handles.h"
#include "protocol/inspect_schema.h"

namespace ccb::sim
{

struct inspect_apply_result {
    core::status status;
    std::optional<protocol::property_patch> inverse;
};

class inspect_target_iface
{
    public:
        virtual ~inspect_target_iface() = default;

        virtual bool inspect_target( const protocol::world_target &target,
                                     protocol::inspect_snapshot &out_snapshot,
                                     std::string &out_error ) const = 0;

        virtual bool apply_patch( const protocol::world_target &target,
                                  const protocol::property_patch &patch,
                                  protocol::property_value &out_previous_value,
                                  std::string &out_error ) = 0;
};

class inspect_engine
{
    public:
        core::status read_snapshot( const inspect_target_iface &backend,
                                    const protocol::world_target &target,
                                    protocol::inspect_snapshot &out_snapshot ) const;

        inspect_apply_result apply_typed_patch( inspect_target_iface &backend,
                                                const protocol::world_target &target,
                                                const protocol::property_patch &patch ) const;

        inspect_apply_result apply_string_edit( inspect_target_iface &backend,
                                                const protocol::world_target &target,
                                                const std::string &key,
                                                const std::string &value_repr ) const;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_INSPECT_INSPECTOR_H

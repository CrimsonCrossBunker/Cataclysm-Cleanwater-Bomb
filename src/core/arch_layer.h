#pragma once
#ifndef CATA_SRC_CORE_ARCH_LAYER_H
#define CATA_SRC_CORE_ARCH_LAYER_H

#include <cstdint>
#include <string>
#include <utility>

namespace ccb::core
{

enum class status_code : std::uint8_t {
    ok = 0,
    invalid_argument,
    precondition_failed,
    unauthorized,
    not_found,
    unsupported
};

struct status {
    status_code code = status_code::ok;
    std::string message;

    constexpr bool ok() const noexcept {
        return code == status_code::ok;
    }

    static status success() {
        return status{};
    }

    static status failure( const status_code c, std::string msg ) {
        return status{ c, std::move( msg ) };
    }
};

} // namespace ccb::core

#endif // CATA_SRC_CORE_ARCH_LAYER_H

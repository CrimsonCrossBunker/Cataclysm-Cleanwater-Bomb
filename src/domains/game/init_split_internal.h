#pragma once
#ifndef CATA_SRC_INIT_SPLIT_INTERNAL_H
#define CATA_SRC_INIT_SPLIT_INTERNAL_H

#include <cstdint> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export

namespace ccb::internal::init_split
{

void mix_fingerprint_str( std::uint64_t &h1, std::uint64_t &h2, std::string_view tag,
                          std::string_view value );

} // namespace ccb::internal::init_split

#endif // CATA_SRC_INIT_SPLIT_INTERNAL_H

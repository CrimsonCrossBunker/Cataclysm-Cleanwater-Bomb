#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H
#define CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H

#include "domains/systems/coordinates.h" // IWYU pragma: export

namespace ccb::internal::character_split
{

bool is_obstacle( const map &here, tripoint_bub_ms pos );

} // namespace ccb::internal::character_split

#endif // CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H

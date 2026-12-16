#pragma once
#ifndef CATA_SRC_CRAFT_RESERVATION_SEARCH_INTERNAL_H
#define CATA_SRC_CRAFT_RESERVATION_SEARCH_INTERNAL_H

#include <string> // IWYU pragma: export

#include "domains/crafting/craft_reservation_search.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export

namespace ccb::internal::craft_reservation_search_split
{
provider_key provider_identity( const provider_candidate &cand );
bool provider_is_exclusive( const provider_candidate &cand );
std::string exclusion_unit_key( const provider_candidate &cand );
} // namespace ccb::internal::craft_reservation_search_split

#endif // CATA_SRC_CRAFT_RESERVATION_SEARCH_INTERNAL_H

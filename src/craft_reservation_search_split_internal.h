#pragma once

#include <string>

#include "craft_reservation_search.h"
#include "character.h" // IWYU pragma: export

namespace ccb::internal::craft_reservation_search_split
{
provider_key provider_identity( const provider_candidate &cand );
bool provider_is_exclusive( const provider_candidate &cand );
std::string exclusion_unit_key( const provider_candidate &cand );
} // namespace ccb::internal::craft_reservation_search_split

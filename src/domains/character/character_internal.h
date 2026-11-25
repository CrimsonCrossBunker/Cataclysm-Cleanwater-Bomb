#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H
#define CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H

#include "coordinates.h"

namespace ccb::internal::character_split
{

bool is_obstacle( tripoint_bub_ms pos );

} // namespace ccb::internal::character_split

#endif // CATA_SRC_DOMAINS_CHARACTER_CHARACTER_INTERNAL_H

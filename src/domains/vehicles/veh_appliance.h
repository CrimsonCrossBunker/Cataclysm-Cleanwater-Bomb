#pragma once
#ifndef CATA_SRC_VEH_APPLIANCE_H
#define CATA_SRC_VEH_APPLIANCE_H

#include <optional>

#include "domains/systems/coordinates.h"
#include "item.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Character;
class map;

vpart_id vpart_appliance_from_item( const itype_id &item_id );
bool place_appliance( map &here, const tripoint_bub_ms &p, const vpart_id &vpart,
                      const Character &owner, const std::optional<item> &base = std::nullopt,
                      std::optional<units::angle> direction = std::nullopt );

#endif // CATA_SRC_VEH_APPLIANCE_H

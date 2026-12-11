#pragma once
#ifndef CATA_SRC_ITEM_TNAME_SPLIT_INTERNAL_H
#define CATA_SRC_ITEM_TNAME_SPLIT_INTERNAL_H

#include <string> // IWYU pragma: export

#include "item.h" // IWYU pragma: export
#include "domains/items/item_tname.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::item_tname_split
{

inline const ccb::sim::WorldRuntime *tname_world_or_legacy( const item &it )
{
    return it.runtime_state().world;
}

std::string faults( item const &it, unsigned int quantity,
                    tname::segment_bitset const &segments );
std::string faults_suffix( item const &it, unsigned int quantity,
                           tname::segment_bitset const &segments );
std::string dirt_symbol( item const &it, unsigned int quantity,
                         tname::segment_bitset const &segments );
std::string overheat_symbol( item const &it, unsigned int quantity,
                             tname::segment_bitset const &segments );
std::string pre_asterisk( item const &it, unsigned int quantity,
                          tname::segment_bitset const &segments );
std::string durability( item const &it, unsigned int quantity,
                        tname::segment_bitset const &segments );
std::string wheel_diameter( item const &it, unsigned int quantity,
                            tname::segment_bitset const &segments );
std::string burn( item const &it, unsigned int quantity,
                  tname::segment_bitset const &segments );
std::string custom_item_prefix( item const &it, unsigned int quantity,
                                tname::segment_bitset const &segments );
std::string custom_item_suffix( item const &it, unsigned int quantity,
                                tname::segment_bitset const &segments );
std::string label( item const &it, unsigned int quantity,
                   tname::segment_bitset const &segments );
std::string mods( item const &it, unsigned int quantity,
                  tname::segment_bitset const &segments );
std::string craft( item const &it, unsigned int quantity,
                   tname::segment_bitset const &segments );
std::string wbl_mark( item const &it, unsigned int quantity,
                      tname::segment_bitset const &segments );
std::string contents( item const &it, unsigned int quantity,
                      tname::segment_bitset const &segments );
std::string food_traits( item const &it, unsigned int quantity,
                         tname::segment_bitset const &segments );
std::string location_hint( item const &it, unsigned int quantity,
                           tname::segment_bitset const &segments );
std::string location_closest_city( item const &it, unsigned int quantity,
                                   tname::segment_bitset const &segments );
std::string ethereal( item const &it, unsigned int quantity,
                      tname::segment_bitset const &segments );
std::string food_status( item const &it, unsigned int quantity,
                         tname::segment_bitset const &segments );
std::string food_irradiated( item const &it, unsigned int quantity,
                             tname::segment_bitset const &segments );
std::string temperature( item const &it, unsigned int quantity,
                         tname::segment_bitset const &segments );

} // namespace ccb::internal::item_tname_split

#endif // CATA_SRC_ITEM_TNAME_SPLIT_INTERNAL_H

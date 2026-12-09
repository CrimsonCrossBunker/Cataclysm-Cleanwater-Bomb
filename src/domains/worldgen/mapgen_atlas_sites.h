#pragma once
#ifndef CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_ATLAS_SITES_H
#define CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_ATLAS_SITES_H

#include <string_view>

class mapgendata;

namespace ccb::internal::mapgen_split
{

void dress_atlas_site( mapgendata &dat, std::string_view id );
void place_atlas_hvac( mapgendata &dat, std::string_view id );

} // namespace ccb::internal::mapgen_split

#endif // CATA_SRC_DOMAINS_WORLDGEN_MAPGEN_ATLAS_SITES_H

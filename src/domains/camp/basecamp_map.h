#pragma once
#ifndef CATA_SRC_DOMAINS_CAMP_BASECAMP_MAP_H
#define CATA_SRC_DOMAINS_CAMP_BASECAMP_MAP_H

#include <memory>

#include "core/map_fwd.h"
#include "domains/camp/basecamp_types_platform.h" // IWYU pragma: export

class basecamp;

const int work_day_hours = 10;
const int work_day_rest_hours = 8;
const int work_day_idle_hours = 6;

class basecamp_map
{
        friend basecamp;
    private:
        std::unique_ptr<map> map_;
    public:
        basecamp_map() = default;
        ~basecamp_map();
        basecamp_map( const basecamp_map & );
        basecamp_map &operator=( const basecamp_map & );
};

#endif // CATA_SRC_DOMAINS_CAMP_BASECAMP_MAP_H

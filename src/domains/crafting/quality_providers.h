#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_QUALITY_PROVIDERS_H
#define CATA_SRC_DOMAINS_CRAFTING_QUALITY_PROVIDERS_H

#include <set>
#include <string>
#include <vector>

#include "domains/systems/type_id.h"

class Character;
class temp_crafting_inventory;
struct quality_requirement;

struct quality_provider {
    std::string name;
    int level = 0;
    itype_id type;
};

struct quality_provider_list {
    std::set<std::string> intrinsic;
    std::vector<quality_provider> nearby;
    std::vector<quality_provider> others;
};

/**
 * What satisfies `qr`: the crafter's own bionics, mutations and body parts, providers in
 * `inv`, and every other item type with the quality.  `nearby` and `others` are sorted by
 * localized name.
 */
quality_provider_list list_quality_providers( const quality_requirement &qr,
        const temp_crafting_inventory &inv, const Character &crafter );

#endif // CATA_SRC_DOMAINS_CRAFTING_QUALITY_PROVIDERS_H

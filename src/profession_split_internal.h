#pragma once
#ifndef CATA_SRC_PROFESSION_SPLIT_INTERNAL_H
#define CATA_SRC_PROFESSION_SPLIT_INTERNAL_H

#include "item.h" // IWYU pragma: export

namespace profession_detail
{
void reset_item_substitutions();
void check_item_substitutions_consistency();
} // namespace profession_detail

#endif // CATA_SRC_PROFESSION_SPLIT_INTERNAL_H

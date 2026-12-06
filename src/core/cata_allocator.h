#pragma once
#ifndef CATA_SRC_CORE_CATA_ALLOCATOR_H
#define CATA_SRC_CORE_CATA_ALLOCATOR_H

#include "core/cata_allocator_c.h"

namespace cata
{

void init_allocator();
alloc_funcs snmalloc_alloc_funcs();

} // namespace cata

#endif // CATA_SRC_CORE_CATA_ALLOCATOR_H

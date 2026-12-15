#pragma once
#ifndef CATA_SRC_DEBUG_SPLIT_INTERNAL_H
#define CATA_SRC_DEBUG_SPLIT_INTERNAL_H

#include <fstream> // IWYU pragma: export
#include <string> // IWYU pragma: export

namespace ccb::internal::debug_split
{

bool record_or_fold_debugmsg( const char *filename, const char *line, const char *funcname,
                              const std::string &contextual_text );
void refresh_repetition_timer();

} // namespace ccb::internal::debug_split

#endif // CATA_SRC_DEBUG_SPLIT_INTERNAL_H

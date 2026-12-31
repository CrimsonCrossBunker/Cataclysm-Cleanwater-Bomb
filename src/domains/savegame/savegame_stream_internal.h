#pragma once
#ifndef CATA_SRC_SAVEGAME_STREAM_INTERNAL_H
#define CATA_SRC_SAVEGAME_STREAM_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <iosfwd> // IWYU pragma: export
#include <string_view>

namespace savegame_detail
{
size_t chkversion( std::istream &fin );
size_t chkversion_buffer( std::string_view buf );
} // namespace savegame_detail

#endif // CATA_SRC_SAVEGAME_STREAM_INTERNAL_H

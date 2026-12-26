#pragma once
#ifndef CATA_SRC_JSON_OUT_TUPLES_H
#define CATA_SRC_JSON_OUT_TUPLES_H

#include <string_view>
#include <vector>

class JsonOut;

// Compact typed tuple emitters built on top of JsonOut (used by hot savegame loops
// without widening the widely-included json_out.h header).
void json_write_tagged_tripoint_object( JsonOut &jsout, std::string_view key,
                                        int x, int y, int z );
void json_write_tripoint_and_three_ints( JsonOut &jsout, int x, int y, int z,
        int a, int b, int c );
void json_write_tripoint_string_list_pair( JsonOut &jsout, int x, int y, int z,
        const std::vector<std::string_view> &strings );

#endif // CATA_SRC_JSON_OUT_TUPLES_H

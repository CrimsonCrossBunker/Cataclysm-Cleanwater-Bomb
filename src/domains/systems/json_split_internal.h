#pragma once
#ifndef CATA_SRC_JSON_SPLIT_INTERNAL_H
#define CATA_SRC_JSON_SPLIT_INTERNAL_H

#include <iosfwd> // IWYU pragma: export
#include <string> // IWYU pragma: export

namespace json_detail
{
bool get_escaped_or_unicode( std::istream &stream, std::string &s, std::string &err );
} // namespace json_detail

#endif // CATA_SRC_JSON_SPLIT_INTERNAL_H

#pragma once
#ifndef CATA_SRC_CONSTRUCTION_CATEGORY_H
#define CATA_SRC_CONSTRUCTION_CATEGORY_H

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class JsonObject;

namespace cata::lua_platform
{
class content_transaction;
} // namespace cata::lua_platform

struct construction_category {
        void load( const JsonObject &jo, std::string_view src );

        construction_category_id id;
        std::vector<std::pair<construction_category_id, mod_id>> src;
        bool was_loaded = false;

        std::string name() const {
            return _name.translated();
        }
        static size_t count();

    private:
        friend class cata::lua_platform::content_transaction;
        translation _name;
};

namespace construction_categories
{

void load( const JsonObject &jo, const std::string &src );
void reset();
void finalize();

const std::vector<construction_category> &get_all();

} // namespace construction_categories

#endif // CATA_SRC_CONSTRUCTION_CATEGORY_H

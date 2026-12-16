#pragma once
#ifndef CATA_SRC_DOMAINS_CAMP_BASECAMP_ACTION_COMPONENTS_H
#define CATA_SRC_DOMAINS_CAMP_BASECAMP_ACTION_COMPONENTS_H

#include <unordered_set>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/items/item_components.h"

class basecamp;
struct mapgen_arguments;
class recipe;

class basecamp_action_components
{
    public:
        basecamp_action_components( const recipe &making, const mapgen_arguments &, int batch_size,
                                    basecamp & );

        // Returns true iff all necessary components were successfully chosen
        bool choose_components();
        void consume_components();
        item_components &consumed_components() {
            return consumed_components_;
        }
    private:
        const recipe &making_;
        const mapgen_arguments &args_;
        int batch_size_;
        basecamp &base_;
        std::vector<comp_selection<item_comp>> item_selections_;
        std::vector<comp_selection<tool_comp>> tool_selections_;
        item_components consumed_components_;
};

inline bool basecamp::is_valid() const
{
    return !name.empty() && omt_pos != tripoint_abs_omt();
}

inline int basecamp::board_x() const
{
    return bb_pos.x();
}

inline int basecamp::board_y() const
{
    return bb_pos.y();
}

inline tripoint_abs_omt basecamp::camp_omt_pos() const
{
    return omt_pos;
}

inline const std::string &basecamp::camp_name() const
{
    return name;
}

inline tripoint_abs_ms basecamp::get_bb_pos() const
{
    return bb_pos;
}

inline tripoint_abs_ms basecamp::get_bb_pos_abs() const
{
    return bb_pos;
}

inline void basecamp::validate_bb_pos( const tripoint_abs_ms &new_abs_pos )
{
    if( bb_pos.raw() == tripoint::zero ) {
        bb_pos = new_abs_pos;
    }
}

inline void basecamp::set_bb_pos( const tripoint_abs_ms &new_abs_pos )
{
    bb_pos = new_abs_pos;
}

inline const std::unordered_set<tripoint_abs_ms> &basecamp::get_storage_tiles() const
{
    return src_set;
}

inline void basecamp::set_storage_tiles( const std::unordered_set<tripoint_abs_ms> &tiles )
{
    src_set = tiles;
}

inline void basecamp::bind_world( ccb::sim::WorldRuntime *w ) noexcept
{
    world_.bind( w );
}

inline ccb::sim::WorldRuntime *basecamp::world() const noexcept
{
    return world_.get();
}

#endif // CATA_SRC_DOMAINS_CAMP_BASECAMP_ACTION_COMPONENTS_H

#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_EDITMAP_TYPES_H
#define CATA_SRC_DOMAINS_MAP_EDITMAP_TYPES_H

#include <optional>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;

constexpr int SELECTABLE_ACTIONS = 8;

enum editmap_shapetype {
    editmap_point, editmap_rect, editmap_rect_filled, editmap_line, editmap_circle, editmap_shapetype_LAST
};
template<>
struct enum_traits<editmap_shapetype> {
    static constexpr editmap_shapetype last = editmap_shapetype::editmap_shapetype_LAST;
};

enum editmap_action : int {
    EDIT_ITEMS = 0, EDIT_MAPGEN, SELECT_BRUSH, SELECT_TERRAIN, SELECT_FURNITURE, SELECT_TRAP, SELECT_FIELD, SELECT_RADIATION, editmap_action_LAST
};
template<>
struct enum_traits<editmap_action> {
    static constexpr editmap_action last = editmap_action::editmap_action_LAST;
};

enum editmap_mode : int {
    EMM_DRAWING = 0, // default mode; SELECT places brush features
    EMM_SELECTING, // for complex brushes; SELECT places target
    EMM_LAST
};
template<>
struct enum_traits<editmap_mode> {
    static constexpr editmap_mode last = editmap_mode::EMM_LAST;
};

enum omt_mapgen_action : int {
    OMTM_REGENERATE = 0,
    OMTM_ROTATE,
    OMTM_APPLY,
    OMTM_CHANGE_OTER_ID,
    OMTM_TOGGLE_POSTPROCESS
};

/**
 * What are we drawing, in what shape?
 */
struct editmap_brush {
    // the first selected point
    tripoint_bub_ms origin = tripoint_bub_ms::invalid;
    // the second selected point
    tripoint_bub_ms target = tripoint_bub_ms::invalid;

    ter_id selected_terrain;
    furn_id selected_furniture;
    trap_id selected_trap;
    field_type_id selected_field;
    int selected_radiation = 0;

    bool drawing_terrain = false;
    bool drawing_furniture = false;
    bool drawing_trap = false;
    bool drawing_field = false;
    bool drawing_radiation = false;

    int selected_field_intensity = 1;

    editmap_shapetype shape_basic_brush = editmap_shapetype::editmap_point;

    std::vector<tripoint_bub_ms> brush_points; // NOLINT(cata-serialize)

    //terrain, furniture, trap
    template <typename T_t>
    std::optional<int_id<T_t>> select_feature();
    std::optional<field_type_id> select_field();
    int select_radiation() const;

    /*
     * Interactively select, resize, and move the list of target coordinates
     */
    void select_shape();
    /*
     *  Calculate `brush_points` based on origin and target class variables, and shapetype.
     */
    void update_brush_points();

    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &jo );
};

#endif // CATA_SRC_DOMAINS_MAP_EDITMAP_TYPES_H

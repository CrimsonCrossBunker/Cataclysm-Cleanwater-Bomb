#pragma once
#ifndef CATA_SRC_COLOR_GRADING_MASK_H
#define CATA_SRC_COLOR_GRADING_MASK_H

#include <optional>

#include "hsv_color.h"

class JsonObject;
class JsonOut;

struct color_grading_mask {
    std::optional<RGBColor> color;
    float intensity = 1.0f;
    float opacity = 1.0f;

    bool active() const;
    RGBColor apply( const RGBColor &source ) const;
    void deserialize( const JsonObject &jo );
    void serialize( JsonOut &json ) const;
    bool operator==( const color_grading_mask &other ) const;
    bool operator!=( const color_grading_mask &other ) const;
};

// An omitted member inherits; null clears the inherited mask; an object replaces it.
void load_color_grading_mask( const JsonObject &jo,
                              std::optional<color_grading_mask> &mask );
const color_grading_mask &frozen_color_grading_mask();

#endif // CATA_SRC_COLOR_GRADING_MASK_H

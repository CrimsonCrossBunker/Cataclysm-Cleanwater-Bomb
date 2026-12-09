#include "domains/systems/color_grading_mask.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "domains/systems/color.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/json.h"

namespace
{

uint8_t blend_channel( uint8_t from, uint8_t to, float weight )
{
    return static_cast<uint8_t>( std::lround( from + ( to - from ) * weight ) );
}

uint8_t read_rgb_channel( const JsonObject &jo, const JsonArray &rgb, size_t index )
{
    const double value = rgb.get_float( index );
    if( !std::isfinite( value ) || value < 0.0 || value > 255.0 || std::floor( value ) != value ) {
        jo.throw_error_at( "color", "RGB channels must be integers from 0 to 255" );
    }
    return static_cast<uint8_t>( value );
}

float read_unit_fraction( const JsonObject &jo, std::string_view name )
{
    const double value = jo.get_float( name, 1.0 );
    if( !std::isfinite( value ) || value < 0.0 || value > 1.0 ) {
        jo.throw_error_at( name, "expected a finite number between 0 and 1" );
    }
    return static_cast<float>( value );
}

} // namespace

bool color_grading_mask::active() const
{
    return ( color && intensity > 0.0f ) || opacity < 1.0f;
}

std::optional<RGBColor> color_grading_mask::parse_color( const std::string &value )
{
    if( value.empty() || value.front() == '!' ||
        get_all_colors().name_to_id( value, report_color_error::no ) != def_c_unset ) {
        return std::nullopt;
    }
    if( value.front() == '#' ) {
        const size_t len = value.size();
        const bool valid_len = len == 4 || len == 5 || len == 7 || len == 9;
        if( !valid_len || !std::all_of( value.begin() + 1, value.end(), []( unsigned char ch ) {
        return std::isxdigit( ch ) != 0;
        } ) ) {
            return std::nullopt;
        }
    }
    const std::optional<RGBColor> parsed = RGBColor::try_parse( value );
    return parsed && parsed->a == 255 ? parsed : std::nullopt;
}

RGBColor color_grading_mask::apply( const RGBColor &source ) const
{
    RGBColor result = source;
    if( color && intensity > 0.0f ) {
        const RGBColor tinted = tint_blend( source, *color );
        result.r = blend_channel( source.r, tinted.r, intensity );
        result.g = blend_channel( source.g, tinted.g, intensity );
        result.b = blend_channel( source.b, tinted.b, intensity );
    }
    result.a = static_cast<uint8_t>( std::lround( source.a * opacity ) );
    return result;
}

void color_grading_mask::deserialize( const JsonObject &jo )
{
    for( const JsonMember member : jo ) {
        if( member.name() != "color" && member.name() != "intensity" && member.name() != "opacity" ) {
            jo.throw_error_at( member.name(), "unknown color grading mask member" );
        }
    }
    color.reset();
    if( jo.has_member( "color" ) ) {
        if( jo.has_string( "color" ) ) {
            color = parse_color( jo.get_string( "color" ) );
            if( !color ) {
                jo.throw_error_at( "color", "expected an opaque RGB color; use opacity for transparency" );
            }
        } else {
            const JsonArray rgb = jo.get_array( "color" );
            if( rgb.size() != 3 ) {
                jo.throw_error_at( "color", "expected three RGB channels" );
            }
            color = RGBColor{
                read_rgb_channel( jo, rgb, 0 ),
                read_rgb_channel( jo, rgb, 1 ),
                read_rgb_channel( jo, rgb, 2 ),
                255
            };
        }
    }
    intensity = read_unit_fraction( jo, "intensity" );
    opacity = read_unit_fraction( jo, "opacity" );
}

void color_grading_mask::serialize( JsonOut &json ) const
{
    json.start_object();
    if( color ) {
        json.member( "color", color->to_hex() );
    }
    if( intensity != 1.0f ) {
        json.member( "intensity", intensity );
    }
    if( opacity != 1.0f ) {
        json.member( "opacity", opacity );
    }
    json.end_object();
}

bool color_grading_mask::operator==( const color_grading_mask &other ) const
{
    return color == other.color && intensity == other.intensity && opacity == other.opacity;
}

bool color_grading_mask::operator!=( const color_grading_mask &other ) const
{
    return !( *this == other );
}

void load_color_grading_mask( const JsonObject &jo,
                              std::optional<color_grading_mask> &mask )
{
    if( !jo.has_member( "color_grading_mask" ) ) {
        return;
    }
    if( jo.has_null( "color_grading_mask" ) ) {
        jo.get_member( "color_grading_mask" );
        mask.reset();
    } else {
        color_grading_mask value;
        value.deserialize( jo.get_object( "color_grading_mask" ) );
        mask = value;
    }
}

const color_grading_mask &frozen_color_grading_mask()
{
    static const color_grading_mask mask{ RGBColor{ 100, 160, 235, 255 }, 0.35f, 1.0f };
    return mask;
}

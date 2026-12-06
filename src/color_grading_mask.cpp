#include "color_grading_mask.h"

#include <cmath>
#include <cstdint>
#include <string>

#include "json.h"

bool color_grading_mask::active() const
{
    return ( color && intensity > 0.0f ) || opacity < 1.0f;
}

RGBColor color_grading_mask::apply( const RGBColor &source ) const
{
    RGBColor result = source;
    if( color && intensity > 0.0f ) {
        const RGBColor tinted = tint_blend( source, *color );
        const auto blend = [this]( uint8_t from, uint8_t to ) {
            return static_cast<uint8_t>( std::lround( from + ( to - from ) * intensity ) );
        };
        result.r = blend( source.r, tinted.r );
        result.g = blend( source.g, tinted.g );
        result.b = blend( source.b, tinted.b );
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
        RGBColor parsed;
        parsed.deserialize( jo.get_member( "color" ) );
        if( parsed.a != 255 ) {
            jo.throw_error_at( "color", "use opacity instead of a color alpha channel" );
        }
        color = parsed;
    }
    const auto read_fraction = [&jo]( const std::string &name ) {
        const double value = jo.get_float( name, 1.0 );
        if( !std::isfinite( value ) || value < 0.0 || value > 1.0 ) {
            jo.throw_error_at( name, "expected a finite number between 0 and 1" );
        }
        return static_cast<float>( value );
    };
    intensity = read_fraction( "intensity" );
    opacity = read_fraction( "opacity" );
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

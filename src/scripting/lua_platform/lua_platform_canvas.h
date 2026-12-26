#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_CANVAS_H
#define CATA_SRC_LUA_PLATFORM_CANVAS_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace cata::lua_platform
{

enum class canvas_key : std::uint8_t {
    w = 0,
    a,
    s,
    d,
    up,
    down,
    left,
    right,
    space,
    enter,
    escape,
    tab,
    shift,
    ctrl,
    e,
    r,
    q,
    f,
    key_1,
    key_2,
    key_3,
    key_4,
    key_5,
    key_6,
    key_7,
    key_8,
    key_9,
    count
};

constexpr std::uint64_t canvas_key_bit( const canvas_key key ) noexcept
{
    return std::uint64_t{ 1 } << static_cast<std::uint8_t>( key );
}

std::optional<canvas_key> parse_canvas_key( std::string_view key ) noexcept;

struct canvas_input_state {
    std::uint64_t keys_down = 0;
    std::uint64_t keys_pressed = 0;
    float mouse_x = 0.0F;
    float mouse_y = 0.0F;
    bool mouse_inside = false;
    bool mouse_left_down = false;
    bool mouse_left_pressed = false;
    bool mouse_right_down = false;
    bool mouse_right_pressed = false;
};

struct canvas_mouse_state {
    float x = 0.0F;
    float y = 0.0F;
    bool inside = false;
    bool left_down = false;
    bool left_pressed = false;
    bool right_down = false;
    bool right_pressed = false;
};

/** A single canvas frame, invalidated when its Lua callback returns. */
class platform_canvas_context
{
    public:
        platform_canvas_context( int width, int height, std::int64_t elapsed_ms,
                                 std::int64_t delta_ms, float origin_x = 0.0F,
                                 float origin_y = 0.0F, float scale = 1.0F,
                                 const canvas_input_state &input = {} );

        void invalidate();
        int width() const;
        int height() const;
        std::int64_t elapsed_ms() const;
        std::int64_t delta_ms() const;
        bool is_open() const;
        void close();

        bool key_down( std::string_view key ) const;
        bool key_pressed( std::string_view key ) const;
        canvas_mouse_state mouse() const;

        void rect( float x, float y, float w, float h,
                   float r, float g, float b, float a );
        void text( float x, float y, const std::string &value,
                   float r, float g, float b, float a );
        bool sprite( const std::string &id, float x, float y, float w, float h );
        bool button( const std::string &id, const std::string &label,
                     float x, float y, float w, float h, bool request_focus );

    private:
        void require_active() const;
        void operation( float x, float y, float w, float h );

        int width_;
        int height_;
        std::int64_t elapsed_ms_;
        std::int64_t delta_ms_;
        float origin_x_;
        float origin_y_;
        float scale_;
        canvas_input_state input_;
        std::size_t operations_ = 0;
        bool active_ = true;
        bool open_ = true;
};

} // namespace cata::lua_platform

#endif // CATA_SRC_LUA_PLATFORM_CANVAS_H

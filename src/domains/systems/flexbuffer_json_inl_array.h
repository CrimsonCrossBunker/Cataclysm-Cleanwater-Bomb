#pragma once
#ifndef CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H
#define CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H

// IWYU pragma: private, include "flexbuffer_json.h"

inline const std::shared_ptr<const parsed_flexbuffer> &JsonArray::empty_array_()
{
    static const std::shared_ptr<const parsed_flexbuffer> empty_array =
        flexbuffer_cache::parse_buffer( "[]" );
    return empty_array;
}

inline JsonArray::JsonArray()
    : JsonWithPath( empty_array_(), flexbuffer_root_from_storage( empty_array_()->get_storage() ), {} )
{
    init( json_ );
}

inline JsonArray::JsonArray(
    std::shared_ptr<const parsed_flexbuffer> root,
    flexbuffer json,
    JsonPath &&path,
    ccb::sim::WorldRuntime *world )
    : JsonWithPath( std::move( root ), json, std::move( path ), world )
{
    init( json_ );
}

inline JsonArray::JsonArray( const JsonArray &rhs ) : JsonWithPath( rhs )
{
    init( json_ );
}

inline JsonArray &JsonArray::operator=( const JsonArray &rhs )
{
    JsonWithPath::operator=( rhs );
    init( json_ );
    return *this;
}

inline JsonArray::JsonArray( JsonArray &&rhs ) noexcept
    : JsonWithPath( std::move( static_cast<JsonWithPath &>( rhs ) ) )
{
    init( json_, &rhs.visited_fields_bitset_ );
    rhs.visited_fields_bitset_.set_all();
}

inline JsonArray &JsonArray::operator=( JsonArray &&rhs ) noexcept
{
    JsonWithPath::operator=( std::move( static_cast<JsonWithPath &>( rhs ) ) );
    init( json_, &rhs.visited_fields_bitset_ );
    rhs.visited_fields_bitset_.set_all();
    return *this;
}

inline void JsonArray::init( const flexbuffer &json,
                             tiny_bitset *moved_visited_fields ) noexcept
{
    if( json.IsFixedTypedVector() ) {
        kind_ = vec_kind::fixed;
        size_ = json.AsFixedTypedVector().size();
    } else if( json.IsTypedVector() ) {
        kind_ = vec_kind::typed;
        size_ = json.AsTypedVector().size();
    } else {
        kind_ = vec_kind::untyped;
        vec_ = json.AsVector();
        size_ = vec_.size();
    }
    if( moved_visited_fields ) {
        using namespace std;
        swap( visited_fields_bitset_, *moved_visited_fields );
    } else {
        visited_fields_bitset_.resize( size_ );
    }
}

inline flexbuffers::Reference JsonArray::elem_ref( size_t idx ) const
{
    if( idx < size_ ) {
        mark_visited( idx );
        if( kind_ == vec_kind::untyped ) {
            return vec_[ idx ];
        }
        if( kind_ == vec_kind::typed ) {
            return json_.AsTypedVector()[ idx ];
        }
        return json_.AsFixedTypedVector()[ idx ];
    }
    throw_error( std::to_string( idx ) + " index is out of bounds." );
}

// array ~> vector, deque, list
template < typename T, std::enable_if_t <
               !std::is_same_v<void, typename T::value_type> > * >
auto JsonArray::read( T &v, bool throw_on_error ) const -> decltype( v.front(), true )
{
    try {
        v.clear();
        for( JsonValue value : *this ) {
            typename T::value_type element;
            if( value.read( element, throw_on_error ) ) {
                v.emplace_back( std::move( element ) );
            }
        }
    } catch( const JsonError & ) {
        if( throw_on_error ) {
            throw;
        }
        return false;
    }

    return true;
}

inline JsonValue JsonArray::operator[]( size_t idx ) const
{
    return JsonValue{ root_, elem_ref( idx ), &path_, idx, world_ };
}

inline std::string_view JsonArray::get_string_view( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsString() ) {
        const flexbuffers::String s = r.AsString();
        return std::string_view( s.c_str(), s.size() );
    }
    return ( *this )[ idx ].get_string_view();
}

inline std::string JsonArray::get_string( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsString() ) {
        return r.AsString().str();
    }
    return ( *this )[ idx ];
}

inline int JsonArray::get_int( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsIntOrUint() ) {
        return static_cast<int>( r.AsInt64() );
    }
    return ( *this )[ idx ];
}

inline double JsonArray::get_float( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsNumeric() ) {
        return r.AsDouble();
    }
    return ( *this )[ idx ];
}

inline JsonArray JsonArray::get_array( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsAnyVector() && !r.IsMap() ) {
        return JsonArray( root_, r, path_ + idx, world_ );
    }
    return ( *this )[ idx ];
}

inline JsonObject JsonArray::get_object( size_t idx ) const
{
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsMap() ) {
        return JsonObject( root_, r, path_ + idx, world_ );
    }
    return ( *this )[ idx ];
}

inline bool JsonArray::has_string( size_t idx ) const
{
    return idx < size_ && elem_ref( idx ).IsString();
}

inline bool JsonArray::has_bool( size_t idx ) const
{
    return idx < size_ && elem_ref( idx ).IsBool();
}

inline bool JsonArray::has_int( size_t idx ) const
{
    return idx < size_ && elem_ref( idx ).IsIntOrUint();
}

inline bool JsonArray::has_float( size_t idx ) const
{
    return idx < size_ && elem_ref( idx ).IsNumeric();
}

inline bool JsonArray::has_array( size_t idx ) const
{
    if( idx >= size_ ) {
        return false;
    }
    const flexbuffers::Reference r = elem_ref( idx );
    return r.IsVector() && !r.IsMap();
}

inline bool JsonArray::has_object( size_t idx ) const
{
    return idx < size_ && elem_ref( idx ).IsMap();
}

inline bool JsonArray::test_string() const
{
    return has_string( next_ );
}
inline std::string JsonArray::next_string()
{
    return get_string( next_++ );
}
inline std::string_view JsonArray::next_string_view()
{
    return get_string_view( next_++ );
}

inline bool JsonArray::test_bool() const
{
    return has_bool( next_ );
}
inline bool JsonArray::next_bool()
{
    const size_t idx = next_++;
    const flexbuffers::Reference r = elem_ref( idx );
    if( r.IsBool() ) {
        return r.AsBool();
    }
    return ( *this )[ idx ];
}

inline bool JsonArray::test_int() const
{
    return has_int( next_ );
}
inline int JsonArray::next_int()
{
    return get_int( next_++ );
}

inline bool JsonArray::test_float() const
{
    return has_float( next_ );
}
inline double JsonArray::next_float()
{
    return get_float( next_++ );
}

inline bool JsonArray::test_array() const
{
    return has_array( next_ );
}
inline JsonArray JsonArray::next_array()
{
    return get_array( next_++ );
}

inline bool JsonArray::test_object() const
{
    return has_object( next_ );
}
inline JsonObject JsonArray::next_object()
{
    return get_object( next_++ );
}

inline JsonValue JsonArray::next_value()
{
    return get_next();
}

inline bool JsonArray::next_terrain_rle( std::string_view &out_ter, int &out_count )
{
    if( next_ >= size_ ) {
        return false;
    }
    const flexbuffers::Reference r = elem_ref( next_ );
    if( r.IsString() ) {
        const flexbuffers::String s = r.AsString();
        out_ter = std::string_view( s.c_str(), s.size() );
        out_count = 1;
        ++next_;
        return true;
    }
    if( r.IsVector() && !r.IsMap() ) {
        const flexbuffers::Vector v = r.AsVector();
        if( v.size() == 2 ) {
            const flexbuffers::Reference r0 = v[0];
            const flexbuffers::Reference r1 = v[1];
            if( r0.IsString() && r1.IsIntOrUint() ) {
                const flexbuffers::String s = r0.AsString();
                out_ter = std::string_view( s.c_str(), s.size() );
                out_count = static_cast<int>( r1.AsInt64() );
                if( out_count >= 1 ) {
                    ++next_;
                    return true;
                }
            }
        }
    }
    return false;
}

inline bool JsonArray::next_xy_string( int &out_x, int &out_y, std::string_view &out_str )
{
    if( next_ >= size_ ) {
        return false;
    }
    const flexbuffers::Reference r = elem_ref( next_ );
    if( r.IsVector() && !r.IsMap() ) {
        const flexbuffers::Vector v = r.AsVector();
        if( v.size() == 3 ) {
            const flexbuffers::Reference r0 = v[0];
            const flexbuffers::Reference r1 = v[1];
            const flexbuffers::Reference r2 = v[2];
            if( r0.IsIntOrUint() && r1.IsIntOrUint() && r2.IsString() ) {
                out_x = static_cast<int>( r0.AsInt64() );
                out_y = static_cast<int>( r1.AsInt64() );
                const flexbuffers::String s = r2.AsString();
                out_str = std::string_view( s.c_str(), s.size() );
                ++next_;
                return true;
            }
        }
    }
    return false;
}

template<typename E, typename>
E JsonArray::next_enum_value()
{
    try {
        return io::string_to_enum<E>( next_string() );
    } catch( const io::InvalidEnumString & ) {
        --path_.last();
        throw_error( "invalid enumeration value" );
    }
}

template <typename T> bool JsonArray::read_next( T &t, bool throw_on_error )
{
    return read( next_++, t, throw_on_error );
}

template <typename T> bool JsonArray::read( size_t idx, T &t, bool throw_on_error ) const
{
    if constexpr( std::is_same_v<T, int> ) {
        if( idx < size_ ) {
            const flexbuffers::Reference r = elem_ref( idx );
            if( r.IsIntOrUint() ) {
                t = static_cast<int>( r.AsInt64() );
                return true;
            }
        }
    } else if constexpr( std::is_same_v<T, bool> ) {
        if( idx < size_ ) {
            const flexbuffers::Reference r = elem_ref( idx );
            if( r.IsBool() ) {
                t = r.AsBool();
                return true;
            }
        }
    } else if constexpr( std::is_same_v<T, std::string> ) {
        if( idx < size_ ) {
            const flexbuffers::Reference r = elem_ref( idx );
            if( r.IsString() ) {
                const flexbuffers::String s = r.AsString();
                t.assign( s.c_str(), s.size() );
                return true;
            }
        }
    }
    return ( *this )[ idx ].read( t, throw_on_error );
}

[[noreturn]] inline void JsonArray::string_error( size_t idx, int offset,
        const std::string &message ) const
{
    ( *this )[ idx ].string_error( path_, offset, message );
}

template <typename T, typename Res>
Res JsonArray::get_tags( const size_t idx ) const
{
    Res res;
    JsonValue jv = ( *this )[ idx ];
    if( jv.test_string() ) {
        res.insert( T( jv.get_string() ) );
        return res;
    }
    for( const std::string line : jv.get_array() ) {
        res.insert( T( line ) );
    }
    return res;
}

inline JsonValue JsonArray::get_next()
{
    return ( *this )[ next_++ ];
}

#endif // CATA_SRC_FLEXBUFFER_JSON_INL_ARRAY_H

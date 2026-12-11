#pragma once
#ifndef CATA_SRC_JSON_H
#define CATA_SRC_JSON_H

#include "domains/systems/json_hdr_core.h" // IWYU pragma: export
#include "domains/systems/json_hdr_in.h" // IWYU pragma: export
#include "domains/systems/json_hdr_out.h" // IWYU pragma: export
#include "domains/systems/json_hdr_containers.h" // IWYU pragma: export

// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator std::string() const
{
    return seek().get_string();
}
// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator int() const
{
    return seek().get_int();
}
// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator bool() const
{
    return seek().get_bool();
}
// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator double() const
{
    return seek().get_float();
}
// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator TextJsonObject() const
{
    return seek().get_object();
}
// NOLINTNEXTLINE(google-explicit-constructor)
inline TextJsonValue::operator TextJsonArray() const
{
    return seek().get_array();
}
template<typename T>
inline bool TextJsonValue::read( T &t, bool throw_on_error ) const
{
    return seek().read( t, throw_on_error );
}

inline bool TextJsonValue::test_string() const
{
    return seek().test_string();
}
inline bool TextJsonValue::test_int() const
{
    return seek().test_int();
}
inline bool TextJsonValue::test_bool() const
{
    return seek().test_bool();
}
inline bool TextJsonValue::test_float() const
{
    return seek().test_float();
}
inline bool TextJsonValue::test_object() const
{
    return seek().test_object();
}
inline bool TextJsonValue::test_array() const
{
    return seek().test_array();
}
inline bool TextJsonValue::test_null() const
{
    return seek().test_null();
}

inline std::string TextJsonValue::get_string() const
{
    return seek().get_string();
}
inline int TextJsonValue::get_int() const
{
    return seek().get_int();
}
inline bool TextJsonValue::get_bool() const
{
    return seek().get_bool();
}
inline double TextJsonValue::get_float() const
{
    return seek().get_float();
}
inline TextJsonObject TextJsonValue::get_object() const
{
    return seek().get_object();
}
inline TextJsonArray TextJsonValue::get_array() const
{
    return seek().get_array();
}
inline void TextJsonValue::get_null() const
{
    seek().skip_null();
}

class TextJsonArray::const_iterator
{
    private:
        TextJsonArray array_;
        size_t index_;

    public:
        const_iterator( const TextJsonArray &array, size_t index ) : array_( array ), index_( index ) { }

        const_iterator &operator++() {
            index_++;
            return *this;
        }
        TextJsonValue operator*() const {
            array_.verify_index( index_ );
            return TextJsonValue( *array_.jsin, array_.positions[index_] );
        }

        friend bool operator==( const const_iterator &lhs, const const_iterator &rhs ) {
            return lhs.index_ == rhs.index_;
        }
        friend bool operator!=( const const_iterator &lhs, const const_iterator &rhs ) {
            return !operator==( lhs, rhs );
        }
};

inline TextJsonArray::const_iterator TextJsonArray::begin() const
{
    return const_iterator( *this, 0 );
}

inline TextJsonArray::const_iterator TextJsonArray::end() const
{
    return const_iterator( *this, size() );
}
/**
 * Represents a member of a @ref TextJsonObject. This is returned when one iterates over
 * a TextJsonObject.
 * It *is* @ref TextJsonValue, which is the value of the member, which allows one to write:
<code>
for( const TextJsonMember &member : some_json_object )
    TextJsonArray array = member.get_array();
}
</code>
 */
class TextJsonMember : public TextJsonValue
{
    private:
        const std::string &name_;

    public:
        TextJsonMember( const std::string &name, const TextJsonValue &value ) : TextJsonValue( value ),
            name_( name ) { }

        const std::string &name() const {
            return name_;
        }
        /**
         * @returns Whether this member is considered a comment.
         * Comments should generally be ignored by game, but they should be kept
         * when this class is used within a generic JSON tool.
         */
        bool is_comment() const {
            return name_ == "//";
        }
};

class TextJsonObject::const_iterator
{
    private:
        const TextJsonObject &object_;
        decltype( TextJsonObject::positions )::const_iterator iter_;

    public:
        const_iterator( const TextJsonObject &object, const decltype( iter_ ) &iter ) : object_( object ),
            iter_( iter ) { }

        const_iterator &operator++() {
            iter_++;
            return *this;
        }
        TextJsonMember operator*() const {
            object_.mark_visited( iter_->first );
            return TextJsonMember( iter_->first, TextJsonValue( *object_.jsin, iter_->second ) );
        }

        friend bool operator==( const const_iterator &lhs, const const_iterator &rhs ) {
            return lhs.iter_ == rhs.iter_;
        }
        friend bool operator!=( const const_iterator &lhs, const const_iterator &rhs ) {
            return !operator==( lhs, rhs );
        }
};

inline TextJsonObject::const_iterator TextJsonObject::begin() const
{
    return const_iterator( *this, positions.begin() );
}

inline TextJsonObject::const_iterator TextJsonObject::end() const
{
    return const_iterator( *this, positions.end() );
}

template <typename T, typename Res>
Res TextJsonArray::get_tags( const size_t index ) const
{
    Res res;

    verify_index( index );
    jsin->seek( positions[ index ] );

    // allow single string as tag
    if( jsin->test_string() ) {
        res.insert( T( jsin->get_string() ) );
        return res;
    }

    for( const std::string line : jsin->get_array() ) {
        if( !res.insert( T( line ) ).second ) {
            jsin->error( "duplicate item in set defined by json array" );
        }
    }

    return res;
}

template <typename T, typename Res>
Res TextJsonObject::get_tags( const std::string_view name ) const
{
    Res res;
    int pos = verify_position( name, false );
    if( !pos ) {
        return res;
    }
    mark_visited( name );
    jsin->seek( pos );

    // allow single string as tag
    if( jsin->test_string() ) {
        res.insert( T( jsin->get_string() ) );
        return res;
    }

    // otherwise assume it's an array and error if it isn't.
    for( const std::string line : jsin->get_array() ) {
        if( !res.insert( T( line ) ).second ) {
            jsin->error( "duplicate item in set defined by json array" );
        }
    }

    return res;
}

/**
 * Get an array member from json with name name.  For each element of that
 * array (which should be a string) add it to the given set.
 */
void add_array_to_set( std::set<std::string> &, const TextJsonObject &json,
                       std::string_view name );

std::ostream &operator<<( std::ostream &stream, const JsonError &err );

template<typename T>
void serialize( const std::optional<T> &obj, JsonOut &jsout )
{
    if( obj ) {
        jsout.write( *obj );
    } else {
        jsout.write_null();
    }
}

template<typename T>
void deserialize( std::optional<T> &obj, const TextJsonValue &jsin )
{
    if( jsin.test_null() ) {
        obj.reset();
        // Temporary to manage internal mutable state correctly.
        jsin.get_null();
    } else {
        obj.emplace();
        jsin.read( *obj, true );
    }
}

#include "domains/systems/flexbuffer_json.h"

#endif // CATA_SRC_JSON_H

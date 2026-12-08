#pragma once
#ifndef CATA_SRC_JSON_HDR_CONTAINERS_H
#define CATA_SRC_JSON_HDR_CONTAINERS_H

#include "domains/systems/json_hdr_in.h" // IWYU pragma: export

/* TextJsonObject
 * ==========
 *
 * The TextJsonObject class provides easy access to incoming JSON object data.
 *
 * TextJsonObject maps member names to the byte offset of the paired value,
 * given an underlying TextJsonIn stream.
 *
 * It provides data by seeking the stream to the relevant position,
 * and calling the correct TextJsonIn method to read the value from the stream.
 *
 *
 * General Usage
 * -------------
 *
 *     TextJsonObject jo(jsin);
 *     std::string id = jo.get_string("id");
 *     std::string name = _(jo.get_string("name"));
 *     std::string description = _(jo.get_string("description"));
 *     int points = jo.get_int("points", 0);
 *     std::set<std::string> tags = jo.get_tags("flags");
 *     my_object_type myobject(id, name, description, points, tags);
 *
 * Here the "id", "name" and "description" members are required.
 * TextJsonObject will throw a JsonError if they are not found,
 * identifying the problem and the current position in the input stream.
 *
 * Note that "name" and "description" are passed to gettext for translating.
 * Any members with string information that is displayed directly to the user
 * will need similar treatment, and may also need to be explicitly handled
 * in lang/extract_json_strings.py to be translatable.
 *
 * The "points" member here is not required.
 * If it is not found in the incoming JSON object,
 * it will be initialized with the default value given as the second parameter,
 * in this case, 0.
 *
 * get_tags() always returns an empty set if the member is not found,
 * and so does not require a default value to be specified.
 *
 *
 * Member Testing and Automatic Deserialization
 * --------------------------------------------
 *
 * JsonObjects can test for member type with has_int(name) etc.,
 * and for member existence with has_member(name).
 *
 * They can also read directly into compatible data structures,
 * including sets, vectors, maps, and any class with a compatible
 * deserialize() routine.
 *
 * read() returns true on success, false on failure.
 *
 *     TextJsonObject jo(jsin);
 *     std::vector<std::string> messages;
 *     if (!jo.read("messages", messages)) {
 *         DebugLog() << "No messages.";
 *     }
 *
 *
 * Automatic error checking
 * ------------------------
 *
 * By default, when a TextJsonObject is destroyed (or when you call finish) it will
 * check to see whether every member of the object was referenced in some way
 * (even simply checking for the existence of the member is sufficient).
 *
 * If not all the members were referenced, then an error will be written to the
 * log (which in particular will cause the tests to fail).
 *
 * If you don't want this behavior, then call allow_omitted_members() before
 * the TextJsonObject is destroyed.  Calling str() also suppresses it (on the basis
 * that you may be intending to re-parse that string later).
 */
class TextJsonObject
{
    private:
        std::map<std::string, int, std::less<>> positions;
        int start;
        int end_;
        bool final_separator;
#ifndef CATA_IN_TOOL
        mutable std::set<std::string> visited_members;
        mutable bool report_unvisited_members = true;
        mutable bool reported_unvisited_members = false;
#endif
        void mark_visited( std::string_view name ) const;
        void report_unvisited() const;

        TextJsonIn *jsin;
        int verify_position( std::string_view name,
                             bool throw_exception = true ) const;

    public:
        explicit TextJsonObject( TextJsonIn &jsin );
        TextJsonObject() :
            start( 0 ), end_( 0 ), final_separator( false ), jsin( nullptr ) {}
        TextJsonObject( const TextJsonObject & ) = default;
        TextJsonObject( TextJsonObject && ) = default;
        TextJsonObject &operator=( const TextJsonObject & ) = default;
        TextJsonObject &operator=( TextJsonObject && ) = default;
        ~TextJsonObject() {
            finish();
        }

        class const_iterator;

        friend const_iterator;

        const_iterator begin() const;
        const_iterator end() const;

        void finish(); // moves the stream to the end of the object
        size_t size() const;
        bool empty() const;

        void allow_omitted_members() const;
        // If we're making a copy of the TextJsonObject (because it is required) to pass to a function,
        // use this to count the members visited on that one as visited on this one
        // See item::deserialize for a use case
        void copy_visited_members( const TextJsonObject &rhs ) const;
        bool has_member( const std::string &name ) const; // true iff named member exists
        std::string str() const; // copy object json as string
        [[noreturn]] void throw_error( const std::string &err ) const;
        [[noreturn]] void throw_error_at( std::string_view name, const std::string &err ) const;
        // seek to a value and return a pointer to the TextJsonIn (member must exist)
        TextJsonIn *get_raw( std::string_view name ) const;
        TextJsonValue get_member( std::string_view name ) const;
        json_source_location get_source_location() const;

        // values by name
        // variants with no fallback throw an error if the name is not found.
        // variants with a fallback return the fallback value in stead.
        bool get_bool( std::string_view name ) const;
        bool get_bool( std::string_view name, bool fallback ) const;
        int get_int( std::string_view name ) const;
        int get_int( std::string_view name, int fallback ) const;
        double get_float( std::string_view name ) const;
        double get_float( std::string_view name, double fallback ) const;
        std::string get_string( std::string_view name ) const;
        std::string get_string( std::string_view name, const std::string &fallback ) const;

        template<typename E, typename = std::enable_if_t<std::is_enum_v<E>>>
        E get_enum_value( const std::string &name, const E fallback ) const {
            if( !has_member( name ) ) {
                return fallback;
            }
            mark_visited( name );
            jsin->seek( verify_position( name ) );
            return jsin->get_enum_value<E>();
        }
        template<typename E, typename = std::enable_if_t<std::is_enum_v<E>>>
        E get_enum_value( const std::string_view name ) const {
            mark_visited( name );
            jsin->seek( verify_position( name ) );
            return jsin->get_enum_value<E>();
        }

        // containers by name
        // get_array returns empty array if the member is not found
        TextJsonArray get_array( std::string_view name ) const;
        std::vector<int> get_int_array( std::string_view name ) const;
        std::vector<std::string> get_string_array( std::string_view name ) const;
        // returns a single element array if the sype is string instead of array
        std::vector<std::string> get_as_string_array( std::string_view name ) const;
        // get_object returns empty object if not found
        TextJsonObject get_object( std::string_view name ) const;

        // get_tags returns empty set if none found
        template<typename T = std::string, typename Res = std::set<T>>
        Res get_tags( std::string_view name ) const;

        // TODO: some sort of get_map(), maybe

        // type checking
        bool has_null( std::string_view name ) const;
        bool has_bool( std::string_view name ) const;
        bool has_number( std::string_view name ) const;
        bool has_int( const std::string_view name ) const {
            return has_number( name );
        }
        bool has_float( const std::string_view name ) const {
            return has_number( name );
        }
        bool has_string( std::string_view name ) const;
        bool has_array( std::string_view name ) const;
        bool has_object( std::string_view name ) const;

        // non-fatally read values by reference
        // return true if the value was set.
        // return false if the member is not found.
        // throw_on_error dictates the behavior when the member was present
        // but the read fails.
        template <typename T>
        bool read( const std::string_view name, T &t, bool throw_on_error = true ) const {
            int pos = verify_position( name, false );
            if( !pos ) {
                return false;
            }
            mark_visited( name );
            jsin->seek( pos );
            return jsin->read( t, throw_on_error );
        }

        // useful debug info
        std::string line_number() const; // for occasional use only
};

/* TextJsonArray
 * =========
 *
 * The TextJsonArray class provides easy access to incoming JSON array data.
 *
 * TextJsonArray stores only the byte offset of each element in the TextJsonIn stream,
 * and iterates or accesses according to these offsets.
 *
 * It provides data by seeking the stream to the relevant position,
 * and calling the correct TextJsonIn method to read the value from the stream.
 *
 * Arrays can be iterated over,
 * or accessed directly by element index.
 *
 * Elements can be returned as standard data types,
 * or automatically read into a compatible container.
 *
 *
 * Iterative Access
 * ----------------
 *
 *     TextJsonArray ja = jo.get_array("some_array_member");
 *     std::vector<int> myarray;
 *     while (ja.has_more()) {
 *         myarray.push_back(ja.next_int());
 *     }
 *
 * If the array member is not found, get_array() returns an empty array,
 * and has_more() is always false, so myarray will remain empty.
 *
 * next_int() and the other next_* methods advance the array iterator,
 * so after the final element has been read,
 * has_more() will return false and the loop will terminate.
 *
 * If the next element is not an integer,
 * TextJsonArray will throw a JsonError indicating the problem,
 * and the position in the input stream.
 *
 * To handle arrays with elements of indeterminate type,
 * the test_* methods can be used, calling next_* according to the result.
 *
 * Note that this style of iterative access requires an element to be read,
 * or else the index will not be incremented, resulting in an infinite loop.
 * Unwanted elements can be skipped with TextJsonArray::skip_value().
 *
 *
 * Positional Access
 * -----------------
 *
 *     TextJsonArray ja = jo.get_array("xydata");
 *     point xydata(ja.get_int(0), ja.get_int(1));
 *
 * Arrays also provide has_int(index) etc., for positional type testing,
 * and read(index, &container) for automatic deserialization.
 *
 *
 * Automatic Deserialization
 * -------------------------
 *
 * Elements can also be automatically read into compatible containers,
 * such as maps, sets, vectors, and classes using a deserialize routine,
 * using the read_next() and read() methods.
 *
 *     TextJsonArray ja = jo.get_array("custom_datatype_array");
 *     while (ja.has_more()) {
 *         MyDataType mydata;
 *         ja.read_next(mydata);
 *         process(mydata);
 *     }
 */
class TextJsonArray
{
    private:
        std::vector<size_t> positions;
        int start;
        size_t index;
        int end_;
        bool final_separator;
        TextJsonIn *jsin;
        void verify_index( size_t i ) const;

    public:
        explicit TextJsonArray( TextJsonIn &jsin );
        TextJsonArray( const TextJsonArray &ja );
        TextJsonArray() : start( 0 ), index( 0 ), end_( 0 ), final_separator( false ), jsin( nullptr ) {}
        ~TextJsonArray() {
            finish();
        }
        TextJsonArray &operator=( const TextJsonArray & );

        void finish(); // move the stream position to the end of the array

        bool has_more() const; // true iff more elements may be retrieved with next_*
        size_t size() const;
        bool empty();
        std::string str(); // copy array json as string
        [[noreturn]] void throw_error( const std::string &err ) const;
        [[noreturn]] void throw_error( int idx, const std::string &err ) const;
        // See JsonIn::string_error
        [[noreturn]] void string_error( int idx, int offset, const std::string &err ) const;

        // iterative access
        TextJsonValue next_value();
        bool next_bool();
        int next_int();
        double next_float();
        std::string next_string();
        TextJsonArray next_array();
        TextJsonObject next_object();
        void skip_value(); // ignore whatever is next

        // static access
        bool get_bool( size_t index ) const;
        int get_int( size_t index ) const;
        double get_float( size_t index ) const;
        std::string get_string( size_t index ) const;
        TextJsonArray get_array( size_t index ) const;
        TextJsonObject get_object( size_t index ) const;

        // get_tags returns empty set if none found
        template<typename T = std::string, typename Res = std::set<T>>
        Res get_tags( size_t index ) const;

        class const_iterator;

        const_iterator begin() const;
        const_iterator end() const;

        // iterative type checking
        bool test_null() const;
        bool test_bool() const;
        bool test_number() const;
        bool test_int() const {
            return test_number();
        }
        bool test_float() const {
            return test_number();
        }
        bool test_string() const;
        bool test_bitset() const;
        bool test_array() const;
        bool test_object() const;

        // random-access type checking
        bool has_null( size_t index ) const;
        bool has_bool( size_t index ) const;
        bool has_number( size_t index ) const;
        bool has_int( size_t index ) const {
            return has_number( index );
        }
        bool has_float( size_t index ) const {
            return has_number( index );
        }
        bool has_string( size_t index ) const;
        bool has_array( size_t index ) const;
        bool has_object( size_t index ) const;

        // iteratively read values by reference
        template <typename T> bool read_next( T &t ) {
            verify_index( index );
            jsin->seek( positions[index++] );
            return jsin->read( t );
        }
        // random-access read values by reference
        template <typename T> bool read( size_t i, T &t, bool throw_on_error = false ) const {
            verify_index( i );
            jsin->seek( positions[i] );
            return jsin->read( t, throw_on_error );
        }
};

#endif // CATA_SRC_JSON_HDR_CONTAINERS_H

#pragma once
#ifndef CATA_SRC_GENERIC_FACTORY_METHODS_H
#define CATA_SRC_GENERIC_FACTORY_METHODS_H

#include "domains/systems/string_id_utils.h"

template<typename T>
inline bool generic_factory<T>::find_id( const string_id<T> &id, int_id<T> &result ) const
{
    if( id._version == version ) {
        result = int_id<T>( id._cid );
        return is_valid( result );
    }
    const auto iter = map.find( id );
    const bool can_cache = !ccb::systems::is_parallel_string_id_lookup_active();
    // map lookup happens at most once per string_id instance per generic_factory::version
    // id was not found, explicitly marking it as "invalid"
    if( iter == map.end() ) {
        if( can_cache ) {
            id.set_cid_version( INVALID_CID, version );
        }
        return false;
    }
    result = iter->second;
    if( can_cache ) {
        id.set_cid_version( result.to_i(), version );
    }
    return true;
}

template<typename T>
inline bool generic_factory<T>::handle_inheritance( T &def, const JsonObject &jo,
        const std::string &src )
{
    static const std::string copy_from_member_name( "copy-from" );
    static const std::string abstract_member_name( "abstract" );
    if( jo.has_string( copy_from_member_name ) ) {
        const std::string source = jo.get_string( copy_from_member_name );
        auto base = map.find( string_id<T>( source ) );

        if( base != map.end() ) {
            const T &base_obj = obj( base->second );
            handle_inheritance_on_T( def, base_obj );
        } else {
            auto ab = abstracts.find( source );

            if( ab != abstracts.end() ) {
                const T &base_obj = ab->second;
                handle_inheritance_on_T( def, base_obj );
            } else {
                def.was_loaded = false;
                deferred.emplace_back( jo, src );
                jo.allow_omitted_members();
                return false;
            }
        }
        def.was_loaded = true;
    }

    if( jo.has_string( abstract_member_name ) ) {
        if( jo.has_string( id_member_name ) ) {
            jo.throw_error( string_format( "cannot specify both '%s' and '%s'",
                                           abstract_member_name, id_member_name ) );
        }
        restore_on_out_of_scope restore_check_plural( check_plural );
        check_plural = check_plural_t::none;
        const std::string abstract_id = jo.get_string( abstract_member_name );
        def.id = string_id<T>( abstract_id );
        // def is a local stack object; virtual dispatch is fine here.
        // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
        def.load( jo, src );
        abstracts[abstract_id] = def;
    }
    return true;
}

template<typename T>
inline T &generic_factory<T>::insert( const T &obj )
{
    // this invalidates `_cid` cache for all previously added string_ids,
    // but! it's necessary to invalidate cache for all possibly cached "missed" lookups
    // (lookups for not-yet-inserted elements)
    // in the common scenario there is no loss of performance, as `finalize` will make cache
    // for all ids valid again
    inc_version();
    const auto iter = map.find( obj.id );
    if( iter != map.end() ) {
        mod_tracker::check_duplicate_entries( obj, list[iter->second.to_i()] );
        T &result = list[iter->second.to_i()];
        result = obj;
        result.id.set_cid_version( iter->second.to_i(), version );
        return result;
    }

    const int_id<T> cid( list.size() );
    list.push_back( obj );

    T &result = list.back();
    result.id.set_cid_version( cid.to_i(), version );
    map[result.id] = cid;
    return result;
}

template<typename T>
inline T &generic_factory<T>::restore( const T &obj )
{
    inc_version();
    const auto iter = map.find( obj.id );
    if( iter != map.end() ) {
        T &result = list[iter->second.to_i()];
        result = obj;
        result.id.set_cid_version( iter->second.to_i(), version );
        return result;
    }

    const int_id<T> cid( list.size() );
    list.push_back( obj );
    T &result = list.back();
    result.id.set_cid_version( cid.to_i(), version );
    map[result.id] = cid;
    return result;
}

template<typename T>
inline bool generic_factory<T>::erase( const string_id<T> &id )
{
    const auto iter = map.find( id );
    if( iter == map.end() ) {
        return false;
    }

    list.erase( list.begin() + iter->second.to_i() );
    map.clear();
    inc_version();
    for( std::size_t index = 0; index < list.size(); ++index ) {
        const int_id<T> cid( index );
        list[index].id.set_cid_version( cid.to_i(), version );
        map[list[index].id] = cid;
    }
    return true;
}

template<typename T>
inline void generic_factory<T>::finalize()
{
    DynamicDataLoader::get_instance().load_deferred( deferred );
    abstracts.clear();

    inc_version();
    for( size_t i = 0; i < list.size(); i++ ) {
        list[i].id.set_cid_version( static_cast<int>( i ), version );
        if constexpr( T_has_finalize<T>::value ) {
            list[i].finalize();
        }
    }
}

template<typename T>
inline void generic_factory<T>::reset()
{
    /* Avoid unvisited member errors when iterating on json */
    for( std::pair<JsonObject, std::string> &deferred_json : deferred ) {
        deferred_json.first.allow_omitted_members();
    }
    deferred.clear();
    list.clear();
    map.clear();
    abstracts.clear();
    inc_version();
}

#endif // CATA_SRC_GENERIC_FACTORY_METHODS_H

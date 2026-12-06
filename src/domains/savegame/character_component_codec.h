#pragma once
#ifndef CATA_SRC_DOMAINS_SAVEGAME_CHARACTER_COMPONENT_CODEC_H
#define CATA_SRC_DOMAINS_SAVEGAME_CHARACTER_COMPONENT_CODEC_H

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

#include "domains/character/character_components.h"
#include "domains/systems/json.h"
#include "protocol/component_schema.h"

namespace ccb::domains::savegame
{

inline constexpr ccb::protocol::schema_version_t CHARACTER_COMPONENT_SCHEMA_VERSION = 32U;

const ccb::protocol::component_schema<ccb::domains::character::CharacterIdentity> &
character_identity_scalar_schema();

const ccb::protocol::component_schema<ccb::domains::character::CharacterBody> &
character_body_scalar_schema();

const ccb::protocol::component_schema<ccb::domains::character::CharacterMetabolism> &
character_metabolism_scalar_schema();

const ccb::protocol::component_schema<ccb::domains::character::CharacterMind> &
character_mental_metrics_schema();

template<typename Record>
void write_schema_fields_json(
    const ccb::protocol::component_schema<Record> &schema,
    const Record &rec,
    JsonOut &json )
{
    for( const ccb::protocol::field_descriptor<Record> &f : schema.fields ) {
        if( f.min_schema_version > schema.current_version || !f.getter ) {
            continue;
        }
        const std::string key( f.name );
        const ccb::protocol::field_value val = f.getter( rec );
        if( const auto *bv = std::get_if<bool>( &val ) ) {
            json.member( key, *bv );
        } else if( const auto *iv = std::get_if<std::int64_t>( &val ) ) {
            json.member( key, *iv );
        } else if( const auto *uv = std::get_if<std::uint64_t>( &val ) ) {
            json.member( key, *uv );
        } else if( const auto *dv = std::get_if<double>( &val ) ) {
            json.member( key, *dv );
        } else if( const auto *sv = std::get_if<std::string>( &val ) ) {
            json.member( key, *sv );
        }
    }
}

template<typename Record>
void read_schema_fields_json(
    const ccb::protocol::component_schema<Record> &schema,
    const JsonObject &data,
    Record &out,
    const ccb::protocol::schema_version_t source_version,
    const bool require_all_fields = false )
{
    for( const ccb::protocol::field_descriptor<Record> &f : schema.fields ) {
        std::string key( f.name );
        if( !data.has_member( key ) ) {
            if( !f.legacy_alias.empty() ) {
                std::string alias_key( f.legacy_alias );
                if( data.has_member( alias_key ) ) {
                    key = std::move( alias_key );
                }
            }
        }
        if( !data.has_member( key ) ) {
            if( require_all_fields ) {
                data.throw_error( "Missing required component field '" + key + "'" );
            }
            continue;
        }

        ccb::protocol::field_value val = f.default_value;
        if( std::holds_alternative<bool>( f.default_value ) ) {
            bool b = false;
            data.read( key, b );
            val = b;
        } else if( std::holds_alternative<std::int64_t>( f.default_value ) ) {
            std::int64_t iv = 0;
            data.read( key, iv );
            val = iv;
        } else if( std::holds_alternative<std::uint64_t>( f.default_value ) ) {
            std::uint64_t uv = 0;
            data.read( key, uv );
            val = uv;
        } else if( std::holds_alternative<double>( f.default_value ) ) {
            double dv = 0.0;
            data.read( key, dv );
            val = dv;
        } else if( std::holds_alternative<std::string>( f.default_value ) ) {
            std::string sv;
            data.read( key, sv );
            val = std::move( sv );
        }
        val = ccb::protocol::apply_legacy_scale( std::move( val ), source_version, f.scale_rule );
        if( f.setter ) {
            f.setter( out, val );
        }
    }
}

} // namespace ccb::domains::savegame

#endif // CATA_SRC_DOMAINS_SAVEGAME_CHARACTER_COMPONENT_CODEC_H

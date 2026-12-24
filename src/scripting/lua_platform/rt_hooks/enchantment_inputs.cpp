#include "scripting/lua_platform/rt_hooks/impl.h"
#include "domains/items/item_reload.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/dialogue/dialogue_helpers.h"
#include "domains/map/field_type.h"
#include "domains/items/item_category.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/map/map_iterator.h"
#include <stdexcept>
#include "domains/systems/math_parser_diag_value.h"
#include "domains/movement/move_mode.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/proficiency.h"
#include "sim/world/world_runtime.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/creatures/monster.h"

namespace cata::lua_platform::detail
{

sol::table enchantment_handler_payload( runtime &owner,
                                        const const_dialogue &dialogue,
                                        const std::string_view enchantment,
                                        const std::string_view scope,
                                        const std::string_view target,
                                        const std::string_view part, const bool include_handles )
{
    const const_talker *speaker = include_handles && dialogue.has_alpha ?
                                  dialogue.const_actor( false ) : nullptr;
    const const_talker *interlocutor = include_handles && dialogue.has_beta ?
                                       dialogue.const_actor( true ) : nullptr;
    return platform_callback_payload( owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", dialogue.has_alpha },
        { "has_interlocutor", dialogue.has_beta },
        { "enchantment", std::string( enchantment ) },
        { "scope", std::string( scope ) },
        { "target", std::string( target ) },
        { "part", std::string( part ) }
    } );
}

static sol::table capture_enchantment_numbers( sol::state &lua, const const_dialogue &dialogue,
        const var_type scope, const std::vector<std::string> &keys,
        const std::map<std::string, double> &defaults = {} )
{
    sol::table values = lua.create_table( 0, static_cast<int>( keys.size() ) );
    std::map<std::string, diag_value> legacy;
    std::map<std::string, std::string> errors;
    for( const std::string &key : keys ) {
        const diag_value *const value = maybe_read_var_value( var_info( scope, key ), dialogue );
        if( !value ) {
            const auto fallback = defaults.find( key );
            values[key] = fallback == defaults.end() ? 0.0 : fallback->second;
        } else if( std::holds_alternative<diag_value::legacy_value>( value->data ) ) {
            legacy.emplace( key, *value );
        } else {
            try {
                values[key] = value->dbl( dialogue );
            } catch( const std::runtime_error &error ) {
                errors.emplace( key, error.what() );
            }
        }
    }
    if( !legacy.empty() || !errors.empty() ) {
        // Legacy conversions can log. Delay conversion and type errors until
        // Lua actually uses the operand, including inside short-circuit conditions.
        sol::table meta = lua.create_table();
        meta.set_function( "__index", [legacy = std::move( legacy ), errors = std::move( errors )](
        sol::this_state state, const sol::table &, const std::string & key ) -> sol::object {
            const auto old = legacy.find( key );
            if( old != legacy.end() )
            {
                return sol::make_object( state, old->second.dbl( const_dialogue{} ) );
            }
            const auto invalid = errors.find( key );
            if( invalid != errors.end() )
            {
                throw std::runtime_error( "Invalid enchantment variable '" + key + "': " + invalid->second );
            }
            return sol::make_object( state, sol::nil );
        } );
        values[sol::metatable_key] = meta;
    }
    return values;
}

static sol::table capture_enchantment_strings( sol::state &lua, const const_dialogue &dialogue,
        const std::vector<std::string> &keys )
{
    sol::table values = lua.create_table( 0, static_cast<int>( keys.size() ) );
    std::map<std::string, diag_value> deferred;
    for( const std::string &key : keys ) {
        const diag_value *value = maybe_read_var_value( var_info( var_type::u, key ), dialogue );
        if( !value ) {
            values[key] = std::string();
        } else if( std::holds_alternative<std::string>( value->data ) ) {
            values[key] = value->str();
        } else {
            deferred.emplace( key, *value );
        }
    }
    if( !deferred.empty() ) {
        sol::table meta = lua.create_table();
        meta.set_function( "__index", [deferred = std::move( deferred )]( sol::this_state state,
        const sol::table &, const std::string & key ) -> sol::object {
            const auto found = deferred.find( key );
            return found == deferred.end() ? sol::make_object( state, sol::nil ) :
            sol::make_object( state, found->second.str() );
        } );
        values[sol::metatable_key] = meta;
    }
    return values;
}

namespace
{

overmapbuffer *enchantment_overmaps(
    ccb::sim::WorldRuntime *speaker_rt, runtime *owner_ptr )
{
    if( speaker_rt != nullptr && speaker_rt->overmaps() != nullptr ) {
        return speaker_rt->overmaps();
    }
    return ( owner_ptr != nullptr && owner_ptr->world_runtime != nullptr )
           ? owner_ptr->world_runtime->overmaps() : nullptr;
}

void populate_enchantment_overmap_environment(
    runtime &owner, const const_talker &speaker,
    const enchantment_environment_inputs &requested, sol::table &environment )
{
    if( !requested.overmap_terrain && !requested.faction_camp &&
        requested.nearby_overmap_terrain.empty() ) {
        return;
    }
    sol::state &lua = *owner.lua;
    const tripoint_abs_omt overmap_pos = speaker.pos_abs_omt();
    const std::size_t world = runtime_world_generation_storage();
    const Creature *const speaker_creature = speaker.get_const_creature();
    ccb::sim::WorldRuntime *const speaker_rt =
        ( speaker_creature != nullptr && speaker_creature->world() != nullptr )
        ? speaker_creature->world()
        : nullptr;
    runtime *const owner_ptr = &owner;
    // A lookup can generate an overmap. Do it only when the Lua condition
    // actually reads the operand, and keep the original actor position.
    if( requested.overmap_terrain || requested.faction_camp ) {
        sol::table meta = lua.create_table();
        meta.set_function( "__index", [overmap_pos, world, speaker_rt, owner_ptr,
                                                    terrain = requested.overmap_terrain,
                                                    camp = requested.faction_camp]( sol::this_state state, const sol::table &,
        const std::string & key ) -> sol::object {
            if( runtime_world_generation_storage() != world )
            {
                return sol::make_object( state, sol::nil );
            }
            overmapbuffer *const omb = enchantment_overmaps( speaker_rt, owner_ptr );
            if( omb == nullptr )
            {
                return sol::make_object( state, sol::nil );
            }
            if( terrain && key == "overmap_terrain" )
            {
                return sol::make_object( state, std::string( oter_no_dir_or_connections(
                                             omb->ter( overmap_pos ) ) ) );
            }
            if( camp && key == "faction_camp" )
            {
                const std::string id = omb->ter( overmap_pos ).id().str();
                return sol::make_object( state, omb->find_camp( overmap_pos.xy() ).has_value() ||
                                         id.find( "faction_base_camp" ) != std::string::npos );
            }
            return sol::make_object( state, sol::nil );
        } );
        environment[sol::metatable_key] = meta;
    }
    if( !requested.nearby_overmap_terrain.empty() ) {
        sol::table nearby = lua.create_table();
        sol::table meta = lua.create_table();
        meta.set_function( "__index", [overmap_pos, world, speaker_rt, owner_ptr,
                                                    queries = requested.nearby_overmap_terrain](
        sol::this_state state, const sol::table &, const std::string & key ) -> sol::object {
            const auto found = queries.find( key );
            if( found == queries.end() || runtime_world_generation_storage() != world )
            {
                return sol::make_object( state, sol::nil );
            }
            overmapbuffer *const omb = enchantment_overmaps( speaker_rt, owner_ptr );
            if( omb == nullptr )
            {
                return sol::make_object( state, sol::nil );
            }
            const int radius = found->second;
            const auto axis_fits = [radius]( const int coordinate )
            {
                return static_cast<std::int64_t>( coordinate ) - radius >= std::numeric_limits<int>::min() &&
                static_cast<std::int64_t>( coordinate ) + radius < std::numeric_limits<int>::max();
            };
            if( !axis_fits( overmap_pos.x() ) || !axis_fits( overmap_pos.y() ) )
            {
                throw std::runtime_error( "enchantment overmap search radius exceeds coordinate range" );
            }
            for( const tripoint_abs_omt &position : points_in_radius( overmap_pos, radius ) )
            {
                if( oter_no_dir_or_connections( omb->ter( position ) ) == key ) {
                    return sol::make_object( state, true );
                }
            }
            return sol::make_object( state, false );
        } );
        nearby[sol::metatable_key] = meta;
        environment["nearby_overmap_terrain"] = std::move( nearby );
    }
}

sol::table collect_enchantment_environment( runtime &owner, const const_talker &speaker,
        const enchantment_environment_inputs &requested )
{
    sol::state &lua = *owner.lua;
    sol::table environment = lua.create_table();
    const ccb::sim::WorldRuntime *const world =
        owner.world_runtime != nullptr ? owner.world_runtime : speaker.world();
    const time_point now = calendar::now( world );
    if( requested.position_z ) {
        environment["position_z"] = speaker.posz();
    }
    if( requested.daylight ) {
        environment["daylight"] = !is_night( world, now );
    }
    if( requested.season ) {
        static constexpr std::array<const char *, 4> seasons = {
            "spring", "summer", "autumn", "winter"
        };
        environment["season"] = seasons[season_of_year( world, now )];
    }
    if( requested.weather ) {
        environment["weather"] = ( world != nullptr && world->weather() != nullptr )
                                 ? world->weather()->weather_id.str() : std::string();
    }
    if( requested.dimension ) {
        environment["dimension"] = ( world != nullptr && world->sim_ops() != nullptr )
                                   ? world->sim_ops()->dimension_prefix_str() : std::string();
    }
    if( requested.moon_phase ) {
        environment["moon_phase"] = static_cast<int>( get_moon_phase( world, now ) );
    }
    if( requested.turns_since_midnight ) {
        environment["turns_since_midnight"] = to_turns<int>( time_past_midnight( now ) );
    }
    if( requested.temperature_fahrenheit ) {
        const double kelvin = ( world != nullptr && world->weather() != nullptr )
                              ? units::to_kelvin( world->weather()->weather_precise->temperature )
                              : 0.0;
        environment["temperature_fahrenheit"] = units::to_fahrenheit( units::from_kelvin( kelvin ) );
    }
    if( requested.temperature_kelvin ) {
        environment["temperature_kelvin"] =
            ( world != nullptr && world->weather() != nullptr )
            ? units::to_kelvin( world->weather()->weather_precise->temperature ) : 0.0;
    }
    if( requested.outside ) {
        const Creature *creature = speaker.get_const_creature();
        environment["outside"] = creature && is_creature_outside( *creature );
    }
    if( requested.divable || requested.terrain || requested.furniture ||
        !requested.terrain_flags.empty() ||
        !requested.fields.empty() ) {
        const Creature *speaker_creature = speaker.get_const_creature();
        const ccb::sim::WorldRuntime *const rt =
            ( speaker_creature != nullptr && speaker_creature->world() != nullptr &&
              speaker_creature->world()->active_map_context() != nullptr )
            ? speaker_creature->world() : world;
        const map &here = rt->current_map();
        const tripoint_bub_ms local_pos = speaker.pos_bub( here );
        if( requested.divable ) {
            environment["divable"] = here.is_divable( local_pos );
        }
        if( requested.furniture ) {
            environment["furniture"] = here.furn( local_pos ).id().str();
        }
        if( requested.terrain || !requested.terrain_flags.empty() ) {
            const ter_id tile = here.ter( local_pos );
            if( requested.terrain ) {
                environment["terrain"] = tile.id().str();
            }
            sol::table flags = lua.create_table( 0, static_cast<int>( requested.terrain_flags.size() ) );
            for( const std::string &flag : requested.terrain_flags ) {
                flags[flag] = tile->has_flag( flag );
            }
            environment["terrain_flags"] = std::move( flags );
        }
        if( !requested.fields.empty() ) {
            const field &tile = here.field_at( local_pos );
            sol::table fields = lua.create_table( 0, static_cast<int>( requested.fields.size() ) );
            for( const std::string &id : requested.fields ) {
                fields[id] = tile.find_field( field_type_id( id ), false ) != nullptr;
            }
            environment["fields"] = std::move( fields );
        }
    }
    populate_enchantment_overmap_environment( owner, speaker, requested, environment );
    return environment;
}

template<typename Fallback, typename Predicate>
void collect_speaker_map( sol::state &lua, sol::table &inputs, const const_talker *speaker,
                          const char *key, const std::vector<std::string> &ids,
                          const Fallback fallback, const Predicate &predicate )
{
    sol::table values = lua.create_table( 0, static_cast<int>( ids.size() ) );
    for( const std::string &id : ids ) {
        values[id] = speaker ? predicate( *speaker, id ) : fallback;
    }
    inputs[key] = std::move( values );
}

template<typename Fallback, typename Predicate>
void collect_requested_speaker_map( sol::state &lua, sol::table &inputs,
                                    const const_talker *speaker, const char *key,
                                    const std::vector<std::string> &ids,
                                    const Fallback fallback, const Predicate &predicate )
{
    if( !ids.empty() ) {
        collect_speaker_map( lua, inputs, speaker, key, ids, fallback, predicate );
    }
}

void populate_enchantment_core_maps( sol::state &lua, sol::table &inputs,
                                     const const_talker *speaker,
                                     const enchantment_character_inputs &requested )
{
    const bodypart_id whole_body = bodypart_str_id::NULL_ID();
    collect_speaker_map( lua, inputs, speaker, "effects", requested.effects, false,
    [&]( const const_talker & actor, const std::string & id ) {
        return !actor.get_effect( efftype_id( id ), whole_body ).is_null();
    } );
    collect_speaker_map( lua, inputs, speaker, "effect_intensities", requested.effect_intensities, -1,
    [&]( const const_talker & actor, const std::string & id ) {
        const effect current = actor.get_effect( efftype_id( id ), whole_body );
        return current.is_null() ? -1 : current.get_intensity();
    } );
    collect_speaker_map( lua, inputs, speaker, "traits", requested.traits, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.has_trait( trait_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "worn_items", requested.worn_items, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.is_wearing( itype_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "worn_flags", requested.worn_flags, false,
    [&]( const const_talker & actor, const std::string & id ) {
        return actor.worn_with_flag( flag_id( id ), whole_body );
    } );
    collect_speaker_map( lua, inputs, speaker, "wielded_flags", requested.wielded_flags, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.wielded_with_flag( flag_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "character_flags", requested.character_flags, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.has_flag( json_character_flag( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "known_proficiencies",
                                   requested.known_proficiencies, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.knows_proficiency( proficiency_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "hit_points", requested.hit_points, 0,
    []( const const_talker & actor, const std::string & id ) {
        if( id == "ALL_MAJOR" || id == "ALL_MINOR" ) {
            const get_body_part_flags parts = id == "ALL_MAJOR" ? get_body_part_flags::only_main :
                                              get_body_part_flags::only_minor;
            int total = 0;
            for( const bodypart_id &part : actor.get_all_body_parts( parts ) ) {
                total += actor.get_cur_hp( part );
            }
            return total;
        }
        return actor.get_cur_hp( id == "ALL" ? bodypart_str_id::NULL_ID() : bodypart_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "max_hit_points", requested.max_hit_points, 0,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_hp_max( bodypart_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "proficiency_percentages",
                         requested.proficiency_percentages, 0.0,
    []( const const_talker & actor, const std::string & id ) {
        const proficiency_id prof( id );
        return actor.proficiency_practiced_time( prof ) * 100.0 / prof->time_to_learn();
    } );
    collect_speaker_map( lua, inputs, speaker, "spell_levels", requested.spell_levels, -1,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_spell_level( spell_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "skills", requested.skills, 0,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_skill_level( skill_id( id ) );
    } );
}

void populate_enchantment_equipment_and_magic_maps( sol::state &lua, sol::table &inputs,
        const const_talker *speaker,
        const enchantment_character_inputs &requested )
{
    collect_requested_speaker_map( lua, inputs, speaker, "species", requested.species, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.has_species( species_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "wielded_skills", requested.wielded_skills,
    false, []( const const_talker & actor, const std::string & id ) {
        return actor.wielded_with_weapon_skill( skill_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "wielded_categories",
                                   requested.wielded_categories, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.wielded_with_weapon_category( weapon_category_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "wielded_ammunition",
                                   requested.wielded_ammunition, false,
    []( const const_talker & actor, const std::string & id ) {
        return actor.wielded_with_item_ammotype( ammotype( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "active_traits", requested.active_traits,
    false, []( const const_talker & actor, const std::string & id ) {
        const Character *character = actor.get_const_character();
        return character && character->has_active_mutation( trait_id( id ) );
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "wielded_damage", requested.wielded_damage, 0,
    []( const const_talker & actor, const std::string & id ) {
        const Character *character = actor.get_const_character();
        const item_location weapon = character ? character->get_wielded_item() : item_location();
        return weapon ? ccb::domains::items::damage_melee( *( weapon ), damage_type_id( id ) ) : 0;
    } );
    collect_requested_speaker_map( lua, inputs, speaker, "encumbrance", requested.encumbrance, 0,
    []( const const_talker & actor, const std::string & id ) {
        bodypart_id part( id );
        return actor.encumbrance_at( part );
    } );
    collect_speaker_map( lua, inputs, speaker, "category_counts", requested.category_counts, 0,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_total_in_category_char_has( mutation_category_id( id ), mut_count_type::ALL );
    } );
    collect_speaker_map( lua, inputs, speaker, "spell_school_levels", requested.spell_school_levels, -1,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_spell_level( trait_id( id ) );
    } );
    collect_speaker_map( lua, inputs, speaker, "spell_school_level_sums",
                         requested.spell_school_level_sums, 0,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_spell_sum( trait_id( id ), 0 );
    } );
    collect_speaker_map( lua, inputs, speaker, "spell_school_counts", requested.spell_school_counts, 0,
    []( const const_talker & actor, const std::string & id ) {
        return actor.get_spell_count( trait_id( id ) );
    } );
}

void populate_enchantment_body_and_vitamins( sol::state &lua, sol::table &inputs,
        const const_talker *speaker,
        const enchantment_character_inputs &requested )
{
    if( !requested.vitamins.empty() ) {
        sol::table values = lua.create_table( 0, static_cast<int>( requested.vitamins.size() ) );
        const Character *character = speaker ? speaker->get_const_character() : nullptr;
        const item_location *food = speaker ? speaker->get_const_item() : nullptr;
        if( character ) {
            for( const std::string &id : requested.vitamins ) {
                values[id] = character->vitamin_get( vitamin_id( id ) );
            }
        } else if( food ) {
            const nutrients nutrition = default_character_compute_effective_nutrients( *food->get_item() );
            const std::map<vitamin_id, int> vitamins = nutrition.vitamins();
            for( const std::string &id : requested.vitamins ) {
                const auto found = vitamins.find( vitamin_id( id ) );
                values[id] = found != vitamins.end() ? found->second : 0;
            }
        } else {
            // Keep errors behind the read so an unrelated short-circuit branch
            // can still use this detached snapshot on a non-character speaker.
            sol::table meta = lua.create_table();
            meta.set_function( "__index", []( const sol::table &, const std::string & ) -> int {
                throw std::runtime_error( "Enchantment vitamins require a character or food item speaker" );
            } );
            values[sol::metatable_key] = meta;
        }
        inputs["vitamins"] = std::move( values );
    }
    if( !requested.body_part_effects.empty() ) {
        sol::table body_part_effects = lua.create_table(
                                           0, static_cast<int>( requested.body_part_effects.size() ) );
        for( const auto &[id, effects] : requested.body_part_effects ) {
            sol::table values = lua.create_table( 0, static_cast<int>( effects.size() ) );
            const bodypart_id body_part( id );
            for( const std::string &effect : effects ) {
                values[effect] = speaker && !speaker->get_effect( efftype_id( effect ), body_part ).is_null();
            }
            body_part_effects[id] = std::move( values );
        }
        inputs["body_part_effects"] = std::move( body_part_effects );
    }
    if( !requested.body_part_armor.empty() ) {
        sol::table parts = lua.create_table();
        for( const auto &[part, types] : requested.body_part_armor ) {
            sol::table values = lua.create_table();
            bodypart_id body_part( part );
            for( const std::string &id : types ) {
                damage_type_id damage( id );
                values[id] = speaker ? speaker->armor_at( damage, body_part ) : 0.0;
            }
            parts[part] = std::move( values );
        }
        inputs["body_part_armor"] = std::move( parts );
    }
    if( !requested.body_part_effect_intensities.empty() ) {
        sol::table parts = lua.create_table();
        for( const auto &[part, effects] : requested.body_part_effect_intensities ) {
            sol::table values = lua.create_table();
            for( const std::string &id : effects ) {
                const effect current = speaker ? speaker->get_effect( efftype_id( id ),
                                       bodypart_id( part ) ) : effect();
                values[id] = current.is_null() ? -1 : current.get_intensity();
            }
            parts[part] = std::move( values );
        }
        inputs["body_part_effect_intensities"] = std::move( parts );
    }
    if( requested.calorie_reserves ) {
        sol::table values = lua.create_table();
        if( speaker && speaker->get_const_character() ) {
            values["stored"] = speaker->get_stored_kcal();
            values["healthy"] = speaker->get_healthy_kcal();
        } else {
            sol::table meta = lua.create_table();
            meta.set_function( "__index", []( const sol::table &, const std::string & ) -> int {
                throw std::runtime_error( "Enchantment calorie reserves require a character speaker" );
            } );
            values[sol::metatable_key] = meta;
        }
        inputs["calorie_reserves"] = std::move( values );
    }
}

void populate_enchantment_nearby_and_vars( const runtime &owner,
        sol::state &lua, sol::table &inputs,
        const const_dialogue &dialogue,
        const const_talker *speaker,
        const enchantment_character_inputs &requested )
{
    const ccb::sim::WorldRuntime *const world =
        ( speaker != nullptr && speaker->world() != nullptr ) ?
        speaker->world() : owner.world_runtime;
    if( !requested.nearby_characters.empty() ) {
        sol::table counts = lua.create_table(
                                0, static_cast<int>( requested.nearby_characters.size() ) );
        for( const auto &[key, query] : requested.nearby_characters ) {
            counts[key] = speaker ? count_native_nearby_characters( world,
                          speaker->pos_abs(), query.radius,
                          query.attitude, speaker->get_const_character(), query.allow_hallucinations ) : 0;
        }
        inputs["nearby_characters"] = std::move( counts );
    }
    if( !requested.nearby_monsters.empty() ) {
        sol::table counts = lua.create_table(
                                0, static_cast<int>( requested.nearby_monsters.size() ) );
        for( const auto &entry : requested.nearby_monsters ) {
            const auto &query = entry.second;
            std::vector<species_id> species;
            species.reserve( query.species.size() );
            for( const std::string &id : query.species ) {
                species.emplace_back( id );
            }
            counts[entry.first] = speaker ? count_native_nearby_monsters( world,
            speaker->pos_abs(), query.radius, query.attitude, [&]( const monster & candidate ) {
                return ( query.types.empty() || std::find( query.types.begin(), query.types.end(),
                         candidate.type->id.str() ) != query.types.end() ) &&
                       ( species.empty() || std::any_of( species.begin(), species.end(),
                [&]( const species_id & id ) {
                    return candidate.in_species( id );
                } ) );
            } ) : 0;
        }
        inputs["nearby_monsters"] = std::move( counts );
    }
    if( !requested.character_strings.empty() ) {
        inputs["character_strings"] = capture_enchantment_strings( lua, dialogue,
                                      requested.character_strings );
    }
    inputs["character_variables"] = capture_enchantment_numbers( lua, dialogue, var_type::u,
                                    requested.character_variables );
    inputs["global_variables"] = capture_enchantment_numbers( lua, dialogue, var_type::global,
                                 requested.global_variables, requested.global_variable_defaults );
    if( !requested.calorie_history.empty() ) {
        sol::table values = lua.create_table();
        for( const auto &[name, query] : requested.calorie_history ) {
            values[name] = speaker ? speaker->get_daily_calories( query.day, query.kind ) : 0;
        }
        inputs["calorie_history"] = std::move( values );
    }
}

void populate_enchantment_speaker_scalars( runtime &owner, sol::table &inputs,
        const const_talker &speaker,
        const enchantment_character_inputs &requested )
{
    sol::state &lua = *owner.lua;
    if( requested.mana ) {
        inputs["mana"] = speaker.mana_cur();
    }
    if( requested.attack_speed ) {
        inputs["attack_speed"] = speaker.attack_speed();
    }
    if( requested.identity ) {
        const Character *character = speaker.get_const_character();
        inputs["identity"] = lua.create_table_with(
                                 "avatar", character && character->script_actor_kind() == "avatar",
                                 "npc", speaker.get_const_npc() != nullptr,
                                 "character", character != nullptr,
                                 "monster", speaker.get_const_monster() != nullptr );
    }
    if( requested.stat_bonuses ) {
        inputs["stat_bonuses"] = lua.create_table_with(
                                     "strength", speaker.get_str_bonus(), "dexterity", speaker.get_dex_bonus(),
                                     "intelligence", speaker.get_int_bonus(), "perception", speaker.get_per_bonus() );
    }
    if( requested.artifact_resonance ) {
        inputs["artifact_resonance"] = speaker.get_artifact_resonance();
    }
    if( requested.base_stats ) {
        inputs["base_stats"] = lua.create_table_with(
                                   "strength", speaker.get_str_max(), "dexterity", speaker.get_dex_max(),
                                   "intelligence", speaker.get_int_max(), "perception", speaker.get_per_max() );
    }
    if( requested.climate_heat ) {
        inputs["climate_heat"] = speaker.climate_control_str_heat();
    }
    if( requested.physiology ) {
        inputs["physiology"] = lua.create_table_with(
                                   "hunger", speaker.get_hunger(), "thirst", speaker.get_thirst(),
                                   "sleepiness", speaker.get_sleepiness(), "focus", speaker.focus_cur(),
                                   "perceived_pain", speaker.perceived_pain_cur(), "body_size", speaker.get_size() );
    }
    if( requested.fine_detail_vision ) {
        inputs["fine_detail_vision"] = speaker.get_fine_detail_vision_mod();
    }
    if( requested.stats ) {
        inputs["stats"] = lua.create_table_with(
                              "strength", speaker.str_cur(), "dexterity", speaker.dex_cur(),
                              "intelligence", speaker.int_cur(), "perception", speaker.per_cur() );
    }
    if( requested.environment ) {
        inputs["environment"] = collect_enchantment_environment( owner, speaker,
                                *requested.environment );
    }
    if( requested.move_mode ) {
        inputs["move_mode"] = speaker.get_move_mode().str();
    }
    if( requested.armed ) {
        inputs["armed"] = !speaker.unarmed_attack();
    }
    if( requested.pain ) {
        inputs["pain"] = speaker.pain_cur();
    }
    if( requested.morale ) {
        inputs["morale"] = speaker.morale_cur();
    }
    if( requested.max_mana ) {
        inputs["max_mana"] = speaker.mana_max();
    }
    if( requested.radiation ) {
        inputs["radiation"] = speaker.get_rad();
    }
    if( requested.kill_xp ) {
        inputs["kill_xp"] = speaker.get_kill_xp();
    }
}

} // namespace

sol::table collect_enchantment_character_inputs( runtime &owner,
        const const_dialogue &dialogue, const enchantment_character_inputs &requested )
{
    sol::table inputs = owner.lua->create_table();
    const const_talker *speaker = dialogue.has_alpha ? dialogue.const_actor( false ) : nullptr;
    populate_enchantment_core_maps( *owner.lua, inputs, speaker, requested );
    populate_enchantment_equipment_and_magic_maps( *owner.lua, inputs, speaker, requested );
    populate_enchantment_body_and_vitamins( *owner.lua, inputs, speaker, requested );
    populate_enchantment_nearby_and_vars(
        owner, *owner.lua, inputs, dialogue, speaker, requested );
    if( speaker ) {
        populate_enchantment_speaker_scalars( owner, inputs, *speaker, requested );
    }
    return inputs;
}

sol::table collect_enchantment_vision_target( runtime &owner, const const_dialogue &dialogue,
        const enchantment_vision_target_inputs &requested )
{
    sol::state &lua = *owner.lua;
    sol::table inputs = lua.create_table();
    if( !dialogue.has_beta ) {
        return inputs;
    }
    const const_talker &target = *dialogue.const_actor( true );
    const auto collect = [&]( const char *key, const std::vector<std::string> &ids,
    const auto & predicate ) {
        if( ids.empty() ) {
            return;
        }
        sol::table values = lua.create_table( 0, static_cast<int>( ids.size() ) );
        for( const std::string &id : ids ) {
            values[id] = predicate( id );
        }
        inputs[key] = std::move( values );
    };
    collect( "species", requested.species, [&]( const std::string & id ) {
        return target.has_species( species_id( id ) );
    } );
    collect( "flags", requested.flags, [&]( const std::string & id ) {
        return target.has_flag( json_character_flag( id ) );
    } );
    collect( "traits", requested.traits, [&]( const std::string & id ) {
        return target.has_trait( trait_id( id ) );
    } );
    collect( "effects", requested.effects, [&]( const std::string & id ) {
        return !target.get_effect( efftype_id( id ), bodypart_str_id::NULL_ID() ).is_null();
    } );
    if( !requested.body_part_effects.empty() ) {
        sol::table parts = lua.create_table();
        for( const auto &[part, effects] : requested.body_part_effects ) {
            sol::table values = lua.create_table();
            for( const std::string &id : effects ) {
                values[id] = !target.get_effect( efftype_id( id ), bodypart_id( part ) ).is_null();
            }
            parts[part] = std::move( values );
        }
        inputs["body_part_effects"] = std::move( parts );
    }
    if( requested.line_of_sight ) {
        const Creature *observer = dialogue.has_alpha ?
                                   dialogue.const_actor( false )->get_const_creature() : nullptr;
        const Creature *creature = target.get_const_creature();
        const ccb::sim::WorldRuntime *const world =
            ( observer != nullptr && observer->world() != nullptr &&
              observer->world()->active_map_context() != nullptr ) ? observer->world() :
            ( creature != nullptr && creature->world() != nullptr &&
              creature->world()->active_map_context() != nullptr ) ? creature->world() :
            owner.world_runtime;
        inputs["line_of_sight"] = observer && creature && world != nullptr &&
                                  world->active_map_context() != nullptr &&
                                  world->current_map().sees(
                                      observer->pos_bub(), creature->pos_bub(), MAX_VIEW_DISTANCE );
    }
    if( requested.divable ) {
        const Creature *creature = target.get_const_creature();
        const ccb::sim::WorldRuntime *const world =
            ( creature != nullptr && creature->world() != nullptr &&
              creature->world()->active_map_context() != nullptr ) ?
            creature->world() : owner.world_runtime;
        const map &here = world->current_map();
        inputs["divable"] = here.is_divable( target.pos_bub( here ) );
    }
    if( requested.warm ) {
        inputs["warm"] = target.is_warm();
    }
    if( requested.size ) {
        inputs["size"] = target.get_size();
    }
    if( requested.npc ) {
        inputs["npc"] = target.get_const_npc() != nullptr;
    }
    if( requested.character ) {
        inputs["character"] = target.get_const_character() != nullptr;
    }
    if( requested.hostile ) {
        inputs["hostile"] = target.is_enemy();
    }
    if( requested.anger ) {
        inputs["anger"] = target.get_anger();
    }
    if( requested.spell_count ) {
        inputs["spell_count"] = target.get_spell_count( trait_id::NULL_ID() );
    }
    return inputs;
}

} // namespace cata::lua_platform::detail

#endif // CATA_ENABLE_LUA_PLATFORM

#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_A_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_A_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/impl.h"

namespace cata::lua_platform::creatures_detail
{
struct behavior_definition_handle {
        std::shared_ptr<behavior_definition_data> definition;
        std::shared_ptr<owner_token> token;

        behavior_definition_handle &child( const std::string &id ) {
            require_building_handle( token, *definition, "behavior" );
            if( id.empty() || std::find( definition->children.begin(),
                                         definition->children.end(), id ) !=
                definition->children.end() ) {
                throw std::runtime_error( "behavior child needs a unique non-empty id" );
            }
            definition->children.push_back( id );
            return *this;
        }

        behavior_definition_handle &when( const std::string &handler,
                                          const sol::optional<std::string> &argument,
                                          const sol::optional<bool> &inverted ) {
            return add_condition( handler, argument.value_or( std::string() ), false,
                                  inverted.value_or( false ) );
        }

        behavior_definition_handle &when_native(
            const std::string &predicate, const sol::optional<std::string> &argument,
            const sol::optional<bool> &inverted ) {
            return add_condition( predicate, argument.value_or( std::string() ), true,
                                  inverted.value_or( false ) );
        }

        behavior_definition_handle &score( const std::string &handler,
                                           const sol::optional<std::string> &argument ) {
            return set_score( handler, argument.value_or( std::string() ), false );
        }

        behavior_definition_handle &score_native(
            const std::string &predicate, const sol::optional<std::string> &argument ) {
            return set_score( predicate, argument.value_or( std::string() ), true );
        }

        std::string id() const {
            require_readable_handle( token, *definition, "behavior" );
            return definition->id;
        }

    private:
        behavior_definition_handle &add_condition( const std::string &policy,
                const std::string &argument, const bool native, const bool inverted ) {
            require_building_handle( token, *definition, "behavior" );
            if( policy.empty() ) {
                throw std::runtime_error( "behavior condition policy cannot be empty" );
            }
            definition->conditions.push_back( { policy, argument, native, inverted } );
            return *this;
        }

        behavior_definition_handle &set_score( const std::string &policy,
                                               const std::string &argument,
                                               const bool native ) {
            require_building_handle( token, *definition, "behavior" );
            if( policy.empty() ) {
                throw std::runtime_error( "behavior score policy cannot be empty" );
            }
            definition->score = behavior_score_definition_data{ policy, argument, native };
            return *this;
        }
};

struct effect_type_definition_handle {
        std::shared_ptr<effect_type_definition_data> definition;
        std::shared_ptr<owner_token> token;

        effect_type_definition_handle &name( const sol::object &text ) {
            return append_text( definition->names, text, "effect name" );
        }

        effect_type_definition_handle &description( const sol::object &text ) {
            return append_text( definition->descriptions, text, "effect description" );
        }

        effect_type_definition_handle &reduced_description( const sol::object &text ) {
            return append_text( definition->reduced_descriptions, text,
                                "reduced effect description" );
        }

        effect_type_definition_handle &apply_message( const sol::object &text,
                std::string_view rating_name ) {
            return append_rated_message( definition->apply_messages, text, rating_name,
                                         "effect application message" );
        }

        effect_type_definition_handle &decay_message( const sol::object &text,
                std::string_view rating_name ) {
            return append_rated_message( definition->decay_messages, text, rating_name,
                                         "effect decay message" );
        }

        effect_type_definition_handle &miss_message( const sol::object &text, std::int64_t weight ) {
            require_building_handle( token, *definition, "effect type" );
            if( weight < 0 || weight > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( "effect miss message weight must be a nonnegative native integer" );
            }
            definition->miss_messages.emplace_back( read_singular_text( text, {}, "effect miss message" ),
                                                    static_cast<int>( weight ) );
            return *this;
        }

        effect_type_definition_handle &flag( const std::string &id ) {
            return insert_id( definition->flags, id, "effect flag" );
        }

        effect_type_definition_handle &immune_character_flag( const std::string &id ) {
            return insert_id( definition->immune_character_flags, id,
                              "effect immunity character flag" );
        }

        effect_type_definition_handle &immune_bodypart_flag( const std::string &id ) {
            return insert_id( definition->immune_bodypart_flags, id,
                              "effect immunity body-part flag" );
        }

        effect_type_definition_handle &resist_trait( const std::string &id ) {
            return insert_id( definition->resist_traits, id, "effect resistance trait" );
        }

        effect_type_definition_handle &resist_effect( const std::string &id ) {
            return append_effect_reference( definition->resist_effects, id, false );
        }

        effect_type_definition_handle &resist_optional_effect( const std::string &id ) {
            return append_effect_reference( definition->resist_effects, id, true );
        }

        effect_type_definition_handle &removes_effect( const std::string &id ) {
            return append_effect_reference( definition->removes_effects, id, false );
        }

        effect_type_definition_handle &removes_optional_effect( const std::string &id ) {
            return append_effect_reference( definition->removes_effects, id, true );
        }

        effect_type_definition_handle &blocks_effect( const std::string &id ) {
            return append_effect_reference( definition->blocks_effects, id, false );
        }

        effect_type_definition_handle &blocks_optional_effect( const std::string &id ) {
            return append_effect_reference( definition->blocks_effects, id, true );
        }

        effect_type_definition_handle &enchantment( const std::string &id ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() ) {
                throw std::invalid_argument( "effect enchantment id cannot be empty" );
            }
            definition->enchantments.push_back( id );
            return *this;
        }

        effect_type_definition_handle &death_chance( const sol::table &options ) {
            require_building_handle( token, *definition, "effect type" );
            if( definition->monster_only_death_roll ) {
                throw std::invalid_argument( "cannot mix general and monster-only effect death chances" );
            }
            const auto normal = checked_death_chance( options.get<std::int64_t>( "numerator" ),
                options.get<std::int64_t>( "denominator" ) );
            const auto resisted_numerator = options.get<sol::optional<std::int64_t>>( "resisted_numerator" );
            const auto resisted_denominator =
                options.get<sol::optional<std::int64_t>>( "resisted_denominator" );
            if( static_cast<bool>( resisted_numerator ) != static_cast<bool>( resisted_denominator ) ) {
                throw std::invalid_argument( "resisted death chance requires both numerator and denominator" );
            }
            if( resisted_numerator ) {
                definition->resisted_death_chances.push_back(
                    checked_death_chance( *resisted_numerator, *resisted_denominator ) );
            }
            definition->death_chances.push_back( normal );
            return *this;
        }

        effect_type_definition_handle &monster_death_chance( std::int64_t numerator,
                std::int64_t denominator ) {
            require_building_handle( token, *definition, "effect type" );
            if( !definition->monster_only_death_roll && !definition->death_chances.empty() ) {
                throw std::invalid_argument( "cannot mix general and monster-only effect death chances" );
            }
            definition->death_chances.push_back( checked_death_chance( numerator, denominator ) );
            definition->monster_only_death_roll = true;
            return *this;
        }

        effect_type_definition_handle &modifier( const std::string &kind,
                const std::string &action, const sol::table &options ) {
            require_building_handle( token, *definition, "effect type" );
            static const std::map<std::string, std::string> kinds = {
                { "pain", "PAIN" }, { "cough", "COUGH" }, { "hurt", "HURT" },
                { "health", "HEALTH" }, { "health_modifier", "H_MOD" }, { "sleepiness", "SLEEPINESS" },
                { "painkiller", "PKILL" }, { "radiation", "RAD" }, { "vomiting", "VOMIT" },
                { "healing", "HEAL_RATE" }, { "dodge", "DODGE" }, { "hit", "HIT" },
                { "stamina", "STAMINA" }, { "stimulant", "STIM" }, { "perspiration", "PERSPIRATION" },
                { "bash", "BASH" }, { "cut", "CUT" },
                { "hunger", "HUNGER" }, { "thirst", "THIRST" }, { "focus", "FOCUS" },
                { "sensitivity", "SENSITIVE" }, { "blood_pressure", "BLOOD_PRESSURE" },
                { "heart_rate", "HEART_RATE" }, { "respiratory_rate", "RESPIRATORY_RATE" },
                { "sleep", "SLEEP" }, { "size", "SIZE" },
                { "healing_head", "HEAL_HEAD" }, { "healing_torso", "HEAL_TORSO" },
                { "strength", "STR" }, { "dexterity", "DEX" },
                { "perception", "PER" }, { "intelligence", "INT" }, { "speed", "SPEED" }
            };
            static const std::map<std::string, mod_action> actions = {
                { "amount", mod_action::AMOUNT }, { "minimum", mod_action::MIN },
                { "maximum", mod_action::MAX }, { "maximum_value", mod_action::MAX_VAL },
                { "minimum_value", mod_action::MIN_VAL },
                { "chance_numerator", mod_action::CHANCE_TOP },
                { "chance_denominator", mod_action::CHANCE_BOT }, { "tick", mod_action::TICK }
            };
            const auto found = actions.find( action );
            const auto effect = kinds.find( kind );
            const bool stat = kind == "strength" || kind == "dexterity" ||
                              kind == "perception" || kind == "intelligence" || kind == "speed" ||
                              kind == "dodge" || kind == "hit" || kind == "bash" || kind == "cut" ||
                              kind == "size";
            const bool healing = kind == "healing" || kind == "healing_head" || kind == "healing_torso";
            const bool minimum_bound = kind == "health" || kind == "health_modifier" ||
                                       kind == "sleepiness" || kind == "stimulant" || kind == "perspiration" ||
                                       kind == "hunger" || kind == "thirst" || kind == "focus" ||
                                       kind == "sensitivity" || kind == "blood_pressure" ||
                                       kind == "heart_rate" || kind == "respiratory_rate";
            const bool timed_chance_only = kind == "cough" || kind == "vomiting";
            if( effect == kinds.end() || found == actions.end() ||
                ( ( stat || healing ) && action != "amount" ) ||
                ( action == "minimum_value" && !minimum_bound ) ||
                ( ( kind == "hurt" || kind == "sleep" ) && action == "maximum_value" ) ||
                ( timed_chance_only && action != "chance_numerator" &&
                  action != "chance_denominator" && action != "tick" ) ) {
                throw std::runtime_error( "unsupported effect modifier kind or action" );
            }
            effect_type_definition_data::modifier_data value;
            value.base = options.get_or( "base", 0.0 );
            value.per_intensity = options.get_or( "per_intensity", 0.0 );
            value.resisted_base = options.get_or( "resisted_base", 0.0 );
            value.resisted_per_intensity = options.get_or( "resisted_per_intensity", 0.0 );
            if( !std::isfinite( value.base ) || !std::isfinite( value.per_intensity ) ||
                !std::isfinite( value.resisted_base ) || !std::isfinite( value.resisted_per_intensity ) ) {
                throw std::runtime_error( "effect modifier values must be finite" );
            }
            definition->modifiers[ { effect->second, stat ? mod_action::MIN : found->second }] = value;
            return *this;
        }

        effect_type_definition_handle &vitamin( const std::string &id, const sol::table &options ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() ) {
                throw std::invalid_argument( "effect vitamin id cannot be empty" );
            }
            const auto native_int = []( const sol::object & value ) -> int {
                if( !value.is<double>() ) {
                throw std::invalid_argument( "effect vitamin rates and ticks require integers" );
                }
                const double number = value.as<double>();
                if( number != std::trunc( number ) || number < std::numeric_limits<int>::min() ||
                    number > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( "effect vitamin rates and ticks require native integers" );
                }
                return static_cast<int>( number );
            };
            const auto read_rates = [&]( const sol::object & row ) {
                const sol::table range = row.as<sol::table>();
                return std::make_pair( native_int( range.get<sol::object>( "minimum" ) ),
                                       native_int( range.get<sol::object>( "maximum" ) ) );
            };
            const auto read_tick = [&]( const sol::object & value ) {
                const int turns = native_int( value );
                if( turns <= 0 ) {
                    throw std::invalid_argument( "effect vitamin tick must be positive" );
                }
                return time_duration::from_turns( turns );
            };
            const auto read_absorption = []( const sol::object & value ) {
                const double factor = value.as<double>();
                if( !std::isfinite( factor ) || std::abs( factor ) > std::numeric_limits<float>::max() ) {
                    throw std::invalid_argument( "effect vitamin absorption requires a finite native float" );
                }
                return static_cast<float>( factor );
            };
            const auto read_series = [&]( const char *key, auto & result, const auto & read_value ) {
                const auto values = options.get<sol::optional<sol::table>>( key );
                if( values ) {
                    const std::size_t count = require_dense_array( *values, key, 0, 4096 );
                    result.clear();
                    result.reserve( count );
                    for( std::size_t index = 1; index <= count; ++index ) {
                        result.push_back( read_value( values->raw_get<sol::object>( index ) ) );
                    }
                }
            };

            vitamin_rate_effect entry;
            entry.vitamin = vitamin_id( id );
            read_series( "rates", entry.rate, read_rates );
            read_series( "tick_turns", entry.tick, read_tick );
            read_series( "absorption", entry.absorb_mult, read_absorption );
            entry.red_rate = entry.rate;
            entry.red_tick = entry.tick;
            entry.red_absorb_mult = entry.absorb_mult;
            read_series( "resisted_rates", entry.red_rate, read_rates );
            read_series( "resisted_tick_turns", entry.red_tick, read_tick );
            read_series( "resisted_absorption", entry.red_absorb_mult, read_absorption );
            definition->vitamin_modifiers.push_back( std::move( entry ) );
            return *this;
        }

        effect_type_definition_handle &limb_score( const std::string &id, const sol::table &options ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() ) {
                throw std::invalid_argument( "effect limb score id cannot be empty" );
            }
            const auto read_float = [&]( const char *key, float fallback ) {
                const double value = options.get_or( key, static_cast<double>( fallback ) );
                if( !std::isfinite( value ) || std::abs( value ) > std::numeric_limits<float>::max() ) {
                    throw std::invalid_argument( "effect limb score modifiers require finite native floats" );
                }
                return static_cast<float>( value );
            };
            const float multiplier = read_float( "multiplier", 1.0f );
            const float scaling = read_float( "per_intensity", 0.0f );
            definition->limb_score_modifiers.push_back( {
                limb_score_id( id ), multiplier, read_float( "resisted_multiplier", multiplier ),
                scaling, read_float( "resisted_per_intensity", scaling )
            } );
            return *this;
        }

        effect_type_definition_handle &on_hit_effect_duration( const std::string &id, double multiplier,
                sol::optional<bool> same_body_part ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() || !std::isfinite( multiplier ) ||
                std::abs( multiplier ) > std::numeric_limits<float>::max() ) {
                throw std::invalid_argument( "effect duration scaling requires an id and finite native multiplier" );
            }
            definition->duration_modifiers.push_back( {
                efftype_id( id ), static_cast<float>( multiplier ), same_body_part.value_or( false )
            } );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "effect type" );
            return definition->id;
        }

    private:
        static std::pair<int, int> checked_death_chance( std::int64_t numerator,
                std::int64_t denominator ) {
            if( numerator < std::numeric_limits<int>::min() ||
                numerator > std::numeric_limits<int>::max() || denominator <= 0 ||
                denominator > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( "effect death chance requires a native numerator and positive denominator" );
            }
            return { static_cast<int>( numerator ), static_cast<int>( denominator ) };
        }

        effect_type_definition_handle &append_effect_reference(
            std::vector<effect_type_definition_data::effect_reference> &target,
            const std::string &id, bool optional ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() ) {
                throw std::invalid_argument( "referenced effect id cannot be empty" );
            }
            target.push_back( { id, optional } );
            return *this;
        }

        effect_type_definition_handle &append_rated_message(
            std::vector<std::pair<authored_text, game_message_type>> &target, const sol::object &text,
            std::string_view rating_name, const std::string &label ) {
            require_building_handle( token, *definition, "effect type" );
            const auto rating = effect_message_ratings.find( rating_name );
            if( rating == effect_message_ratings.end() ) {
                throw std::runtime_error( label + " requires a valid rating" );
            }
            target.emplace_back( read_singular_text( text, {}, label ), rating->second );
            return *this;
        }

        effect_type_definition_handle &append_text( std::vector<authored_text> &target,
                const sol::object &text, const std::string &label ) {
            require_building_handle( token, *definition, "effect type" );
            authored_text parsed = read_singular_text( text, {}, label );
            target.push_back( std::move( parsed ) );
            return *this;
        }

        effect_type_definition_handle &insert_id( std::set<std::string> &target,
                const std::string &id, const std::string_view label ) {
            require_building_handle( token, *definition, "effect type" );
            if( id.empty() ) {
                throw std::runtime_error( std::string( label ) + " cannot be empty" );
            }
            target.insert( id );
            return *this;
        }
};

struct monster_attack_definition_handle {
    std::shared_ptr<monster_attack_definition_data> definition;
    std::shared_ptr<owner_token> token;

    monster_attack_definition_handle &policy( const std::string &handler ) {
        require_building_handle( token, *definition, "monster attack" );
        if( handler.empty() ) {
            throw std::runtime_error( "monster attack policy cannot be empty" );
        }
        definition->handler = handler;
        return *this;
    }

    monster_attack_definition_handle &melee( const sol::table &options ) {
        require_building_handle( token, *definition, "monster attack" );
        monster_melee_definition melee{};
        melee.move_cost = options.get_or<std::int64_t>( "move_cost", 100 );
        melee.minimum_hit_size = options.get_or<std::int64_t>( "minimum_hit_size", -1 );
        melee.dodgeable = options.get_or( "dodgeable", true );
        melee.blockable = options.get_or( "blockable", true );
        if( const auto damage = options.get<sol::optional<sol::table>>( "damage" ) ) {
            melee.damage.emplace();
            const std::size_t count = require_dense_array( *damage, "monster melee damage", 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table unit = damage->get<sol::table>( index );
                melee.damage->push_back( {
                    unit.get_or( "type", std::string() ), unit.get_or( "amount", 0.0 ),
                    unit.get_or( "armor_penetration", 0.0 ), unit.get_or( "armor_multiplier", 1.0 )
                } );
            }
        }
        for( std::size_t index = 0; index < melee_message_fields.size(); ++index ) {
            const char *key = melee_message_fields[index].first;
            const sol::object value = options[key];
            if( value.valid() && value.get_type() != sol::type::nil ) {
                melee.messages[index] = read_singular_text( value, {}, key );
            }
        }
        definition->melee = std::move( melee );
        return *this;
    }

    monster_attack_definition_handle &on_hit( const std::string &handler ) {
        require_building_handle( token, *definition, "monster attack" );
        if( handler.empty() ) {
            throw std::runtime_error( "monster attack hit handler cannot be empty" );
        }
        definition->hit_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "monster attack" );
        return definition->id;
    }
};

struct weakpoint_set_definition_handle {
        using damage_value_map = std::map<std::string, double>;

        std::shared_ptr<weakpoint_set_definition_data> definition;
        std::shared_ptr<owner_token> token;

        weakpoint_set_definition_handle &weakpoint( const sol::table &options ) {
            require_building_handle( token, *definition, "weakpoint set" );
            weakpoint_definition_data value;
            value.id = options.get_or( "id", std::string() );
            value.name = read_text_option( options, "name", {}, "weakpoint name" );
            value.coverage = options.get_or( "coverage", 100.0 );
            value.good = options.get_or( "good", true );
            value.head = options.get_or( "head", false );
            if( value.id.empty() || std::any_of(
                    definition->weakpoints.begin(), definition->weakpoints.end(),
            [&value]( const weakpoint_definition_data & existing ) {
            return existing.id == value.id;
        } ) ) {
                throw std::runtime_error( "weakpoint needs a unique non-empty id" );
            }
            definition->weakpoints.push_back( std::move( value ) );
            return *this;
        }

        weakpoint_set_definition_handle &armor_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.armor_multipliers;
            }, "armor multiplier" );
        }

        weakpoint_set_definition_handle &armor_penalty(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.armor_penalties;
            }, "armor penalty" );
        }

        weakpoint_set_definition_handle &damage_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.damage_multipliers;
            }, "damage multiplier" );
        }

        weakpoint_set_definition_handle &critical_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.critical_multipliers;
            }, "critical multiplier" );
        }

        weakpoint_set_definition_handle &effect( const std::string &weakpoint_id,
                const sol::table &options ) {
            require_building_handle( token, *definition, "weakpoint set" );
            weakpoint_effect_definition_data value;
            value.effect = options.get_or( "effect", std::string() );
            value.chance = options.get_or( "chance", 100.0 );
            value.permanent = options.get_or( "permanent", false );
            value.duration_min_turns = options.get_or<std::int64_t>(
                                           "duration_min_turns", 0 );
            value.duration_max_turns = options.get_or<std::int64_t>(
                                           "duration_max_turns", value.duration_min_turns );
            value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
            value.intensity_max = options.get_or<std::int64_t>(
                                      "intensity_max", value.intensity_min );
            value.damage_required_min = options.get_or( "damage_required_min", 0.0 );
            value.damage_required_max = options.get_or(
                                            "damage_required_max", 100.0 );
            value.message = read_text_option( options, "message", {},
                                              "weakpoint effect message" );
            value.handler = options.get_or(
                                "on_apply",
                                options.get_or( "handler", std::string() ) );
            require_weakpoint( weakpoint_id ).effects.push_back( std::move( value ) );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "weakpoint set" );
            return definition->id;
        }

    private:
        weakpoint_definition_data &require_weakpoint( const std::string &id ) {
            const auto found = std::find_if(
                                   definition->weakpoints.begin(), definition->weakpoints.end(),
            [&id]( const weakpoint_definition_data & point ) {
                return point.id == id;
            } );
            if( found == definition->weakpoints.end() ) {
                throw std::runtime_error(
                    "weakpoint metadata requires an id staged earlier on this definition" );
            }
            return *found;
        }

        template<typename Select>
        weakpoint_set_definition_handle &set_damage_value(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value, Select select, const std::string_view label ) {
            require_building_handle( token, *definition, "weakpoint set" );
            if( damage_type.empty() || !std::isfinite( value ) ) {
                throw std::runtime_error( "weakpoint " + std::string( label ) +
                                          " needs a damage type and finite value" );
            }
            select( require_weakpoint( weakpoint_id ) )[damage_type] = value;
            return *this;
        }
};

struct sub_body_part_definition_handle {
    std::shared_ptr<sub_body_part_definition_data> definition;
    std::shared_ptr<owner_token> token;

    sub_body_part_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "sub-body-part name", "sub body part" );
        return *this;
    }

    sub_body_part_definition_handle &plural_name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->plural_name, value,
                           "sub-body-part plural name", "sub body part" );
        return *this;
    }

    sub_body_part_definition_handle &location_under( const std::string &id ) {
        require_building_handle( token, *definition, "sub body part" );
        if( id.empty() ) {
            throw std::runtime_error( "sub-body-part lower location cannot be empty" );
        }
        if( !definition->locations_under ) {
            definition->locations_under.emplace();
        }
        definition->locations_under->push_back( id );
        return *this;
    }

    sub_body_part_definition_handle &unarmed_damage( const std::string &damage_type,
            const double amount ) {
        require_building_handle( token, *definition, "sub body part" );
        if( damage_type.empty() || !std::isfinite( amount ) ) {
            throw std::runtime_error( "sub-body-part unarmed damage is invalid" );
        }
        definition->unarmed_damage[damage_type] = amount;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "sub body part" );
        return definition->id;
    }
};

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_A_H

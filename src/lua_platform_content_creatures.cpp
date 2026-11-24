#include "lua_platform_content_creatures.h"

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

struct body_part_definition_handle {
        std::shared_ptr<body_part_definition_data> definition;
        std::shared_ptr<owner_token> token;

        body_part_definition_handle &name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->name, value,
                               "body-part name", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_name, value,
                               "body-part plural name", "body part" );
            return *this;
        }

        body_part_definition_handle &accusative( const sol::object &value ) {
            set_authored_text( token, *definition, definition->accusative, value,
                               "body-part accusative", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_accusative( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_accusative, value,
                               "body-part plural accusative", "body part" );
            return *this;
        }

        body_part_definition_handle &heading( const sol::object &value ) {
            set_authored_text( token, *definition, definition->heading, value,
                               "body-part heading", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_heading( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_heading, value,
                               "body-part plural heading", "body part" );
            return *this;
        }

        body_part_definition_handle &encumbrance_text( const sol::object &value ) {
            set_authored_text( token, *definition, definition->encumbrance_text, value,
                               "body-part encumbrance text", "body part" );
            return *this;
        }

        body_part_definition_handle &hp_bar_text( const sol::object &value ) {
            set_authored_text( token, *definition, definition->hp_bar_text, value,
                               "body-part HP bar text", "body part" );
            return *this;
        }

        body_part_definition_handle &sub_part( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            if( id.empty() ) {
                throw std::runtime_error( "body-part sub location cannot be empty" );
            }
            definition->sub_parts.push_back( id );
            return *this;
        }

        body_part_definition_handle &limb_type( const std::string &kind,
                                                const sol::optional<double> &weight ) {
            require_building_handle( token, *definition, "body part" );
            const double value = weight.value_or( 1.0 );
            if( kind.empty() || !std::isfinite( value ) || value < 0.0 ) {
                throw std::runtime_error( "body-part limb type is invalid" );
            }
            const auto existing = std::find_if( definition->limb_types.begin(),
            definition->limb_types.end(), [&kind]( const auto & entry ) {
                return entry.first == kind;
            } );
            if( existing == definition->limb_types.end() ) {
                definition->limb_types.emplace_back( kind, value );
            } else {
                existing->second = value;
            }
            return *this;
        }

        body_part_definition_handle &armor( const std::string &damage_type,
                                            const double amount ) {
            return set_damage( definition->armor, damage_type, amount, "armor" );
        }

        body_part_definition_handle &unarmed_damage( const std::string &damage_type,
                const double amount, const sol::optional<double> &armor_penetration ) {
            require_building_handle( token, *definition, "body part" );
            const double penetration = armor_penetration.value_or( 0.0 );
            if( damage_type.empty() || !std::isfinite( amount ) ||
                !std::isfinite( penetration ) || penetration < 0.0 ) {
                throw std::runtime_error( "body-part unarmed damage is invalid" );
            }
            const damage_type_id type( damage_type );
            const damage_unit damage( type, static_cast<float>( amount ),
                                      static_cast<float>( penetration ) );
            const auto found = std::find_if( definition->unarmed_damage.begin(),
            definition->unarmed_damage.end(), [&type]( const damage_unit & entry ) {
                return entry.type == type;
            } );
            if( found == definition->unarmed_damage.end() ) {
                definition->unarmed_damage.push_back( damage );
            } else {
                *found = damage;
            }
            return *this;
        }

        body_part_definition_handle &conditional_flag( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            definition->conditional_flags.insert( id );
            return *this;
        }

        body_part_definition_handle &technique( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            definition->techniques.emplace( id );
            return *this;
        }

        body_part_definition_handle &weight_encumbrance( const std::int64_t milligrams,
                const int encumbrance ) {
            require_building_handle( token, *definition, "body part" );
            if( milligrams < 0 ) {
                throw std::runtime_error( "body-part encumbrance weight cannot be negative" );
            }
            definition->encumbrance_per_weight[units::from_milligram( milligrams )] = encumbrance;
            return *this;
        }

        body_part_definition_handle &hit_effect( const sol::table &options ) {
            require_building_handle( token, *definition, "body part" );
            bp_onhit_effect effect;
            effect.id = efftype_id( options.get<std::string>( "id" ) );
            effect.global = options.get_or( "global", false );
            effect.dtype = damage_type_id( options.get_or( "damage_type",
                damage_type_id::NULL_ID().str() ) );
            effect.dmg_threshold = options.get_or( "damage_threshold", 1 );
            effect.scale_increment = options.get_or( "scale_increment", 1.0f );
            effect.chance = options.get_or( "chance", 100 );
            effect.chance_dmg_scaling = options.get_or( "chance_scaling", 0.0f );
            effect.intensity = options.get_or( "intensity", 1 );
            effect.intensity_dmg_scaling = options.get_or( "intensity_scaling", 0.0f );
            effect.max_intensity = options.get_or( "max_intensity", INT_MAX );
            effect.duration = options.get_or( "duration", 1 );
            effect.duration_dmg_scaling = options.get_or( "duration_scaling", 0.0f );
            effect.max_duration = options.get_or( "max_duration", INT_MAX );
            definition->hit_effects.push_back( effect );
            return *this;
        }

        body_part_definition_handle &flag( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            if( id.empty() ) {
                throw std::runtime_error( "body-part flag cannot be empty" );
            }
            definition->flags.insert( id );
            return *this;
        }

        body_part_definition_handle &limb_score( const std::string &id,
                const double score, const sol::optional<double> &maximum ) {
            require_building_handle( token, *definition, "body part" );
            const double maximum_value = maximum.value_or( score );
            if( id.empty() || !std::isfinite( score ) || !std::isfinite( maximum_value ) ||
                maximum_value < score ) {
                throw std::runtime_error( "body-part limb score is invalid" );
            }
            definition->limb_scores[id] = { score, maximum_value };
            return *this;
        }

        body_part_definition_handle &quality( const std::string &id,
                                              const std::int64_t level,
                                              const sol::optional<double> &disable_fraction ) {
            require_building_handle( token, *definition, "body part" );
            definition->qualities.push_back( {
                id, level, disable_fraction.value_or( 0.0 )
            } );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "body part" );
            return definition->id;
        }

    private:
        body_part_definition_handle &set_damage( std::map<std::string, double> &target,
                const std::string &damage_type, const double amount,
                const std::string_view label ) {
            require_building_handle( token, *definition, "body part" );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "body-part " + std::string( label ) + " is invalid" );
            }
            target[damage_type] = amount;
            return *this;
        }
};

struct wound_type_definition_handle {
        std::shared_ptr<wound_type_definition_data> definition;
        std::shared_ptr<owner_token> token;

        wound_type_definition_handle &name( const sol::object &value ) {
            set_counted_name( token, *definition, definition->name, definition->plural_name,
                              value, "wound name", "wound" );
            return *this;
        }

        wound_type_definition_handle &plural_name( const std::string &value ) {
            set_counted_plural( token, *definition, definition->name, definition->plural_name,
                                value, "wound" );
            return *this;
        }

        wound_type_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "wound description", "wound" );
            return *this;
        }

        wound_type_definition_handle &damage_type( const std::string &id ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "damage type" );
            if( std::find( definition->damage_types.begin(), definition->damage_types.end(), id ) !=
                definition->damage_types.end() ) {
                throw std::runtime_error( "wound damage type must be unique" );
            }
            definition->damage_types.push_back( id );
            return *this;
        }

        wound_type_definition_handle &limb_score( const std::string &id,
                const double penalty ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "limb score" );
            if( !std::isfinite( penalty ) || penalty < 0.0 || penalty > 1.0 ||
                std::any_of( definition->limb_scores.begin(), definition->limb_scores.end(),
            [&id]( const wound_limb_score_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound limb score requires a unique id and finite 0..1 penalty" );
            }
            definition->limb_scores.push_back( { id, penalty } );
            return *this;
        }

        wound_type_definition_handle &progression( const std::string &id,
                const std::int64_t chance ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "progression wound" );
            if( id == definition->id || chance < 0 || chance > 100 ||
                std::any_of( definition->progressions.begin(), definition->progressions.end(),
            [&id]( const wound_progression_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound progression requires a unique non-self id and integer 0..100 chance" );
            }
            definition->progressions.push_back( { id, chance } );
            return *this;
        }

        wound_type_definition_handle &require_body_part_type( const std::string &kind ) {
            return body_part_type( kind, true );
        }

        wound_type_definition_handle &forbid_body_part_type( const std::string &kind ) {
            return body_part_type( kind, false );
        }

        std::string id() const {
            require_readable_handle( token, *definition, "wound" );
            return definition->id;
        }

    private:
        static void require_reference( const std::string_view id, const char *kind ) {
            if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( std::string( "wound " ) + kind +
                                          " id is invalid" );
            }
        }

        wound_type_definition_handle &body_part_type( const std::string &kind,
                const bool required ) {
            require_building_handle( token, *definition, "wound" );
            if( kind.empty() || kind.size() > 64 ||
                kind.find( '\0' ) != std::string::npos ||
                !io::string_to_enum_optional<bp_type>( kind ) ) {
                throw std::runtime_error( "wound body-part type is invalid" );
            }
            std::vector<std::string> &target = required ?
                                               definition->required_body_part_types :
                                               definition->forbidden_body_part_types;
            const std::vector<std::string> &opposite = required ?
                definition->forbidden_body_part_types :
                definition->required_body_part_types;
            if( std::find( target.begin(), target.end(), kind ) != target.end() ) {
                throw std::runtime_error( "wound body-part type must be unique" );
            }
            if( std::find( opposite.begin(), opposite.end(), kind ) != opposite.end() ) {
                throw std::runtime_error(
                    "wound cannot both require and forbid one body-part type" );
            }
            target.push_back( kind );
            return *this;
        }
};

struct wound_fix_definition_handle {
        std::shared_ptr<wound_fix_definition_data> definition;
        std::shared_ptr<owner_token> token;

        wound_fix_definition_handle &name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->name, value,
                               "wound-fix name", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "wound-fix description", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &success_message( const sol::object &value ) {
            set_authored_text( token, *definition, definition->success_message, value,
                               "wound-fix success message", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &skill( const std::string &id,
                                            const std::int64_t level ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "skill" );
            if( level < 0 || level > MAX_SKILL ||
                !definition->skills.emplace( id, level ).second ) {
                throw std::runtime_error(
                    "wound-fix skill requires a unique id and level within the native range" );
            }
            return *this;
        }

        wound_fix_definition_handle &proficiency( const std::string &id,
                const double multiplier, const bool mandatory ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "proficiency" );
            if( !std::isfinite( multiplier ) || multiplier <= 0.0 ||
                multiplier > std::numeric_limits<float>::max() ||
                static_cast<float>( multiplier ) <= 0.0f ||
                std::any_of( definition->proficiencies.begin(), definition->proficiencies.end(),
            [&id]( const wound_fix_proficiency_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound-fix proficiency requires a unique id and positive finite multiplier" );
            }
            definition->proficiencies.push_back( { id, multiplier, mandatory } );
            return *this;
        }

        wound_fix_definition_handle &removes( const std::string &id ) {
            return wound_reference( id, true );
        }

        wound_fix_definition_handle &adds( const std::string &id ) {
            return wound_reference( id, false );
        }

        wound_fix_definition_handle &requires( const std::string &id,
                                               const std::int64_t count ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "requirement" );
            if( count <= 0 || count > std::numeric_limits<int>::max() ||
                std::any_of( definition->requirements.begin(), definition->requirements.end(),
            [&id]( const wound_fix_requirement_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound-fix requirement requires a unique id and positive native count" );
            }
            definition->requirements.push_back( { id, count } );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "wound fix" );
            return definition->id;
        }

    private:
        static void require_reference( const std::string_view id, const char *kind ) {
            if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( std::string( "wound-fix " ) + kind +
                                          " id is invalid" );
            }
        }

        wound_fix_definition_handle &wound_reference( const std::string &id,
                const bool removed ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "wound" );
            std::set<std::string> &target = removed ? definition->wounds_removed :
                                            definition->wounds_added;
            const std::set<std::string> &opposite = removed ? definition->wounds_added :
                                                    definition->wounds_removed;
            if( opposite.count( id ) != 0 ) {
                throw std::runtime_error(
                    "wound fix cannot both remove and add one wound type" );
            }
            if( !target.insert( id ).second ) {
                throw std::runtime_error( "wound-fix wound reference must be unique" );
            }
            return *this;
        }
};

struct anatomy_definition_handle {
    std::shared_ptr<anatomy_definition_data> definition;
    std::shared_ptr<owner_token> token;

    anatomy_definition_handle &part( const std::string &id ) {
        require_building_handle( token, *definition, "anatomy" );
        if( id.empty() || std::find( definition->parts.begin(),
                                     definition->parts.end(), id ) != definition->parts.end() ) {
            throw std::runtime_error( "anatomy part needs a unique non-empty id" );
        }
        definition->parts.push_back( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "anatomy" );
        return definition->id;
    }
};

struct body_graph_definition_handle {
    std::shared_ptr<body_graph_definition_data> definition;
    std::shared_ptr<owner_token> token;

    body_graph_definition_handle &row( const std::string &value,
                                       const sol::optional<std::string> &fill ) {
        require_building_handle( token, *definition, "body graph" );
        if( value.empty() ) {
            throw std::runtime_error( "body-graph row cannot be empty" );
        }
        definition->rows.push_back( value );
        if( fill ) {
            if( definition->fill_rows.size() + 1 != definition->rows.size() ) {
                throw std::runtime_error(
                    "body-graph fill rows must be supplied for every row" );
            }
            definition->fill_rows.push_back( *fill );
        } else if( !definition->fill_rows.empty() ) {
            throw std::runtime_error(
                "body-graph fill rows must be supplied for every row" );
        }
        return *this;
    }

    body_graph_definition_handle &part( const std::string &symbol,
                                        const sol::table &options ) {
        require_building_handle( token, *definition, "body graph" );
        body_graph_part_definition_data value;
        value.symbol = symbol;
        value.nested_graph = options.get_or( "nested_graph", std::string() );
        value.selected_color = options.get_or(
                                   "selected_color", std::string( "white" ) );
        value.display_symbol = options.get_or( "display_symbol", std::string() );
        const auto read_ids = []( const sol::optional<sol::table> &source,
        const std::string_view label ) {
            std::vector<std::string> ids;
            if( !source ) {
                return ids;
            }
            const std::size_t count = require_dense_array( *source, label, 0, 256 );
            ids.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object raw = source->raw_get<sol::object>( index );
                if( raw.get_type() != sol::type::string ) {
                    throw std::invalid_argument( std::string( label ) +
                                                 " must contain strings" );
                }
                ids.push_back( raw.as<std::string>() );
            }
            return ids;
        };
        value.body_parts = read_ids(
                               options.get<sol::optional<sol::table>>( "body_parts" ),
                               "body graph body parts" );
        value.sub_body_parts = read_ids(
                                   options.get<sol::optional<sol::table>>( "sub_body_parts" ),
                                   "body graph sub body parts" );
        if( symbol.empty() || std::any_of( definition->parts.begin(),
                                           definition->parts.end(),
        [&symbol]( const body_graph_part_definition_data & existing ) {
        return existing.symbol == symbol;
    } ) ) {
            throw std::runtime_error( "body-graph part needs a unique symbol" );
        }
        definition->parts.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "body graph" );
        return definition->id;
    }
};

struct monster_definition_handle {
        std::shared_ptr<monster_definition_data> definition;
        std::shared_ptr<owner_token> token;

        monster_definition_handle &name( const sol::object &value ) {
            set_counted_name( token, *definition, definition->name, definition->plural_name,
                              value, "monster name", "monster" );
            definition->authored_options.insert( "name" );
            return *this;
        }

        monster_definition_handle &plural_name( const std::string &value ) {
            set_counted_plural( token, *definition, definition->name, definition->plural_name,
                                value, "monster" );
            return *this;
        }

        monster_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "monster description", "monster" );
            definition->authored_options.insert( "description" );
            return *this;
        }

        monster_definition_handle &material( const std::string &id,
                                             const sol::optional<std::int64_t> &portions ) {
            require_building_handle( token, *definition, "monster" );
            const std::int64_t value = portions.value_or( 1 );
            if( id.empty() || value <= 0 ) {
                throw std::runtime_error( "monster material needs an id and positive portions" );
            }
            definition->materials[id] = value;
            return *this;
        }

        monster_definition_handle &species( const std::string &id ) {
            return insert_id( definition->species, id, "species" );
        }

        monster_definition_handle &category( const std::string &id ) {
            return insert_id( definition->categories, id, "category" );
        }

        monster_definition_handle &flag( const std::string &id ) {
            return insert_id( definition->flags, id, "flag" );
        }

        monster_definition_handle &armor( const std::string &damage_type,
                                          const double amount ) {
            require_building_handle( token, *definition, "monster" );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "monster armor is invalid" );
            }
            definition->armor[damage_type] = amount;
            return *this;
        }

        monster_definition_handle &melee_damage(
            const std::string &damage_type, const double amount,
            const sol::optional<double> &armor_penetration ) {
            require_building_handle( token, *definition, "monster" );
            const double penetration = armor_penetration.value_or( 0.0 );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ||
                !std::isfinite( penetration ) || penetration < 0.0 ) {
                throw std::runtime_error( "monster melee damage is invalid" );
            }
            definition->melee_damage[damage_type] = { amount, penetration };
            return *this;
        }

        monster_definition_handle &attack( const std::string &id,
                                           const sol::optional<double> &cooldown ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::any_of( definition->attacks.begin(),
                                           definition->attacks.end(),
            [&id]( const monster_attack_reference_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error( "monster attack reference needs a unique id" );
            }
            monster_attack_reference_definition_data attack;
            attack.id = id;
            if( cooldown ) {
                attack.cooldown = *cooldown;
            }
            definition->attacks.push_back( std::move( attack ) );
            return *this;
        }

        monster_definition_handle &on_attack( const std::string &attack_id,
                                              const std::string &handler_id ) {
            require_building_handle( token, *definition, "monster" );
            if( attack_id.empty() || handler_id.empty() ) {
                throw std::runtime_error(
                    "monster attack callback needs attack and handler ids" );
            }
            definition->attack_handlers[attack_id] = handler_id;
            return *this;
        }

        monster_definition_handle &weakpoint_set( const std::string &id ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::find( definition->weakpoint_sets.begin(),
                                         definition->weakpoint_sets.end(), id ) !=
                definition->weakpoint_sets.end() ) {
                throw std::runtime_error( "monster weakpoint set needs a unique id" );
            }
            definition->weakpoint_sets.push_back( id );
            return *this;
        }

        monster_definition_handle &weakpoint_family(
            const std::string &proficiency,
            const sol::optional<sol::table> &options ) {
            require_building_handle( token, *definition, "monster" );
            ::weakpoint_family value;
            value.id = options ? options->get_or( "id", proficiency ) : proficiency;
            value.proficiency = proficiency_id( proficiency );
            if( proficiency.empty() || value.id.empty() ) {
                throw std::runtime_error( "monster weakpoint family needs an id and proficiency" );
            }
            if( options ) {
                const auto read_modifier = [&options]( const char *key ) -> std::optional<float> {
                    const sol::optional<double> modifier = options->get<sol::optional<double>>( key );
                    if( !modifier ) {
                        return std::nullopt;
                    }
                    if( !std::isfinite( *modifier ) ||
                        std::abs( *modifier ) > std::numeric_limits<float>::max() ) {
                        throw std::runtime_error( "monster weakpoint family modifier exceeds native range" );
                    }
                    return static_cast<float>( *modifier );
                };
                value.bonus = read_modifier( "bonus" );
                value.penalty = read_modifier( "penalty" );
            }
            auto &families = definition->weakpoint_families;
            families.erase( std::remove_if( families.begin(), families.end(),
            [&value]( const ::weakpoint_family & existing ) {
                return existing.id == value.id;
            } ), families.end() );
            families.push_back( std::move( value ) );
            return *this;
        }

        monster_definition_handle &emission( const std::string &id,
                                             const std::int64_t interval_turns ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || interval_turns <= 0 ) {
                throw std::runtime_error( "monster emission needs an id and positive interval" );
            }
            definition->emissions[id] = interval_turns;
            return *this;
        }

        monster_definition_handle &starting_ammo( const std::string &id,
                const std::int64_t amount ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || amount <= 0 ) {
                throw std::runtime_error( "monster starting ammo needs an id and positive amount" );
            }
            definition->starting_ammo[id] = amount;
            return *this;
        }

        monster_definition_handle &track_scent( const std::string &id ) {
            return insert_id( definition->tracked_scents, id, "tracked scent" );
        }

        monster_definition_handle &ignore_scent( const std::string &id ) {
            return insert_id( definition->ignored_scents, id, "ignored scent" );
        }

        monster_definition_handle &regeneration_modifier( const std::string &effect,
                const std::int64_t amount ) {
            require_building_handle( token, *definition, "monster" );
            if( effect.empty() || amount < std::numeric_limits<int>::min() ||
                amount > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "monster regeneration modifier is invalid" );
            }
            definition->regeneration_modifiers[effect] = amount;
            return *this;
        }

        monster_definition_handle &goal( const std::string &id ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::find( definition->goals.begin(), definition->goals.end(), id ) !=
                definition->goals.end() ) {
                throw std::runtime_error( "monster behavior goal needs a unique id" );
            }
            definition->goals.push_back( id );
            return *this;
        }

        monster_definition_handle &anger_trigger( const std::string &id ) {
            return insert_id( definition->anger_triggers, id, "anger trigger" );
        }

        monster_definition_handle &fear_trigger( const std::string &id ) {
            return insert_id( definition->fear_triggers, id, "fear trigger" );
        }

        monster_definition_handle &placate_trigger( const std::string &id ) {
            return insert_id( definition->placate_triggers, id, "placate trigger" );
        }

        monster_definition_handle &on_death( const std::string &handler_id ) {
            require_building_handle( token, *definition, "monster" );
            if( handler_id.empty() ) {
                throw std::runtime_error( "monster death handler id cannot be empty" );
            }
            definition->death_handler = handler_id;
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "monster" );
            return definition->id;
        }

    private:
        monster_definition_handle &insert_id( std::set<std::string> &target,
                                              const std::string &id, const std::string_view label ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() ) {
                throw std::runtime_error( "monster " + std::string( label ) +
                                          " cannot be empty" );
            }
            target.insert( id );
            return *this;
        }
};



// Original runtime handle block 2
struct field_type_definition_handle {
        std::shared_ptr<field_type_definition_data> definition;
        std::shared_ptr<owner_token> token;

        field_type_definition_handle &intensity( const sol::table &options ) {
            require_building_handle( token, *definition, "field type" );
            field_intensity_definition_data value;
            value.name = read_text_option( options, "name", {}, "field intensity name" );
            value.symbol = options.get_or( "symbol", std::string( "%" ) );
            value.color = options.get_or( "color", std::string( "white" ) );
            value.dangerous = options.get_or( "dangerous", false );
            value.transparent = options.get_or( "transparent", true );
            value.move_cost = options.get_or<std::int64_t>( "move_cost", 0 );
            value.upgrade_chance = options.get_or<std::int64_t>( "upgrade_chance", 0 );
            value.upgrade_duration_turns = options.get_or<std::int64_t>(
                                               "upgrade_duration_turns", 0 );
            value.light_emitted = options.get_or( "light_emitted", 0.0 );
            value.local_light_override = options.get_or( "local_light_override", -1.0 );
            value.translucency = options.get_or( "translucency", 0.0 );
            value.concentration = options.get_or<std::int64_t>( "concentration", 1 );
            value.convection_temperature_modifier = options.get_or<std::int64_t>(
                    "convection_temperature_modifier", 0 );
            value.scent_neutralization = options.get_or<std::int64_t>(
                                             "scent_neutralization", 0 );
            definition->intensity_levels.push_back( std::move( value ) );
            return *this;
        }

        field_type_definition_handle &effect( const std::int64_t intensity_index,
                                              const sol::table &options ) {
            require_building_handle( token, *definition, "field type" );
            if( intensity_index <= 0 ||
                static_cast<std::size_t>( intensity_index ) >
                definition->intensity_levels.size() ) {
                throw std::runtime_error( "field effect needs an existing one-based intensity" );
            }
            field_effect_definition_data value;
            value.effect = options.get_or( "effect", std::string() );
            value.duration_min_turns = options.get_or<std::int64_t>(
                                           "duration_min_turns", 0 );
            value.duration_max_turns = options.get_or<std::int64_t>(
                                           "duration_max_turns", value.duration_min_turns );
            value.intensity = options.get_or<std::int64_t>( "intensity", 1 );
            value.body_part = options.get_or( "body_part", std::string() );
            value.environmental = options.get_or( "environmental", true );
            value.message = read_text_option( options, "message", {}, "field effect message" );
            value.npc_message = read_text_option( options, "npc_message", {},
                                                  "field effect NPC message" );
            definition->intensity_levels[static_cast<std::size_t>( intensity_index - 1 )].
            effects.push_back( std::move( value ) );
            return *this;
        }

        field_type_definition_handle &immune_monster( const std::string &id ) {
            return insert_monster( definition->immune_monsters, id, "immune monster" );
        }

        field_type_definition_handle &block_monster( const std::string &id ) {
            return insert_monster( definition->blocked_monsters, id, "blocked monster" );
        }

        std::string id() const {
            require_readable_handle( token, *definition, "field type" );
            return definition->id;
        }

    private:
        field_type_definition_handle &insert_monster( std::set<std::string> &target,
                const std::string &id, const std::string_view label ) {
            require_building_handle( token, *definition, "field type" );
            if( id.empty() ) {
                throw std::runtime_error( std::string( label ) + " cannot be empty" );
            }
            target.insert( id );
            return *this;
        }
};

struct morale_type_definition_handle {
    std::shared_ptr<morale_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    morale_type_definition_handle &text( const sol::object &value ) {
        set_authored_text( token, *definition, definition->text, value,
                           "morale type text", "morale type" );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "morale type" );
        return definition->id;
    }
};

struct disease_type_definition_handle {
    std::shared_ptr<disease_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    disease_type_definition_handle &affected_body_part( const std::string &id ) {
        require_building_handle( token, *definition, "disease type" );
        if( id.empty() ) {
            throw std::runtime_error( "disease affected body-part id cannot be empty" );
        }
        definition->affected_body_parts.insert( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "disease type" );
        return definition->id;
    }
};

struct monster_flag_definition_handle {
    std::shared_ptr<monster_flag_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "monster flag" );
        return definition->id;
    }
};

struct species_definition_handle {
    std::shared_ptr<species_definition_data> definition;
    std::shared_ptr<owner_token> token;

    species_definition_handle &description( const sol::object &value ) {
        set_authored_text( token, *definition, definition->description, value,
                           "species description", "species" );
        return *this;
    }

    species_definition_handle &footsteps( const sol::object &value ) {
        set_authored_text( token, *definition, definition->footsteps, value,
                           "species footsteps", "species" );
        return *this;
    }

    species_definition_handle &flag( const std::string &id ) {
        require_building_handle( token, *definition, "species" );
        if( id.empty() ) {
            throw std::runtime_error( "species flag id cannot be empty" );
        }
        definition->flags.insert( id );
        return *this;
    }

    species_definition_handle &anger( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species anger trigger cannot be empty" );
        }
        definition->anger.insert( trigger );
        return *this;
    }

    species_definition_handle &fear( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species fear trigger cannot be empty" );
        }
        definition->fear.insert( trigger );
        return *this;
    }

    species_definition_handle &placate( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species placate trigger cannot be empty" );
        }
        definition->placate.insert( trigger );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "species" );
        return definition->id;
    }
};

struct emission_definition_handle {
    std::shared_ptr<emission_definition_data> definition;
    std::shared_ptr<owner_token> token;

    emission_definition_handle &profile( const std::string &handler_id ) {
        require_building_handle( token, *definition, "emission" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "emission profile handler id cannot be empty" );
        }
        definition->profile_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "emission" );
        return definition->id;
    }
};

struct monster_faction_definition_handle {
    std::shared_ptr<monster_faction_definition_data> definition;
    std::shared_ptr<owner_token> token;

    monster_faction_definition_handle &attitude( const std::string &kind,
            const std::string &target ) {
        require_building_handle( token, *definition, "monster faction" );
        if( target.empty() ) {
            throw std::runtime_error( "monster faction attitude target cannot be empty" );
        }
        if( kind != "by_mood" && kind != "neutral" &&
            kind != "friendly" && kind != "hate" ) {
            throw std::runtime_error( "monster faction attitude must be by_mood, neutral, friendly, or hate" );
        }
        definition->attitudes[target] = kind;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "monster faction" );
        return definition->id;
    }
};

struct mutation_type_definition_handle {
    std::shared_ptr<mutation_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "mutation type" );
        return definition->id;
    }
};

struct connect_group_definition_handle {
    std::shared_ptr<connect_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "connect group" );
        return definition->id;
    }
};

struct mutation_category_definition_handle {
    std::shared_ptr<mutation_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    mutation_category_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "mutation-category name", "mutation category" );
        return *this;
    }

    mutation_category_definition_handle &mutagen_message( const sol::object &value ) {
        set_authored_text( token, *definition, definition->mutagen_message, value,
                           "mutation-category mutagen message", "mutation category" );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mutation category" );
        return definition->id;
    }
};



// Original runtime handle block 3
struct mutation_definition_handle {
    std::shared_ptr<mutation_definition_data> definition;
    std::shared_ptr<owner_token> token;

    mutation_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "mutation name", "mutation" );
        return *this;
    }

    mutation_definition_handle &description( const sol::object &value ) {
        set_authored_text( token, *definition, definition->description, value,
                           "mutation description", "mutation" );
        return *this;
    }

    mutation_definition_handle &activation_message( const sol::object &value ) {
        set_authored_text( token, *definition, definition->activation_message, value,
                           "mutation activation message", "mutation" );
        return *this;
    }

    mutation_definition_handle &variant( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_variant_definition_data value;
        value.id = options.get_or( "id", std::string() );
        value.name = read_text_option( options, "name", {}, "mutation variant name" );
        value.description = read_text_option( options, "description", {},
                                              "mutation variant description" );
        value.append_description = options.get_or(
                                       "append_description", options.get_or( "append_desc", false ) );
        value.weight = options.get_or<std::int64_t>( "weight", 0 );
        definition->variants.push_back( std::move( value ) );
        return *this;
    }

    mutation_definition_handle &transform( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_transform_definition_data value;
        value.target = options.get_or( "target", std::string() );
        const sol::object message = options["message"];
        value.message = message.valid() && message.get_type() != sol::type::nil ?
                        read_singular_text( message, {}, "mutation transform message" ) :
                        read_text_option( options, "msg_transform", {},
                                          "mutation transform message" );
        value.active = options.get_or( "active", false );
        value.safe = options.get_or( "safe", false );
        value.moves = options.get_or<std::int64_t>( "moves", 0 );
        definition->transform = std::move( value );
        return *this;
    }

    mutation_definition_handle &personality( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_personality_definition_data value;
        value.min_aggression = options.get_or<std::int64_t>(
                                   "min_aggression", value.min_aggression );
        value.max_aggression = options.get_or<std::int64_t>(
                                   "max_aggression", value.max_aggression );
        value.min_bravery = options.get_or<std::int64_t>(
                                "min_bravery", value.min_bravery );
        value.max_bravery = options.get_or<std::int64_t>(
                                "max_bravery", value.max_bravery );
        value.min_collector = options.get_or<std::int64_t>(
                                  "min_collector", value.min_collector );
        value.max_collector = options.get_or<std::int64_t>(
                                  "max_collector", value.max_collector );
        value.min_altruism = options.get_or<std::int64_t>(
                                 "min_altruism", value.min_altruism );
        value.max_altruism = options.get_or<std::int64_t>(
                                 "max_altruism", value.max_altruism );
        definition->personality = value;
        return *this;
    }

    mutation_definition_handle &relationship( const std::string &kind,
            const std::string &id ) {
        require_building_handle( token, *definition, "mutation" );
        static const std::map<std::string, std::vector<std::string> mutation_definition_data::*>
        fields = {
            { "threshold_substitute", &mutation_definition_data::threshold_substitutes },
            { "ignored_by", &mutation_definition_data::ignored_by },
            { "empathize_with", &mutation_definition_data::empathize_with },
            { "no_empathize_with", &mutation_definition_data::no_empathize_with },
            { "can_only_eat", &mutation_definition_data::can_only_eat },
            { "can_only_heal_with", &mutation_definition_data::can_only_heal_with },
            { "can_heal_with", &mutation_definition_data::can_heal_with },
            { "allowed_category", &mutation_definition_data::allowed_categories },
            { "prereq", &mutation_definition_data::prereqs },
            { "prereq2", &mutation_definition_data::prereqs2 },
            { "threshold_requirement", &mutation_definition_data::threshold_requirements },
            { "cancel", &mutation_definition_data::cancels },
            { "replace_with", &mutation_definition_data::replacements },
            { "lead_to", &mutation_definition_data::additions },
            { "flag", &mutation_definition_data::flags },
            { "active_flag", &mutation_definition_data::active_flags },
            { "inactive_flag", &mutation_definition_data::inactive_flags },
            { "type", &mutation_definition_data::types },
            { "enchantment", &mutation_definition_data::enchantments },
            { "no_cbm_bodypart", &mutation_definition_data::no_cbm_bodyparts },
            { "category", &mutation_definition_data::categories },
            { "restricts_gear", &mutation_definition_data::restricts_gear },
            { "remove_rigid", &mutation_definition_data::remove_rigid },
            { "allowed_item_flag", &mutation_definition_data::allowed_item_flags },
            { "integrated_armor", &mutation_definition_data::integrated_armor },
            { "martial_art", &mutation_definition_data::initial_martial_arts }
        };
        const auto found = fields.find( kind );
        if( found == fields.end() ) {
            throw std::runtime_error( "unknown mutation relationship kind '" + kind + "'" );
        }
        ( definition.get()->*( found->second ) ).push_back( id );
        return *this;
    }

    mutation_definition_handle &integer_value( const std::string &kind,
            const std::string &id, const std::int64_t amount ) {
        require_building_handle( token, *definition, "mutation" );
        static const std::map<std::string,
               std::vector<std::pair<std::string, std::int64_t>> mutation_definition_data::*>
        fields = {
            { "quality", &mutation_definition_data::provided_qualities },
            { "vitamin_rate", &mutation_definition_data::vitamin_rates },
            { "monster_camera", &mutation_definition_data::monster_cameras },
            { "spell", &mutation_definition_data::learned_spells },
            { "craft_skill_bonus", &mutation_definition_data::craft_skill_bonuses },
            { "anger_relation", &mutation_definition_data::anger_relations },
            { "encumbrance_always", &mutation_definition_data::encumbrance_always },
            { "encumbrance_covered", &mutation_definition_data::encumbrance_covered },
            { "bionic_slot_bonus", &mutation_definition_data::bionic_slot_bonuses }
        };
        const auto found = fields.find( kind );
        if( found == fields.end() ) {
            throw std::runtime_error( "unknown mutation integer-value kind '" + kind + "'" );
        }
        ( definition.get()->*( found->second ) ).emplace_back( id, amount );
        return *this;
    }

    mutation_definition_handle &decimal_value( const std::string &kind,
            const std::string &id, const double amount ) {
        require_building_handle( token, *definition, "mutation" );
        if( kind == "lumination" ) {
            definition->lumination.emplace_back( id, amount );
        } else if( kind == "encumbrance_multiplier" ) {
            definition->encumbrance_multipliers.emplace_back( id, amount );
        } else {
            throw std::runtime_error( "unknown mutation decimal-value kind '" + kind + "'" );
        }
        return *this;
    }

    mutation_definition_handle &vitamin_absorption( const std::string &material,
            const std::string &vitamin, const double multiplier ) {
        require_building_handle( token, *definition, "mutation" );
        definition->vitamin_absorption.emplace_back( material, vitamin, multiplier );
        return *this;
    }

    mutation_definition_handle &wet_protection( const std::string &bodypart,
            const std::int64_t ignored, const std::int64_t neutral,
            const std::int64_t good ) {
        require_building_handle( token, *definition, "mutation" );
        definition->wet_protection.push_back( { bodypart, ignored, neutral, good } );
        return *this;
    }

    mutation_definition_handle &armor( const std::string &bodypart,
                                       const std::string &damage_type,
                                       const double amount ) {
        require_building_handle( token, *definition, "mutation" );
        definition->armor.push_back( { bodypart, damage_type, amount } );
        return *this;
    }

    static mutation_damage_definition_data parse_damage( const sol::table &options ) {
        mutation_damage_definition_data damage;
        damage.damage_type = options.get_or(
                                 "damage_type", options.get_or( "type", std::string() ) );
        damage.amount = options.get_or( "amount", 0.0 );
        damage.armor_penetration = options.get_or(
                                       "armor_penetration", options.get_or( "arpen", 0.0 ) );
        damage.armor_penetration_multiplier = options.get_or(
                "armor_penetration_multiplier", options.get_or( "arpen_mult", 1.0 ) );
        damage.damage_multiplier = options.get_or(
                                       "damage_multiplier", options.get_or( "damage_mult", 1.0 ) );
        damage.unconditional_armor_penetration_multiplier = options.get_or(
                "unconditional_armor_penetration_multiplier",
                options.get_or( "unc_arpen_mult", 1.0 ) );
        damage.unconditional_damage_multiplier = options.get_or(
                "unconditional_damage_multiplier", options.get_or( "unc_damage_mult", 1.0 ) );
        return damage;
    }

    mutation_definition_handle &attack( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_attack_definition_data attack;
        attack.player_message = read_text_option_with_alias( options, "player_message",
            "attack_text_u", {}, "mutation attack player message" );
        attack.npc_message = read_text_option_with_alias( options, "npc_message",
            "attack_text_npc", {}, "mutation attack NPC message" );
        attack.bodypart = options.get_or(
                              "bodypart", options.get_or( "body_part", std::string() ) );
        attack.chance = options.get_or<std::int64_t>( "chance", 0 );
        attack.hardcoded = options.get_or(
                               "hardcoded", options.get_or( "hardcoded_effect", false ) );
        const auto read_strings = [&options]( const char *key, std::vector<std::string> &result ) {
            const sol::optional<sol::table> values =
                options.get<sol::optional<sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array(
                                          *values, std::string( "mutation attack " ) + key, 0, 256 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = values->raw_get<sol::object>( index );
                if( !value.is<std::string>() ) {
                    throw std::runtime_error( "mutation attack id lists require strings" );
                }
                result.push_back( value.as<std::string>() );
            }
        };
        read_strings( "required_mutations", attack.required_mutations );
        read_strings( "blocker_mutations", attack.blocker_mutations );
        const auto read_damage = [&options]( const char *key,
        std::vector<mutation_damage_definition_data> &result ) {
            const sol::optional<sol::table> values =
                options.get<sol::optional<sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array(
                                          *values, std::string( "mutation attack " ) + key, 0, 64 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = values->raw_get<sol::object>( index );
                if( !value.is<sol::table>() ) {
                    throw std::runtime_error( "mutation attack damage requires tables" );
                }
                result.push_back( parse_damage( value.as<sol::table>() ) );
            }
        };
        read_damage( "base_damage", attack.base_damage );
        read_damage( "strength_damage", attack.strength_damage );
        definition->attacks.push_back( std::move( attack ) );
        return *this;
    }

    mutation_definition_handle &reflex( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        std::vector<mutation_reflex_definition_data> group;
        const sol::optional<sol::table> entries =
            options.get<sol::optional<sol::table>>( "conditions" );
        const sol::table source = entries ? *entries : options;
        const std::size_t count = require_dense_array(
                                      source, "mutation reflex conditions", 1, 64 );
        group.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object object = source.raw_get<sol::object>( index );
            if( !object.is<sol::table>() ) {
                throw std::runtime_error( "mutation reflex conditions require tables" );
            }
            const sol::table entry = object.as<sol::table>();
            mutation_reflex_definition_data condition;
            condition.handler = entry.get_or(
                                    "handler", entry.get_or( "condition", std::string() ) );
            condition.message_on = read_text_option_with_alias( entry, "message_on", "msg_on", {},
                "mutation reflex activation message" );
            condition.message_on_type = entry.get_or(
                                            "message_on_type", entry.get_or( "msg_on_type", std::string( "neutral" ) ) );
            condition.message_off = read_text_option_with_alias( entry, "message_off", "msg_off", {},
                "mutation reflex deactivation message" );
            condition.message_off_type = entry.get_or(
                                             "message_off_type", entry.get_or( "msg_off_type", std::string( "neutral" ) ) );
            group.push_back( std::move( condition ) );
        }
        definition->reflex_triggers.push_back( std::move( group ) );
        return *this;
    }

    mutation_definition_handle &comfort( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_comfort_definition_data value;
        value.conditions_or = options.get_or( "conditions_or", false );
        value.base_comfort = options.get_or<std::int64_t>( "base_comfort", 0 );
        value.add_human_comfort = options.get_or( "add_human_comfort", false );
        value.use_better_comfort = options.get_or( "use_better_comfort", false );
        value.add_sleep_aids = options.get_or( "add_sleep_aids", false );
        value.try_message = read_text_option( options, "try_message", {},
                                              "mutation comfort try message" );
        value.try_message_type = options.get_or( "try_message_type", std::string( "neutral" ) );
        value.hint_message = read_text_option( options, "hint_message", {},
                                               "mutation comfort hint message" );
        value.hint_message_type = options.get_or( "hint_message_type", std::string( "neutral" ) );
        value.sleep_message = read_text_option( options, "sleep_message", {},
                                                "mutation comfort sleep message" );
        value.sleep_message_type = options.get_or( "sleep_message_type", std::string( "neutral" ) );
        if( const sol::optional<sol::table> conditions =
                options.get<sol::optional<sol::table>>( "conditions" ) ) {
            const std::size_t count = require_dense_array(
                                          *conditions, "mutation comfort conditions", 0, 64 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object object = conditions->raw_get<sol::object>( index );
                if( !object.is<sol::table>() ) {
                    throw std::runtime_error( "mutation comfort conditions require tables" );
                }
                const sol::table condition = object.as<sol::table>();
                mutation_comfort_condition_definition_data parsed;
                parsed.type = condition.get_or( "type", std::string() );
                parsed.id = condition.get_or( "id", std::string() );
                parsed.flag = condition.get_or( "flag", std::string() );
                parsed.intensity = condition.get_or<std::int64_t>( "intensity", 1 );
                parsed.active = condition.get_or( "active", false );
                parsed.invert = condition.get_or( "invert", false );
                value.conditions.push_back( std::move( parsed ) );
            }
        }
        definition->comfort.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mutation" );
        return definition->id;
    }
};


} // namespace cata::lua_platform::creatures_detail

namespace cata::lua_platform
{

creatures_content_transaction::creatures_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{}

creatures_content_transaction::~creatures_content_transaction() = default;

void creatures_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    ccb.new_usertype<behavior_definition_handle>(
        "BehaviorDefinition", sol::no_constructor,
        "id", sol::property( &behavior_definition_handle::id ),
        "child", &behavior_definition_handle::child,
        "when", &behavior_definition_handle::when,
        "when_native", &behavior_definition_handle::when_native,
        "score", &behavior_definition_handle::score,
        "score_native", &behavior_definition_handle::score_native );
    ccb.new_usertype<effect_type_definition_handle>(
        "EffectTypeDefinition", sol::no_constructor,
        "id", sol::property( &effect_type_definition_handle::id ),
        "name", &effect_type_definition_handle::name,
        "description", &effect_type_definition_handle::description,
        "reduced_description", &effect_type_definition_handle::reduced_description,
        "apply_message", &effect_type_definition_handle::apply_message,
        "decay_message", &effect_type_definition_handle::decay_message,
        "miss_message", &effect_type_definition_handle::miss_message,
        "flag", &effect_type_definition_handle::flag,
        "immune_character_flag", &effect_type_definition_handle::immune_character_flag,
        "immune_bodypart_flag", &effect_type_definition_handle::immune_bodypart_flag,
        "resist_trait", &effect_type_definition_handle::resist_trait,
        "resist_effect", &effect_type_definition_handle::resist_effect,
        "resist_optional_effect", &effect_type_definition_handle::resist_optional_effect,
        "removes_effect", &effect_type_definition_handle::removes_effect,
        "removes_optional_effect", &effect_type_definition_handle::removes_optional_effect,
        "blocks_effect", &effect_type_definition_handle::blocks_effect,
        "blocks_optional_effect", &effect_type_definition_handle::blocks_optional_effect,
        "death_chance", &effect_type_definition_handle::death_chance,
        "monster_death_chance", &effect_type_definition_handle::monster_death_chance,
        "modifier", &effect_type_definition_handle::modifier,
        "vitamin", &effect_type_definition_handle::vitamin,
        "limb_score", &effect_type_definition_handle::limb_score,
        "on_hit_effect_duration", &effect_type_definition_handle::on_hit_effect_duration,
        "enchantment", &effect_type_definition_handle::enchantment );
    ccb.new_usertype<monster_attack_definition_handle>(
        "MonsterAttackDefinition", sol::no_constructor,
        "id", sol::property( &monster_attack_definition_handle::id ),
        "policy", &monster_attack_definition_handle::policy,
        "melee", &monster_attack_definition_handle::melee,
        "on_hit", &monster_attack_definition_handle::on_hit );
    ccb.new_usertype<weakpoint_set_definition_handle>(
        "WeakpointSetDefinition", sol::no_constructor,
        "id", sol::property( &weakpoint_set_definition_handle::id ),
        "weakpoint", &weakpoint_set_definition_handle::weakpoint,
        "armor_multiplier", &weakpoint_set_definition_handle::armor_multiplier,
        "armor_penalty", &weakpoint_set_definition_handle::armor_penalty,
        "damage_multiplier", &weakpoint_set_definition_handle::damage_multiplier,
        "critical_multiplier", &weakpoint_set_definition_handle::critical_multiplier,
        "effect", &weakpoint_set_definition_handle::effect );
    ccb.new_usertype<field_type_definition_handle>(
        "FieldTypeDefinition", sol::no_constructor,
        "id", sol::property( &field_type_definition_handle::id ),
        "intensity", &field_type_definition_handle::intensity,
        "effect", &field_type_definition_handle::effect,
        "immune_monster", &field_type_definition_handle::immune_monster,
        "block_monster", &field_type_definition_handle::block_monster );
    ccb.new_usertype<sub_body_part_definition_handle>(
        "SubBodyPartDefinition", sol::no_constructor,
        "id", sol::property( &sub_body_part_definition_handle::id ),
        "name", &sub_body_part_definition_handle::name,
        "plural_name", &sub_body_part_definition_handle::plural_name,
        "location_under", &sub_body_part_definition_handle::location_under,
        "unarmed_damage", &sub_body_part_definition_handle::unarmed_damage );
    ccb.new_usertype<wound_type_definition_handle>(
        "WoundDefinition", sol::no_constructor,
        "id", sol::property( &wound_type_definition_handle::id ),
        "name", &wound_type_definition_handle::name,
        "plural_name", &wound_type_definition_handle::plural_name,
        "description", &wound_type_definition_handle::description,
        "damage_type", &wound_type_definition_handle::damage_type,
        "limb_score", &wound_type_definition_handle::limb_score,
        "progression", &wound_type_definition_handle::progression,
        "require_body_part_type", &wound_type_definition_handle::require_body_part_type,
        "forbid_body_part_type", &wound_type_definition_handle::forbid_body_part_type );
    ccb.new_usertype<body_part_definition_handle>(
        "BodyPartDefinition", sol::no_constructor,
        "id", sol::property( &body_part_definition_handle::id ),
        "name", &body_part_definition_handle::name,
        "plural_name", &body_part_definition_handle::plural_name,
        "accusative", &body_part_definition_handle::accusative,
        "plural_accusative", &body_part_definition_handle::plural_accusative,
        "heading", &body_part_definition_handle::heading,
        "plural_heading", &body_part_definition_handle::plural_heading,
        "encumbrance_text", &body_part_definition_handle::encumbrance_text,
        "hp_bar_text", &body_part_definition_handle::hp_bar_text,
        "sub_part", &body_part_definition_handle::sub_part,
        "limb_type", &body_part_definition_handle::limb_type,
        "armor", &body_part_definition_handle::armor,
        "unarmed_damage", &body_part_definition_handle::unarmed_damage,
        "flag", &body_part_definition_handle::flag,
        "conditional_flag", &body_part_definition_handle::conditional_flag,
        "technique", &body_part_definition_handle::technique,
        "weight_encumbrance", &body_part_definition_handle::weight_encumbrance,
        "hit_effect", &body_part_definition_handle::hit_effect,
        "limb_score", &body_part_definition_handle::limb_score,
        "quality", &body_part_definition_handle::quality );
    ccb.new_usertype<wound_fix_definition_handle>(
        "WoundFixDefinition", sol::no_constructor,
        "id", sol::property( &wound_fix_definition_handle::id ),
        "name", &wound_fix_definition_handle::name,
        "description", &wound_fix_definition_handle::description,
        "success_message", &wound_fix_definition_handle::success_message,
        "skill", &wound_fix_definition_handle::skill,
        "proficiency", &wound_fix_definition_handle::proficiency,
        "removes", &wound_fix_definition_handle::removes,
        "adds", &wound_fix_definition_handle::adds,
        "requires", &wound_fix_definition_handle::requires );
    ccb.new_usertype<anatomy_definition_handle>(
        "AnatomyDefinition", sol::no_constructor,
        "id", sol::property( &anatomy_definition_handle::id ),
        "part", &anatomy_definition_handle::part );
    ccb.new_usertype<body_graph_definition_handle>(
        "BodyGraphDefinition", sol::no_constructor,
        "id", sol::property( &body_graph_definition_handle::id ),
        "row", &body_graph_definition_handle::row,
        "part", &body_graph_definition_handle::part );
    ccb.new_usertype<monster_definition_handle>(
        "MonsterDefinition", sol::no_constructor,
        "id", sol::property( &monster_definition_handle::id ),
        "name", &monster_definition_handle::name,
        "plural_name", &monster_definition_handle::plural_name,
        "description", &monster_definition_handle::description,
        "material", &monster_definition_handle::material,
        "species", &monster_definition_handle::species,
        "category", &monster_definition_handle::category,
        "flag", &monster_definition_handle::flag,
        "armor", &monster_definition_handle::armor,
        "melee_damage", &monster_definition_handle::melee_damage,
        "attack", &monster_definition_handle::attack,
        "on_attack", &monster_definition_handle::on_attack,
        "weakpoint_set", &monster_definition_handle::weakpoint_set,
        "weakpoint_family", &monster_definition_handle::weakpoint_family,
        "emission", &monster_definition_handle::emission,
        "starting_ammo", &monster_definition_handle::starting_ammo,
        "track_scent", &monster_definition_handle::track_scent,
        "ignore_scent", &monster_definition_handle::ignore_scent,
        "regeneration_modifier", &monster_definition_handle::regeneration_modifier,
        "goal", &monster_definition_handle::goal,
        "anger_trigger", &monster_definition_handle::anger_trigger,
        "fear_trigger", &monster_definition_handle::fear_trigger,
        "placate_trigger", &monster_definition_handle::placate_trigger,
        "on_death", &monster_definition_handle::on_death );
    ccb.new_usertype<morale_type_definition_handle>(
        "MoraleTypeDefinition", sol::no_constructor,
        "id", sol::property( &morale_type_definition_handle::id ),
        "text", &morale_type_definition_handle::text );
    ccb.new_usertype<disease_type_definition_handle>(
        "DiseaseTypeDefinition", sol::no_constructor,
        "id", sol::property( &disease_type_definition_handle::id ),
        "affected_body_part", &disease_type_definition_handle::affected_body_part );
    ccb.new_usertype<monster_flag_definition_handle>(
        "MonsterFlagDefinition", sol::no_constructor,
        "id", sol::property( &monster_flag_definition_handle::id ) );
    ccb.new_usertype<species_definition_handle>(
        "SpeciesDefinition", sol::no_constructor,
        "id", sol::property( &species_definition_handle::id ),
        "description", &species_definition_handle::description,
        "footsteps", &species_definition_handle::footsteps,
        "flag", &species_definition_handle::flag,
        "anger", &species_definition_handle::anger,
        "fear", &species_definition_handle::fear,
        "placate", &species_definition_handle::placate );
    ccb.new_usertype<emission_definition_handle>(
        "EmissionDefinition", sol::no_constructor,
        "id", sol::property( &emission_definition_handle::id ),
        "profile", &emission_definition_handle::profile );
    ccb.new_usertype<monster_faction_definition_handle>(
        "MonsterFactionDefinition", sol::no_constructor,
        "id", sol::property( &monster_faction_definition_handle::id ),
        "attitude", &monster_faction_definition_handle::attitude );
    ccb.new_usertype<mutation_type_definition_handle>(
        "MutationTypeDefinition", sol::no_constructor,
        "id", sol::property( &mutation_type_definition_handle::id ) );
    ccb.new_usertype<connect_group_definition_handle>(
        "ConnectGroupDefinition", sol::no_constructor,
        "id", sol::property( &connect_group_definition_handle::id ) );
    ccb.new_usertype<mutation_category_definition_handle>(
        "MutationCategoryDefinition", sol::no_constructor,
        "id", sol::property( &mutation_category_definition_handle::id ),
        "name", &mutation_category_definition_handle::name,
        "mutagen_message", &mutation_category_definition_handle::mutagen_message );
    ccb.new_usertype<mutation_definition_handle>(
        "MutationDefinition", sol::no_constructor,
        "id", sol::property( &mutation_definition_handle::id ),
        "name", &mutation_definition_handle::name,
        "description", &mutation_definition_handle::description,
        "activation_message", &mutation_definition_handle::activation_message,
        "variant", &mutation_definition_handle::variant,
        "transform", &mutation_definition_handle::transform,
        "personality", &mutation_definition_handle::personality,
        "relationship", &mutation_definition_handle::relationship,
        "integer_value", &mutation_definition_handle::integer_value,
        "decimal_value", &mutation_definition_handle::decimal_value,
        "vitamin_absorption", &mutation_definition_handle::vitamin_absorption,
        "wet_protection", &mutation_definition_handle::wet_protection,
        "armor", &mutation_definition_handle::armor,
        "attack", &mutation_definition_handle::attack,
        "reflex", &mutation_definition_handle::reflex,
        "comfort", &mutation_definition_handle::comfort );

    const auto require_building_transaction = [this]() {
        if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
    };
    const auto each_string = [require_building_transaction]( const sol::table & options,
    const char *key, const char *label, const auto & visitor ) {
        const sol::optional<sol::table> values =
            options.get<sol::optional<sol::table>>( key );
        if( !values ) {
            return;
        }
        const std::size_t count = require_dense_array( *values, label, 0, 4096 );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = values->raw_get<sol::object>( index );
            if( !value.is<std::string>() ) {
                throw std::runtime_error( std::string( label ) + " must contain strings" );
            }
            visitor( value.as<std::string>() );
        }
        require_building_transaction();
    };
    const auto each_table = [require_building_transaction]( const sol::table & options,
    const char *key, const char *label, const auto & visitor ) {
        const sol::optional<sol::table> values =
            options.get<sol::optional<sol::table>>( key );
        if( !values ) {
            return;
        }
        const std::size_t count = require_dense_array( *values, label, 0, 4096 );
        for( std::size_t index = 1; index <= count; ++index ) {
            visitor( values->raw_get<sol::object>( index ) );
        }
        require_building_transaction();
    };

    content.set_function( "Behavior", [this]( const sol::table & options ) {
        auto definition = std::make_shared<behavior_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->strategy = options.get_or( "strategy", std::string() );
        definition->goal = options.get_or( "goal", std::string() );
        return behavior_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "EffectType", [this]( const sol::table & options ) {
        auto definition = std::make_shared<effect_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->speed_name = read_text_option( options, "speed_name", {}, "effect speed name" );
        if( authored_text value = read_text_option( options, "name", {}, "effect name" );
            options.get<sol::object>( "name" ).get_type() != sol::type::nil ) {
            definition->names.push_back( std::move( value ) );
        }
        if( authored_text value = read_text_option( options, "description", {},
            "effect description" );
            options.get<sol::object>( "description" ).get_type() != sol::type::nil ) {
            definition->descriptions.push_back( std::move( value ) );
        }
        definition->remove_message = read_text_option( options, "remove_message", {},
            "effect remove message" );
        definition->apply_message = read_text_option( options, "apply_message", {},
            "effect apply message" );
        definition->death_message = read_text_option( options, "death_message", {},
            "effect death message" );
        definition->rating = options.get_or( "rating", std::string( "neutral" ) );
        definition->death_event = options.get_or( "death_event", std::string() );
        definition->harmful_cough = options.get_or( "harmful_cough", false );
        definition->apply_memorial_log = options.get_or( "apply_memorial_log", std::string() );
        definition->remove_memorial_log = options.get_or( "remove_memorial_log", std::string() );
        definition->blood_analysis_description = read_text_option( options,
            "blood_analysis_description", {}, "effect blood analysis description" );
        definition->maximum_intensity = options.get_or<std::int64_t>(
                                            "maximum_intensity", 1 );
        definition->maximum_effective_intensity = options.get_or<std::int64_t>(
                "maximum_effective_intensity", 0 );
        definition->maximum_duration_turns = options.get_or<std::int64_t>(
                "maximum_duration_turns", 31536000 );
        definition->intensity_duration_turns = options.get_or<std::int64_t>(
                "intensity_duration_turns", 0 );
        definition->duration_add_percent = options.get_or<std::int64_t>(
                                               "duration_add_percent", 100 );
        definition->intensity_add_value = options.get_or<std::int64_t>(
                                              "intensity_add_value", 0 );
        definition->intensity_decay_step = options.get_or<std::int64_t>(
                                               "intensity_decay_step", -1 );
        definition->intensity_decay_tick = options.get_or<std::int64_t>(
                                               "intensity_decay_tick", 0 );
        definition->intensity_decay_removes = options.get_or(
                "intensity_decay_removes", false );
        definition->main_parts_only = options.get_or( "main_parts_only", false );
        definition->pain_sizing = options.get_or( "pain_sizing", false );
        definition->hurt_sizing = options.get_or( "hurt_sizing", false );
        definition->painkiller_addiction_reduces = options.get_or( "painkiller_addiction_reduces", false );
        definition->show_in_info = options.get_or( "show_in_info", false );
        definition->show_intensity = options.get_or( "show_intensity", true );
        definition->part_descriptions = options.get_or( "part_descriptions", false );
        return effect_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "upsert_effect_type", [this]( const effect_type_definition_handle & handle ) {
        if( handle.token != pimpl_->token ) {
            throw std::runtime_error( "cannot register an effect type definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "effect type" );
        handle.definition->registered = true;
        pimpl_->effect_types.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "MonsterAttack", [this]( const sol::table & options ) {
        auto definition = std::make_shared<monster_attack_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->cooldown = options.get_or( "cooldown", 1.0 );
        definition->handler = options.get_or( "policy", std::string() );
        return monster_attack_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "WeakpointSet", [this]( const sol::table & options ) {
        auto definition = std::make_shared<weakpoint_set_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return weakpoint_set_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "FieldType", [this]( const sol::table & options ) {
        auto definition = std::make_shared<field_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->underwater_age_speedup_turns = options.get_or<std::int64_t>(
                "underwater_age_speedup_turns", 0 );
        definition->outdoor_age_speedup_turns = options.get_or<std::int64_t>(
                "outdoor_age_speedup_turns", 0 );
        definition->decay_amount_factor = options.get_or<std::int64_t>(
                                              "decay_amount_factor", 0 );
        definition->percent_spread = options.get_or<std::int64_t>( "percent_spread", 0 );
        definition->gas_absorption_turns = options.get_or<std::int64_t>(
                                               "gas_absorption_turns", 0 );
        definition->priority = options.get_or<std::int64_t>( "priority", 0 );
        definition->half_life_turns = options.get_or<std::int64_t>( "half_life_turns", 0 );
        definition->phase = options.get_or( "phase", std::string( "null" ) );
        definition->description_affix = options.get_or(
                                            "description_affix", std::string( "in" ) );
        definition->wandering_field = options.get_or( "wandering_field", std::string() );
        definition->looks_like = options.get_or( "looks_like", std::string() );
        definition->splattering = options.get_or( "splattering", false );
        definition->has_fire = options.get_or( "has_fire", false );
        definition->has_acid = options.get_or( "has_acid", false );
        definition->has_electricity = options.get_or( "has_electricity", false );
        definition->has_fume = options.get_or( "has_fume", false );
        definition->moppable = options.get_or( "moppable", false );
        definition->accelerated_decay = options.get_or( "accelerated_decay", false );
        definition->display_items = options.get_or( "display_items", true );
        definition->display_field = options.get_or( "display_field", false );
        definition->linear_half_life = options.get_or( "linear_half_life", false );
        definition->indestructible = options.get_or( "indestructible", false );
        definition->mopsafe = options.get_or( "mopsafe", false );
        definition->decrease_intensity_on_contact = options.get_or(
                "decrease_intensity_on_contact", false );
        return field_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "SubBodyPart", [this]( const sol::table & options ) {
        auto definition = std::make_shared<sub_body_part_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", {}, "sub-body-part name" );
        definition->plural_name = read_text_option( options, "plural_name", definition->name,
            "sub-body-part plural name" );
        definition->parent = options.get_or( "parent", std::string() );
        definition->opposite = options.get_or( "opposite", definition->id );
        definition->side = options.get_or( "side", std::string( "both" ) );
        definition->secondary = options.get_or( "secondary", false );
        definition->maximum_coverage = options.get_or<std::int64_t>( "maximum_coverage", 0 );
        definition->similar_body_part = options.get_or(
                                            "similar_body_part", std::string() );
        sub_body_part_definition_handle handle{ std::move( definition ), pimpl_->token };
        const sol::object under = options.raw_get<sol::object>( "locations_under" );
        if( under.valid() && under.get_type() != sol::type::nil ) {
            const sol::table locations = under.as<sol::table>();
            const std::size_t count = require_dense_array( locations, "locations_under", 0,
                std::numeric_limits<std::size_t>::max() );
            handle.definition->locations_under.emplace();
            for( std::size_t i = 1; i <= count; ++i ) {
                handle.location_under( locations.raw_get<std::string>( i ) );
            }
        }
        return handle;
    } );
    content.set_function( "Wound", [this]( const sol::table & options ) {
        auto definition = std::make_shared<wound_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_counted_name_option( options, "name", "plural_name",
        { definition->id, std::nullopt }, definition->id,
        definition->plural_name, "wound name" );
        definition->description = read_text_option( options, "description", {},
            "wound description" );
        definition->pain_min = options.get_or<std::int64_t>( "pain_min", 0 );
        definition->pain_max = options.get_or<std::int64_t>( "pain_max", 0 );
        definition->healing_min_turns = options.get_or<std::int64_t>(
                                            "healing_min_turns", 1 );
        definition->healing_max_turns = options.get_or<std::int64_t>(
                                            "healing_max_turns", 1 );
        definition->damage_min = options.get_or<std::int64_t>( "damage_min", 0 );
        definition->damage_max = options.get_or<std::int64_t>( "damage_max", 0 );
        definition->weight = options.get_or<std::int64_t>( "weight", 1 );
        definition->per_part_limit = options.get_or<std::int64_t>( "per_part_limit", 0 );
        definition->required_body_part_flag = options.get_or(
                "required_body_part_flag", std::string() );
        definition->forbidden_body_part_flag = options.get_or(
                "forbidden_body_part_flag", std::string() );
        return wound_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "WoundFix", [this]( const sol::table & options ) {
        auto definition = std::make_shared<wound_fix_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", { definition->id, std::nullopt },
                                             "wound-fix name" );
        definition->description = read_text_option( options, "description", {},
            "wound-fix description" );
        definition->success_message = read_text_option( options, "success_message", {},
            "wound-fix success message" );
        definition->duration_turns = options.get_or<std::int64_t>( "duration_turns", 0 );
        definition->health_delta = options.get_or<std::int64_t>( "health_delta", 0 );
        return wound_fix_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "BodyPart", [this]( const sol::table & options ) {
        auto definition = std::make_shared<body_part_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", {}, "body-part name" );
        definition->plural_name = read_text_option( options, "plural_name", definition->name,
            "body-part plural name" );
        definition->accusative = read_text_option( options, "accusative", definition->name,
            "body-part accusative" );
        definition->plural_accusative = read_text_option( options, "plural_accusative",
            definition->plural_name, "body-part plural accusative" );
        definition->heading = read_text_option( options, "heading", definition->name,
                                                "body-part heading" );
        definition->plural_heading = read_text_option( options, "plural_heading",
            definition->plural_name, "body-part plural heading" );
        definition->encumbrance_text = read_text_option( options, "encumbrance_text",
            definition->name, "body-part encumbrance text" );
        definition->hp_bar_text = read_text_option( options, "hp_bar_text", definition->name,
            "body-part HP bar text" );
        definition->main_part = options.get_or( "main_part", definition->id );
        definition->connected_to = options.get_or(
                                       "connected_to", definition->main_part );
        definition->opposite = options.get_or( "opposite", definition->id );
        definition->side = options.get_or( "side", std::string( "both" ) );
        definition->hit_size = options.get_or( "hit_size", 1.0 );
        definition->hit_difficulty = options.get_or( "hit_difficulty", 1.0 );
        definition->base_health = options.get_or<std::int64_t>( "base_health", 60 );
        definition->drench_capacity = options.get_or<std::int64_t>(
                                          "drench_capacity", 0 );
        definition->limb = options.get_or( "limb", true );
        definition->vital = options.get_or( "vital", false );
        definition->legacy_id = options.get_or( "legacy_id", std::string( "BP_NULL" ) );
        definition->similar_body_part = options.get_or( "similar_body_part", std::string() );
        definition->winded_effect = options.get_or( "winded_effect", std::string() );
        definition->no_power_effect = options.get_or( "no_power_effect", std::string() );
        definition->heal_bonus = options.get_or( "heal_bonus", 0 );
        definition->mend_rate = options.get_or( "mend_rate", 1.0 );
        definition->drench_increment = options.get_or( "drench_increment", 2 );
        definition->drying_rate = options.get_or( "drying_rate", 1.0 );
        definition->wet_morale = options.get_or( "wet_morale", 0 );
        definition->ugliness = options.get_or( "ugliness", 0 );
        definition->ugliness_mandatory = options.get_or( "ugliness_mandatory", 0 );
        definition->environmental_protection = options.get_or( "environmental_protection", 0 );
        definition->fire_warmth_c = options.get_or( "fire_warmth_c", 0.0 );
        definition->minimum_temperature_c = options.get_or( "minimum_temperature_c", 0.0 );
        definition->maximum_temperature_c = options.get_or( "maximum_temperature_c", 0.0 );
        definition->smash_efficiency = options.get_or( "smash_efficiency", 0.5 );
        definition->pain_multiplier = options.get_or( "pain_multiplier", 1.0 );
        definition->hot_morale = options.get_or( "hot_morale", 0.0 );
        definition->cold_morale = options.get_or( "cold_morale", 0.0 );
        definition->feels_discomfort = options.get_or( "feels_discomfort", true );
        definition->squeamish_penalty = options.get_or( "squeamish_penalty", 0 );
        definition->bionic_slots = options.get_or( "bionic_slots", 0 );
        definition->encumbrance_threshold = options.get_or( "encumbrance_threshold", 0 );
        definition->encumbrance_limit = options.get_or( "encumbrance_limit", 100 );
        definition->health_limit = options.get_or( "health_limit", 1 );
        definition->technique_encumbrance_limit = options.get_or( "technique_encumbrance_limit", 50 );
        definition->bmi_encumbrance_threshold = options.get_or( "bmi_encumbrance_threshold", 999 );
        definition->bmi_encumbrance_scalar = options.get_or( "bmi_encumbrance_scalar", 0.0 );
        definition->power_efficiency = options.get_or( "power_efficiency", 0 );
        definition->smash_message = read_text_option( options, "smash_message", {},
            "body-part smash message" );
        if( const auto scaling = options.get<sol::optional<sol::table>>( "health_scaling" ) ) {
            definition->health_scaling.str_mod = scaling->get_or( "strength", 3.0f );
            definition->health_scaling.dex_mod = scaling->get_or( "dexterity", 0.0f );
            definition->health_scaling.int_mod = scaling->get_or( "intelligence", 0.0f );
            definition->health_scaling.per_mod = scaling->get_or( "perception", 0.0f );
            definition->health_scaling.health_mod = scaling->get_or( "health", 0.0f );
        }
        return body_part_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "Anatomy", [this]( const sol::table & options ) {
        auto definition = std::make_shared<anatomy_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return anatomy_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "BodyGraph", [this]( const sol::table & options ) {
        auto definition = std::make_shared<body_graph_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->parent_body_part = options.get_or(
                                           "parent_body_part", std::string() );
        definition->mirror = options.get_or( "mirror", std::string() );
        definition->label_fill = options.get_or( "label_fill", std::string() );
        definition->fill_symbol = options.get_or( "fill_symbol", std::string( " " ) );
        definition->fill_color = options.get_or( "fill_color", std::string( "white" ) );
        return body_graph_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "Monster", [this]( const sol::table & options ) {
        auto definition = std::make_shared<monster_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->copy_from = options.get_or( "copy_from", std::string() );
        if( !definition->copy_from.empty() ) {
            for( const auto &option : options ) {
                if( option.first.is<std::string>() ) {
                    definition->authored_options.insert( option.first.as<std::string>() );
                }
            }
        }
        definition->name = read_counted_name_option( options, "name", "plural_name",
            {}, {}, definition->plural_name, "monster name" );
        definition->description = read_text_option( options, "description", {},
            "monster description" );
        definition->symbol = options.get_or( "symbol", std::string( "?" ) );
        definition->color = options.get_or( "color", std::string( "white" ) );
        definition->looks_like = options.get_or( "looks_like", std::string() );
        definition->body_type = options.get_or( "body_type", std::string() );
        definition->default_faction = options.get_or( "default_faction", std::string() );
        definition->harvest = options.get_or( "harvest", std::string( "human" ) );
        definition->dissect = options.get_or( "dissect", std::string() );
        definition->decay = options.get_or( "decay", std::string() );
        definition->speed_description = options.get_or(
                                            "speed_description", std::string( "DEFAULT" ) );
        definition->death_drops = options.get_or( "death_drops", std::string() );
        definition->death_corpse_type = options.get_or( "death_corpse_type", std::string( "NORMAL" ) );
        definition->death_message = read_text_option(
                                        options, "death_message", {}, "monster death message" );
        definition->volume_ml = options.get_or<std::int64_t>( "volume_ml", 62499 );
        definition->weight_grams = options.get_or<std::int64_t>( "weight_grams", 81499 );
        definition->phase = options.get_or( "phase", std::string( "solid" ) );
        definition->difficulty_adjustment = options.get_or<std::int64_t>(
                                                "difficulty_adjustment", 0 );
        definition->hp = options.get_or<std::int64_t>( "hp", 1 );
        definition->speed = options.get_or<std::int64_t>( "speed", 100 );
        definition->aggression = options.get_or<std::int64_t>( "aggression", 0 );
        definition->morale = options.get_or<std::int64_t>( "morale", 0 );
        definition->tracking_distance = options.get_or<std::int64_t>(
                                            "tracking_distance", 8 );
        definition->attack_cost = options.get_or<std::int64_t>( "attack_cost", 100 );
        definition->grab_strength = options.get_or<std::int64_t>( "grab_strength", 1 );
        definition->melee_skill = options.get_or<std::int64_t>( "melee_skill", 0 );
        definition->melee_dice = options.get_or<std::int64_t>( "melee_dice", 0 );
        definition->melee_sides = options.get_or<std::int64_t>( "melee_sides", 0 );
        definition->melee_armor_penetration = options.get_or<std::int64_t>(
                "melee_armor_penetration", 0 );
        definition->dodge = options.get_or<std::int64_t>( "dodge", 0 );
        definition->vision_day = options.get_or<std::int64_t>( "vision_day", 40 );
        definition->vision_night = options.get_or<std::int64_t>( "vision_night", 1 );
        definition->regenerates = options.get_or<std::int64_t>( "regenerates", 0 );
        definition->bleed_rate = options.get_or<std::int64_t>( "bleed_rate", 100 );
        definition->status_chance_multiplier = options.get_or(
                "status_chance_multiplier", 1.0 );
        definition->luminance = options.get_or( "luminance", 0.0 );
        if( const auto defense = options.get<std::optional<sol::table>>( "defense" ) ) {
            definition->defense = defense->get<std::string>( "id" );
            definition->defense_chance = defense->get<std::int64_t>( "chance" );
            if( definition->defense.empty() ) {
                throw std::runtime_error( "monster defense requires a built-in defense id" );
            }
        }
        definition->regenerates_in_dark = options.get_or(
                                              "regenerates_in_dark", false );
        definition->regenerates_morale = options.get_or(
                                             "regenerates_morale", false );
        definition->aggressive_to_characters = options.get_or(
                "aggressive_to_characters", true );
        definition->death_handler = options.get_or(
                                        "on_death", options.get_or( "death_handler", std::string() ) );
        return monster_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "MoraleType", [this]( const sol::table & options ) {
        auto definition = std::make_shared<morale_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->text = read_text_option( options, "text", {}, "morale type text" );
        definition->permanent = options.get_or( "permanent", false );
        return morale_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "DiseaseType", [this]( const sol::table & options ) {
        auto definition = std::make_shared<disease_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->symptoms = options.get_or( "symptoms", std::string() );
        definition->minimum_duration_turns = options.get_or<std::int64_t>(
                "minimum_duration_turns", 1 );
        definition->maximum_duration_turns = options.get_or<std::int64_t>(
                "maximum_duration_turns", definition->minimum_duration_turns );
        definition->minimum_intensity = options.get_or<std::int64_t>(
                                            "minimum_intensity", 1 );
        definition->maximum_intensity = options.get_or<std::int64_t>(
                                            "maximum_intensity", definition->minimum_intensity );
        if( const sol::optional<std::int64_t> value = options.get<sol::optional<std::int64_t>>(
                "health_threshold" ) ) {
            definition->health_threshold = *value;
        }
        return disease_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "MonsterFlag", [this]( const sol::table & options ) {
        auto definition = std::make_shared<monster_flag_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return monster_flag_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "Species", [this]( const sol::table & options ) {
        auto definition = std::make_shared<species_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->description = read_text_option( options, "description", {},
            "species description" );
        definition->footsteps = read_text_option( options, "footsteps",
        { "footsteps.", std::nullopt }, "species footsteps" );
        definition->bleeds = options.get_or( "bleeds", std::string( "fd_null" ) );
        return species_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "upsert_emission", [this]( const emission_definition_handle & handle ) {
        if( handle.token != pimpl_->token ) {
            throw std::runtime_error( "cannot register an emission definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "emission" );
        handle.definition->registered = true;
        pimpl_->emissions.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "Emission", [this]( const sol::table & options ) {
        auto definition = std::make_shared<emission_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->field = options.get_or( "field", std::string() );
        definition->intensity = options.get_or<std::int64_t>( "intensity", 1 );
        definition->quantity = options.get_or<std::int64_t>( "quantity", 1 );
        definition->chance = options.get_or<std::int64_t>( "chance", 100 );
        definition->profile_handler = options.get_or(
                                          "profile", options.get_or( "profile_handler", std::string() ) );
        return emission_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "MonsterFaction", [this]( const sol::table & options ) {
        auto definition = std::make_shared<monster_faction_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->base = options.get_or( "base", std::string() );
        return monster_faction_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "MutationType", [this]( const sol::table & options ) {
        auto definition = std::make_shared<mutation_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return mutation_type_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "ConnectGroup", [this]( const sol::table & options ) {
        auto definition = std::make_shared<connect_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return connect_group_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "MutationCategory", [this]( const sol::table & options ) {
        auto definition = std::make_shared<mutation_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", { definition->id, std::nullopt },
                                             "mutation-category name" );
        definition->threshold_mutation = options.get_or(
                                             "threshold_mutation", std::string() );
        definition->mutagen_message = read_text_option( options, "mutagen_message", {},
            "mutation-category mutagen message" );
        definition->memorial_message = options.get_or(
                                           "memorial_message", std::string( "Crossed a threshold" ) );
        definition->vitamin = options.get_or( "vitamin", std::string( "null" ) );
        definition->threshold_minimum = options.get_or<std::int64_t>(
                                            "threshold_minimum", 2200 );
        definition->base_removal_chance = options.get_or<std::int64_t>(
                                              "base_removal_chance", 100 );
        definition->base_removal_cost_multiplier = options.get_or(
                "base_removal_cost_multiplier", 3.0 );
        definition->work_in_progress = options.get_or( "work_in_progress", false );
        definition->skip_consistency_test = options.get_or(
                                                "skip_consistency_test", false );
        return mutation_category_definition_handle{ std::move( definition ), pimpl_->token };
    } );
    content.set_function( "Mutation", [this, each_string, each_table](
    const sol::table & options ) {
        auto definition = std::make_shared<mutation_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", {}, "mutation name" );
        definition->description = read_text_option( options, "description", {},
            "mutation description" );
        definition->points = options.get_or<std::int64_t>( "points", 0 );
        definition->vitamin_cost = options.get_or<std::int64_t>( "vitamin_cost", 100 );
        definition->visibility = options.get_or<std::int64_t>( "visibility", 0 );
        definition->ugliness = options.get_or<std::int64_t>( "ugliness", 0 );
        definition->activation_cost = options.get_or<std::int64_t>( "activation_cost", 0 );
        definition->cooldown_turns = options.get_or<std::int64_t>( "cooldown_turns", 0 );
        definition->bodytemp_min = options.get_or<std::int64_t>( "bodytemp_min", 0 );
        definition->bodytemp_max = options.get_or<std::int64_t>( "bodytemp_max", 0 );
        definition->starting_trait = options.get_or( "starting_trait", false );
        definition->chargen_allow_npc = options.get_or( "chargen_allow_npc", true );
        definition->random_start_allowed = options.get_or( "random_start_allowed", true );
        definition->mixed_effect = options.get_or( "mixed_effect", false );
        definition->active = options.get_or( "active", false );
        definition->starts_active = options.get_or( "starts_active", false );
        definition->destroys_gear = options.get_or( "destroys_gear", false );
        definition->allow_soft_gear = options.get_or( "allow_soft_gear", false );
        definition->consumes_kcal = options.get_or( "consumes_kcal", false );
        definition->consumes_thirst = options.get_or( "consumes_thirst", false );
        definition->consumes_sleepiness = options.get_or( "consumes_sleepiness", false );
        definition->consumes_mana = options.get_or( "consumes_mana", false );
        definition->consumes_stamina = options.get_or( "consumes_stamina", false );
        definition->valid = options.get_or( "valid", true );
        definition->purifiable = options.get_or( "purifiable", true );
        definition->threshold = options.get_or( "threshold", false );
        definition->strict_threshold_requirement = options.get_or(
                "strict_threshold_requirement", false );
        definition->profession = options.get_or( "profession", false );
        definition->debug = options.get_or( "debug", false );
        definition->player_display = options.get_or( "player_display", true );
        definition->vanity = options.get_or( "vanity", false );
        definition->dummy = options.get_or( "dummy", false );
        definition->activation_message = read_text_option( options, "activation_message", {},
            "mutation activation message" );
        definition->activation_handler = options.get_or( "on_activate", std::string() );
        definition->deactivation_handler = options.get_or( "on_deactivate", std::string() );
        definition->activation_stays_on = options.get_or( "activation_stays_on", false );
        definition->scent_type = options.get_or( "scent_type", std::string() );
        definition->spawn_item = options.get_or( "spawn_item", std::string() );
        definition->spawn_item_message = read_text_option( options, "spawn_item_message", {},
            "mutation spawn item message" );
        definition->ranged_mutation = options.get_or( "ranged_mutation", std::string() );
        definition->ranged_mutation_message = read_text_option( options,
            "ranged_mutation_message", {},
            "mutation ranged message" );
        definition->override_look_id = options.get_or( "override_look_id", std::string() );
        definition->override_look_category = options.get_or(
                "override_look_category", std::string() );
        if( const sol::optional<std::int64_t> value = options.get<sol::optional<std::int64_t>>(
                "scent_intensity" ) ) {
            definition->scent_intensity = *value;
        }
        if( const sol::optional<bool> value = options.get<sol::optional<bool>>(
                "hide_on_activated" ) ) {
            definition->hide_on_activated = *value;
        }
        if( const sol::optional<bool> value = options.get<sol::optional<bool>>(
                "hide_on_deactivated" ) ) {
            definition->hide_on_deactivated = *value;
        }
        mutation_definition_handle handle{ definition, pimpl_->token };
        if( const sol::optional<sol::table> value = options.get<sol::optional<sol::table>>(
                "transform" ) ) {
            handle.transform( *value );
        }
        if( const sol::optional<sol::table> value = options.get<sol::optional<sol::table>>(
                "personality" ) ) {
            handle.personality( *value );
        }
        each_string( options, "flags", "mutation flags", [&handle]( const std::string & id ) {
            handle.relationship( "flag", id );
        } );
        each_string( options, "active_flags", "mutation active flags",
        [&handle]( const std::string & id ) {
            handle.relationship( "active_flag", id );
        } );
        each_string( options, "inactive_flags", "mutation inactive flags",
        [&handle]( const std::string & id ) {
            handle.relationship( "inactive_flag", id );
        } );
        each_string( options, "types", "mutation types", [&handle]( const std::string & id ) {
            handle.relationship( "type", id );
        } );
        each_string( options, "categories", "mutation categories",
        [&handle]( const std::string & id ) {
            handle.relationship( "category", id );
        } );
        each_table( options, "variants", "mutation variants", [&handle]( const sol::object & value ) {
            if( !value.is<sol::table>() ) {
                throw std::runtime_error( "mutation variants require tables" );
            }
            handle.variant( value.as<sol::table>() );
        } );
        each_table( options, "armor", "mutation armor", [&handle]( const sol::object & value ) {
            if( !value.is<sol::table>() ) {
                throw std::runtime_error( "mutation armor requires tables" );
            }
            const sol::table item = value.as<sol::table>();
            handle.armor( item.get_or( "bodypart", item.get_or( "part", std::string() ) ),
                          item.get_or( "damage_type", item.get_or( "type", std::string() ) ),
                          item.get_or( "amount", 0.0 ) );
        } );
        each_table( options, "attacks", "mutation attacks", [&handle]( const sol::object & value ) {
            if( !value.is<sol::table>() ) {
                throw std::runtime_error( "mutation attacks require tables" );
            }
            handle.attack( value.as<sol::table>() );
        } );
        each_table( options, "reflex_triggers", "mutation reflex triggers",
        [&handle]( const sol::object & value ) {
            if( !value.is<sol::table>() ) {
                throw std::runtime_error( "mutation reflex triggers require tables" );
            }
            handle.reflex( value.as<sol::table>() );
        } );
        each_table( options, "comfort", "mutation comfort", [&handle]( const sol::object & value ) {
            if( !value.is<sol::table>() ) {
                throw std::runtime_error( "mutation comfort requires tables" );
            }
            handle.comfort( value.as<sol::table>() );
        } );
        return handle;
    } );

    content.set_function( "bind_monster_death", [this]( const std::string & id,
    const std::string & handler ) {
        if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        if( !pimpl_->monster_death_bindings.emplace( id, handler ).second ) {
            throw std::runtime_error( "monster '" + id + "' has more than one death binding" );
        }
    } );

    const auto edit_catalog = [this]( const std::string & id, auto & registrations,
    const char *kind ) {
        return content_detail::clone_staged_for_edit( id, registrations, pimpl_->token, kind );
    };
#define CATA_CREATURES_EDIT( lua_name, handle_type, member, kind ) \
    content.set_function( lua_name, [this, edit_catalog]( const std::string &id ) { \
        using edited_handle = handle_type; \
        return edited_handle{ edit_catalog( id, pimpl_->member, kind ), pimpl_->token }; \
    } )
    CATA_CREATURES_EDIT( "edit_behavior", behavior_definition_handle, behaviors, "behavior" );
    CATA_CREATURES_EDIT( "edit_effect_type", effect_type_definition_handle, effect_types,
                         "effect_type" );
    CATA_CREATURES_EDIT( "edit_monster_attack", monster_attack_definition_handle, monster_attacks,
                         "monster_attack" );
    CATA_CREATURES_EDIT( "edit_weakpoint_set", weakpoint_set_definition_handle, weakpoint_sets,
                         "weakpoint_set" );
    CATA_CREATURES_EDIT( "edit_field_type", field_type_definition_handle, field_types, "field_type" );
    CATA_CREATURES_EDIT( "edit_sub_body_part", sub_body_part_definition_handle, sub_body_parts,
                         "sub_body_part" );
    CATA_CREATURES_EDIT( "edit_wound", wound_type_definition_handle, wound_types, "wound" );
    CATA_CREATURES_EDIT( "edit_body_part", body_part_definition_handle, body_parts, "body_part" );
    CATA_CREATURES_EDIT( "edit_wound_fix", wound_fix_definition_handle, wound_fixes, "wound_fix" );
    CATA_CREATURES_EDIT( "edit_anatomy", anatomy_definition_handle, anatomies, "anatomy" );
    CATA_CREATURES_EDIT( "edit_body_graph", body_graph_definition_handle, body_graphs, "body_graph" );
    CATA_CREATURES_EDIT( "edit_monster", monster_definition_handle, monsters, "monster" );
    CATA_CREATURES_EDIT( "edit_morale_type", morale_type_definition_handle, morale_types,
                         "morale_type" );
    CATA_CREATURES_EDIT( "edit_disease_type", disease_type_definition_handle, disease_types,
                         "disease_type" );
    CATA_CREATURES_EDIT( "edit_monster_flag", monster_flag_definition_handle, monster_flags,
                         "monster_flag" );
    CATA_CREATURES_EDIT( "edit_species", species_definition_handle, species, "species" );
    CATA_CREATURES_EDIT( "edit_emission", emission_definition_handle, emissions, "emission" );
    CATA_CREATURES_EDIT( "edit_monster_faction", monster_faction_definition_handle, monster_factions,
                         "monster_faction" );
    CATA_CREATURES_EDIT( "edit_mutation_type", mutation_type_definition_handle, mutation_types,
                         "mutation_type" );
    CATA_CREATURES_EDIT( "edit_connect_group", connect_group_definition_handle, connect_groups,
                         "connect_group" );
    CATA_CREATURES_EDIT( "edit_mutation_category", mutation_category_definition_handle,
                         mutation_categories, "mutation_category" );
    CATA_CREATURES_EDIT( "edit_mutation", mutation_definition_handle, mutations, "mutation" );
#undef CATA_CREATURES_EDIT

    static_cast<void>( lua );
}

bool creatures_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
    const definition_operation operation = raw_operation == 4 ?
                                           definition_operation::upsert :
                                           static_cast<definition_operation>( raw_operation );
    const auto register_catalog = [this, operation]( auto handle, auto & registrations,
    const char *kind ) {
        content_detail::register_catalog_handle( handle, registrations, pimpl_->token,
            operation, kind );
    };

#define CATA_CREATURES_REGISTER( handle_type, member, kind ) \
    if( value.is<handle_type>() ) { \
        register_catalog( value.as<handle_type>(), pimpl_->member, kind ); \
        return true; \
    }
    CATA_CREATURES_REGISTER( behavior_definition_handle, behaviors, "behavior" )
    CATA_CREATURES_REGISTER( effect_type_definition_handle, effect_types, "effect type" )
    CATA_CREATURES_REGISTER( monster_attack_definition_handle, monster_attacks, "monster attack" )
    CATA_CREATURES_REGISTER( weakpoint_set_definition_handle, weakpoint_sets, "weakpoint set" )
    CATA_CREATURES_REGISTER( field_type_definition_handle, field_types, "field type" )
    CATA_CREATURES_REGISTER( sub_body_part_definition_handle, sub_body_parts, "sub body part" )
    CATA_CREATURES_REGISTER( wound_type_definition_handle, wound_types, "wound" )
    CATA_CREATURES_REGISTER( body_part_definition_handle, body_parts, "body part" )
    CATA_CREATURES_REGISTER( wound_fix_definition_handle, wound_fixes, "wound fix" )
    CATA_CREATURES_REGISTER( anatomy_definition_handle, anatomies, "anatomy" )
    CATA_CREATURES_REGISTER( body_graph_definition_handle, body_graphs, "body graph" )
    CATA_CREATURES_REGISTER( monster_definition_handle, monsters, "monster" )
    CATA_CREATURES_REGISTER( morale_type_definition_handle, morale_types, "morale type" )
    CATA_CREATURES_REGISTER( disease_type_definition_handle, disease_types, "disease type" )
    CATA_CREATURES_REGISTER( monster_flag_definition_handle, monster_flags, "monster flag" )
    CATA_CREATURES_REGISTER( species_definition_handle, species, "species" )
    CATA_CREATURES_REGISTER( emission_definition_handle, emissions, "emission" )
    CATA_CREATURES_REGISTER( monster_faction_definition_handle, monster_factions,
                             "monster faction" )
    CATA_CREATURES_REGISTER( mutation_type_definition_handle, mutation_types, "mutation type" )
    CATA_CREATURES_REGISTER( connect_group_definition_handle, connect_groups, "connect group" )
    CATA_CREATURES_REGISTER( mutation_category_definition_handle, mutation_categories,
                             "mutation category" )
    CATA_CREATURES_REGISTER( mutation_definition_handle, mutations, "mutation" )
#undef CATA_CREATURES_REGISTER
    return false;
}


} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct creatures_content_transaction::impl {};

creatures_content_transaction::creatures_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{}

creatures_content_transaction::~creatures_content_transaction() = default;

} // namespace cata::lua_platform

#endif // !CATA_ENABLE_LUA_PLATFORM

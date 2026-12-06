#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{
namespace
{

template<typename Entries, typename NativeExists>
void validate_catalog( const Entries &entries, const char *kind,
                       const bool check_engine_state, const NativeExists &native_exists )
{
    std::set<std::string> ids;
    for( const auto &entry : entries ) {
        if( !entry.definition ) {
            throw std::runtime_error( std::string( kind ) + " has null definition" );
        }
        const auto &definition = *entry.definition;
        require_valid_id( definition.id, kind );
        if( !ids.insert( definition.id ).second ) {
            throw std::runtime_error( std::string( kind ) + " '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            native_exists( definition.id ), definition.id, kind );
    }
}

template<typename Entries, typename NativeExists>
bool entry_is_staged( const Entries &entries, const std::string_view id,
                      const bool check_engine_state, const NativeExists &native_exists )
{
    // Bootstrap validates structure without consulting engine registries.
    // Resolve native and dependency-Mod references during apply validation.
    if( id.empty() ) {
        return false;
    }
    if( !check_engine_state ) {
        return true;
    }
    return std::any_of( entries.begin(), entries.end(), [id]( const auto & entry ) {
        return entry.definition->id == id;
    } ) || native_exists( std::string( id ) );
}

bool native_behavior_exists( const std::string &id )
{
    return string_id<behavior::node_t>( id ).is_valid();
}

bool native_effect_exists( const std::string &id )
{
    return detail::effect_type_registry_find( id ) != nullptr;
}

bool native_field_exists( const std::string &id )
{
    return field_type_str_id( id ).is_valid();
}

bool native_sub_body_exists( const std::string &id )
{
    return sub_bodypart_str_id( id ).is_valid();
}

bool native_body_exists( const std::string &id )
{
    return bodypart_str_id( id ).is_valid();
}

bool native_monster_exists( const std::string &id )
{
    return mtype_id( id ).is_valid();
}

bool damage_type_exists( const creatures_content_validation_index &index,
                         const bool check_engine_state, const std::string &id )
{
    return !id.empty() && ( !check_engine_state ||
                            ( index.defines_damage_type && index.defines_damage_type( id ) ) ||
                            damage_type_id( id ).is_valid() );
}

bool vitamin_id_exists( const creatures_content_validation_index &index,
                        const bool check_engine_state, const std::string &id )
{
    return !id.empty() && ( !check_engine_state ||
                            ( index.defines_vitamin && index.defines_vitamin( id ) ) ||
                            vitamin_id( id ).is_valid() );
}

void validate_monster_death_bindings(
    const std::map<std::string, std::string> &bindings,
    const std::vector<monster_registration> &monsters,
    const runtime &owner_runtime, const bool check_engine_state )
{
    for( const auto &[id, handler] : bindings ) {
        require_valid_id( id, "monster" );
        require_valid_id( handler, "monster death handler" );
        if( !entry_is_staged( monsters, id, check_engine_state, native_monster_exists ) ) {
            throw std::runtime_error( "death binding references unknown monster '" + id + "'" );
        }
        if( owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "monster '" + id + "' references missing death handler" );
        }
    }
}

void validate_behaviors( const std::vector<behavior_registration> &behaviors,
                         const runtime &owner_runtime, const bool check_engine_state )
{
    for( const auto &entry : behaviors ) {
        const auto &definition = *entry.definition;
        if( !definition.strategy.empty() &&
            behavior::strategy_map.count( definition.strategy ) == 0 ) {
            throw std::runtime_error( "behavior '" + definition.id + "' has unknown strategy" );
        }
        for( const std::string &child : definition.children ) {
            if( child.empty() || !entry_is_staged( behaviors, child, check_engine_state,
                                                   native_behavior_exists ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' references unknown child '" + child + "'" );
            }
        }
        for( const behavior_condition_definition_data &condition : definition.conditions ) {
            if( condition.policy.empty() ||
                ( !condition.native && owner_runtime.handlers.count( condition.policy ) == 0 ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' references missing condition policy '" +
                                          condition.policy + "'" );
            }
            if( condition.native && behavior::predicate_map.count( condition.policy ) == 0 ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' has unknown native predicate '" +
                                          condition.policy + "'" );
            }
        }
        if( definition.score ) {
            if( definition.score->policy.empty() ||
                ( !definition.score->native && owner_runtime.handlers.count(
                      definition.score->policy ) == 0 ) ||
                ( definition.score->native && behavior::score_predicate_map.count(
                      definition.score->policy ) == 0 ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' has an unknown score policy" );
            }
        }
    }
}

void validate_effect_types( const std::vector<effect_type_registration> &effect_types,
                            const creatures_content_validation_index &index,
                            const bool check_engine_state )
{
    const auto native_int = []( const std::int64_t value ) {
        return value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    };
    const auto effect_exists = [&]( const std::string_view id ) {
        return entry_is_staged( effect_types, id, check_engine_state, native_effect_exists );
    };
    for( const auto &entry : effect_types ) {
        const auto &definition = *entry.definition;
        if( definition.maximum_intensity <= 0 || !native_int( definition.maximum_intensity ) ||
            definition.maximum_effective_intensity < 0 ||
            !native_int( definition.maximum_effective_intensity ) ||
            definition.maximum_duration_turns < 0 ||
            !native_int( definition.maximum_duration_turns ) ||
            definition.intensity_duration_turns < 0 ||
            !native_int( definition.intensity_duration_turns ) ||
            !native_int( definition.duration_add_percent ) ||
            !native_int( definition.intensity_add_value ) ||
            !native_int( definition.intensity_decay_step ) ||
            definition.intensity_decay_tick < 0 ||
            !native_int( definition.intensity_decay_tick ) ||
            definition.death_chances.size() >
            static_cast<std::size_t>( definition.maximum_intensity ) ) {
            throw std::runtime_error( "effect type '" + definition.id +
                                      "' has invalid intensity or duration values" );
        }
        if( effect_message_ratings.count( definition.rating ) == 0 ) {
            throw std::runtime_error( "effect type '" + definition.id +
                                      "' has an invalid rating" );
        }
        if( !definition.death_event.empty() ) {
            const auto event = io::string_to_enum_optional<event_type>( definition.death_event );
            if( !event || *event == event_type::num_event_types ||
                cata::event::get_fields( *event ) !=
                cata::event::get_fields( event_type::dies_of_infection ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' requires a character death event" );
            }
        }
        for( const vitamin_rate_effect &modifier : definition.vitamin_modifiers ) {
            if( !vitamin_id_exists( index, check_engine_state, modifier.vitamin.str() ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown vitamin '" +
                                          modifier.vitamin.str() + "'" );
            }
        }
        for( const limb_score_effect &modifier : definition.limb_score_modifiers ) {
            const std::string &id = modifier.score_id.str();
            if( check_engine_state && !modifier.score_id.is_valid() &&
                !( index.defines_limb_score && index.defines_limb_score( id ) ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown limb score '" + id + "'" );
            }
        }
        for( const effect_dur_mod &modifier : definition.duration_modifiers ) {
            if( !effect_exists( modifier.effect_id.str() ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' scales unknown effect '" +
                                          modifier.effect_id.str() + "'" );
            }
        }
        for( const auto &[id, optional] : definition.resist_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown resistance effect '" + id + "'" );
            }
        }
        for( const auto &[id, optional] : definition.removes_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown removed effect '" + id + "'" );
            }
        }
        for( const auto &[id, optional] : definition.blocks_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown blocked effect '" + id + "'" );
            }
        }
    }
}

void validate_monster_attacks( const std::vector<monster_attack_registration> &monster_attacks,
                               const runtime &owner_runtime,
                               const creatures_content_validation_index &index,
                               const bool check_engine_state )
{
    const auto nonnegative_float = []( const double value ) {
        return value >= 0.0 && value <= std::numeric_limits<float>::max();
    };
    for( const auto &entry : monster_attacks ) {
        const auto &definition = *entry.definition;
        if( !std::isfinite( definition.cooldown ) || definition.cooldown < 0.0 ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' has an invalid cooldown" );
        }
        if( !definition.handler.empty() &&
            owner_runtime.handlers.count( definition.handler ) == 0 ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' references missing handler '" +
                                      definition.handler + "'" );
        }
        if( !definition.hit_handler.empty() && ( !definition.melee ||
                owner_runtime.handlers.count( definition.hit_handler ) == 0 ) ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' needs a melee attack and a registered hit handler" );
        }
        if( definition.melee ) {
            const monster_melee_definition &melee = *definition.melee;
            if( !definition.handler.empty() || melee.move_cost < 0 ||
                melee.move_cost > std::numeric_limits<int>::max() ||
                melee.minimum_hit_size < -1 ||
                melee.minimum_hit_size > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "monster attack '" + definition.id +
                                          "' has invalid melee options" );
            }
            if( melee.damage ) {
                for( const monster_melee_damage_definition &unit : *melee.damage ) {
                    if( !damage_type_exists( index, check_engine_state, unit.type ) ||
                        !nonnegative_float( unit.amount ) ||
                        !nonnegative_float( unit.armor_penetration ) ||
                        !nonnegative_float( unit.armor_multiplier ) ) {
                        throw std::runtime_error( "monster attack '" + definition.id +
                                                  "' has invalid melee damage" );
                    }
                }
            }
        }
    }
}

void validate_weakpoint_sets( const std::vector<weakpoint_set_registration> &weakpoint_sets,
                              const std::vector<effect_type_registration> &effect_types,
                              const runtime &owner_runtime, const bool check_engine_state )
{
    for( const auto &entry : weakpoint_sets ) {
        const auto &definition = *entry.definition;
        std::set<std::string> ids;
        for( const weakpoint_definition_data &point : definition.weakpoints ) {
            if( point.id.empty() || !ids.insert( point.id ).second ||
                !std::isfinite( point.coverage ) || point.coverage < 0.0 ) {
                throw std::runtime_error( "weakpoint set '" + definition.id +
                                          "' has invalid weakpoint metadata" );
            }
            for( const weakpoint_effect_definition_data &effect : point.effects ) {
                if( !effect.effect.empty() &&
                    !entry_is_staged( effect_types, effect.effect, check_engine_state,
                                      native_effect_exists ) ) {
                    throw std::runtime_error( "weakpoint '" + point.id +
                                              "' references unknown effect '" +
                                              effect.effect + "'" );
                }
                if( !effect.handler.empty() &&
                    owner_runtime.handlers.count( effect.handler ) == 0 ) {
                    throw std::runtime_error( "weakpoint '" + point.id +
                                              "' references missing handler '" +
                                              effect.handler + "'" );
                }
            }
        }
    }
}

void validate_field_types( const std::vector<field_type_registration> &field_types,
                           const std::vector<effect_type_registration> &effect_types,
                           const std::vector<body_part_registration> &body_parts,
                           const std::vector<monster_registration> &monsters,
                           const bool check_engine_state )
{
    for( const auto &entry : field_types ) {
        const auto &definition = *entry.definition;
        if( definition.intensity_levels.empty() ) {
            throw std::runtime_error( "field type '" + definition.id +
                                      "' requires at least one intensity" );
        }
        if( !definition.wandering_field.empty() &&
            !entry_is_staged( field_types, definition.wandering_field, check_engine_state,
                              native_field_exists ) ) {
            throw std::runtime_error( "field type '" + definition.id +
                                      "' references unknown wandering field" );
        }
        for( const field_intensity_definition_data &level : definition.intensity_levels ) {
            for( const field_effect_definition_data &effect : level.effects ) {
                if( !effect.effect.empty() &&
                    !entry_is_staged( effect_types, effect.effect, check_engine_state,
                                      native_effect_exists ) ) {
                    throw std::runtime_error( "field type '" + definition.id +
                                              "' references unknown effect '" +
                                              effect.effect + "'" );
                }
                if( !effect.body_part.empty() &&
                    !entry_is_staged( body_parts, effect.body_part, check_engine_state,
                                      native_body_exists ) ) {
                    throw std::runtime_error( "field type '" + definition.id +
                                              "' references unknown body part '" +
                                              effect.body_part + "'" );
                }
            }
        }
        for( const std::string &id : definition.immune_monsters ) {
            if( !entry_is_staged( monsters, id, check_engine_state, native_monster_exists ) ) {
                throw std::runtime_error( "field type '" + definition.id +
                                          "' references unknown immune monster '" + id + "'" );
            }
        }
        for( const std::string &id : definition.blocked_monsters ) {
            if( !entry_is_staged( monsters, id, check_engine_state, native_monster_exists ) ) {
                throw std::runtime_error( "field type '" + definition.id +
                                          "' references unknown blocked monster '" + id + "'" );
            }
        }
    }
}

void validate_sub_body_parts( const std::vector<sub_body_part_registration> &sub_body_parts,
                              const std::vector<body_part_registration> &body_parts,
                              const creatures_content_validation_index &index,
                              const bool check_engine_state )
{
    for( const auto &entry : sub_body_parts ) {
        const auto &definition = *entry.definition;
        if( !definition.parent.empty() &&
            !entry_is_staged( body_parts, definition.parent, check_engine_state,
                              native_body_exists ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown parent" );
        }
        if( !definition.opposite.empty() &&
            !entry_is_staged( sub_body_parts, definition.opposite, check_engine_state,
                              native_sub_body_exists ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown opposite" );
        }
        if( !definition.similar_body_part.empty() &&
            !entry_is_staged( sub_body_parts, definition.similar_body_part, check_engine_state,
                              native_sub_body_exists ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown similar part" );
        }
        for( const auto &damage : definition.unarmed_damage ) {
            if( !damage_type_exists( index, check_engine_state, damage.first ) ) {
                throw std::runtime_error( "sub body part '" + definition.id +
                                          "' references unknown damage type '" +
                                          damage.first + "'" );
            }
        }
    }
}

} // namespace

void creatures_content_transaction::impl::validate_core(
    const runtime &owner_runtime, const bool check_engine_state,
    const creatures_content_validation_index &index ) const
{
    validate_catalog( behaviors, "behavior", check_engine_state, native_behavior_exists );
    validate_catalog( effect_types, "effect type", check_engine_state, native_effect_exists );
    validate_catalog( monster_attacks, "monster attack", check_engine_state,
    []( const std::string & id ) {
        return detail::monster_attack_registry_find( id ) != nullptr;
    } );
    validate_catalog( weakpoint_sets, "weakpoint set", check_engine_state,
    []( const std::string & id ) {
        return weakpoints_id( id ).is_valid();
    } );
    validate_catalog( field_types, "field type", check_engine_state, native_field_exists );
    validate_catalog( sub_body_parts, "sub body part", check_engine_state, native_sub_body_exists );
    validate_catalog( wound_types, "wound", check_engine_state, []( const std::string & id ) {
        return wound_type_id( id ).is_valid();
    } );
    validate_catalog( body_parts, "body part", check_engine_state, native_body_exists );
    validate_catalog( wound_fixes, "wound fix", check_engine_state, []( const std::string & id ) {
        return wound_fix_id( id ).is_valid();
    } );
    validate_catalog( anatomies, "anatomy", check_engine_state, []( const std::string & id ) {
        return anatomy_id( id ).is_valid();
    } );
    validate_catalog( body_graphs, "body graph", check_engine_state, []( const std::string & id ) {
        return bodygraph_id( id ).is_valid();
    } );
    validate_catalog( monsters, "monster", check_engine_state, native_monster_exists );
    validate_catalog( morale_types, "morale type", check_engine_state,
    []( const std::string & id ) {
        return morale_type( id ).is_valid();
    } );
    validate_catalog( disease_types, "disease type", check_engine_state,
    []( const std::string & id ) {
        return diseasetype_id( id ).is_valid();
    } );
    validate_catalog( monster_flags, "monster flag", check_engine_state,
    []( const std::string & id ) {
        return mon_flag_str_id( id ).is_valid();
    } );
    validate_catalog( species, "species", check_engine_state, []( const std::string & id ) {
        return species_id( id ).is_valid();
    } );
    validate_catalog( emissions, "emission", check_engine_state, []( const std::string & id ) {
        return detail::emission_registry_find( id ) != nullptr;
    } );
    validate_catalog( monster_factions, "monster faction", check_engine_state,
    []( const std::string & id ) {
        return mfaction_str_id( id ).is_valid();
    } );
    validate_catalog( mutation_types, "mutation type", check_engine_state,
    []( const std::string & id ) {
        return detail::mutation_type_registry_contains( id );
    } );
    validate_catalog( connect_groups, "connect group", check_engine_state,
    []( const std::string & id ) {
        return detail::connect_group_registry_find( id ) != nullptr;
    } );
    validate_catalog( mutation_categories, "mutation category", check_engine_state,
    []( const std::string & id ) {
        return detail::mutation_category_registry_find( id ) != nullptr;
    } );
    validate_catalog( mutations, "mutation", check_engine_state, []( const std::string & id ) {
        return trait_id( id ).is_valid();
    } );

    validate_monster_death_bindings( monster_death_bindings, monsters, owner_runtime,
                                     check_engine_state );
    validate_behaviors( behaviors, owner_runtime, check_engine_state );
    validate_effect_types( effect_types, index, check_engine_state );
    validate_monster_attacks( monster_attacks, owner_runtime, index, check_engine_state );
    validate_weakpoint_sets( weakpoint_sets, effect_types, owner_runtime, check_engine_state );
    validate_field_types( field_types, effect_types, body_parts, monsters, check_engine_state );
    validate_sub_body_parts( sub_body_parts, body_parts, index, check_engine_state );
}

bool creatures_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state, const creatures_content_validation_index &index,
        std::string &error ) const
{
    try {
        pimpl_->validate_core( owner_runtime, check_engine_state, index );
        pimpl_->validate_entities( owner_runtime, check_engine_state, index );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_creatures.h"

namespace cata::lua_platform
{

bool creatures_content_transaction::validate( const runtime &, bool,
        const creatures_content_validation_index &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

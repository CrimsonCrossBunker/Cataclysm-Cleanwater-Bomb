#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::validate_items(
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context, validation_state &state ) const
{
    const auto *pimpl_ = this;
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    const auto native_int = []( const std::int64_t value ) {
        return value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    };
    const auto native_nonnegative_int = []( const std::int64_t value ) {
        return value >= 0 && value <= std::numeric_limits<int>::max();
    };
    const auto finite_native_float = []( const double value ) {
        return std::isfinite( value ) && std::fabs( value ) <= std::numeric_limits<float>::max();
    };
    static_cast<void>( &validate_op );
    static_cast<void>( &native_int );
    static_cast<void>( &native_nonnegative_int );
    static_cast<void>( &finite_native_float );
    std::vector<std::size_t> item_order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order( pimpl_->items,
    []( const item_registration & entry ) {
    return entry.definition->id;
},
[]( const item_registration & entry ) {
    return entry.definition->copy_from;
},
[check_engine_state]( const std::string & id ) {
    if( !check_engine_state ) {
            return true;
        }
        const generic_factory<itype> &factory = item_controller->get_generic_factory();
        return factory.is_valid( itype_id( id ) ) ||
               factory.find_abstract( id ) != nullptr;
    }, item_order, inheritance_error, "item" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : item_order ) {
        const item_registration &entry = pimpl_->items[index];
        const item_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "item" );
        if( definition.copy_from.empty() && ( definition.name.empty() || definition.symbol.empty() ) ) {
            throw std::runtime_error( "item '" + definition.id + "' requires a name and symbol" );
        }
        if( definition.has_color &&
            color_from_string( definition.color, report_color_error::no ) == c_unset ) {
            throw std::runtime_error( "item '" + definition.id + "' has an invalid color" );
        }
        if( definition.melee_to_hit && !native_int( *definition.melee_to_hit ) ) {
            throw std::runtime_error( "item '" + definition.id + "' has invalid melee accuracy" );
        }
        if( ( definition.stack_size && ( *definition.stack_size < 1 ||
                                         !native_int( *definition.stack_size ) ) ) ||
            ( definition.light && ( *definition.light < 0 ||
                                    *definition.light > std::numeric_limits<unsigned>::max() ) ) ||
            ( definition.max_worn && !native_int( *definition.max_worn ) ) ||
            ( definition.insulation && !finite_native_float( *definition.insulation ) ) ) {
            throw std::runtime_error( "item '" + definition.id + "' has invalid item properties" );
        }
        if( definition.reveal_map ) {
            const auto &reveal = *definition.reveal_map;
            if( !native_int( reveal.radius ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has invalid map reveal radius" );
            }
            for( const auto &terrain : reveal.terrains ) {
                require_valid_id( terrain.first, "map reveal terrain" );
            }
        }
        if( definition.variants ) {
            for( const auto &variant : *definition.variants ) {
                require_valid_id( variant.id, "item variant" );
                if( variant.weight < 0 || !native_int( variant.weight ) ||
                    ( variant.color && color_from_string( *variant.color, report_color_error::no ) == c_unset ) ) {
                    throw std::runtime_error( "item '" + definition.id + "' has an invalid variant '" +
                                              variant.id + "'" );
                }
            }
        }
        std::int64_t material_portions = 0;
        std::map<std::string, std::int64_t> portions_by_material;
        for( const material_part &material : definition.materials ) {
            if( material.id.empty() || ( check_engine_state &&
                                         state.material_ids.count( material.id ) == 0 &&
                                         !material_id( material.id ).is_valid() ) ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' references unknown material '" + material.id + "'" );
            }
            material_portions += material.portions;
            portions_by_material[material.id] += material.portions;
            if( material_portions > std::numeric_limits<int>::max() ||
                portions_by_material[material.id] > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "item '" + definition.id + "' has too many material portions" );
            }
        }
        for( const auto &[original, replacement] : definition.material_replacements ) {
            for( const material_id &id : {
                     original, replacement
                 } ) {
                if( id.is_empty() || ( check_engine_state &&
                                       state.material_ids.count( id.str() ) == 0 && !id.is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' replaces an unknown material '" + id.str() + "'" );
                }
            }
        }
        for( const auto *adjustment : {
                 &definition.melee_factors, &definition.melee_bonuses
             } ) {
            if( *adjustment ) {
                for( const auto &entry : ( *adjustment )->damage_map ) {
                    const damage_type_id &id = entry.first;
                    if( id.is_empty() || ( check_engine_state &&
                                           state.damage_type_ids.count( id.str() ) == 0 && !id.is_valid() &&
                                           id.str() != "all" && id.str() != "physical" &&
                                           id.str() != "non_physical" ) ) {
                        throw std::runtime_error( "item '" + definition.id +
                                                  "' adjusts an unknown damage type '" + id.str() + "'" );
                    }
                }
            }
        }
        for( const quality_level &quality : definition.qualities ) {
            if( quality.id.empty() || ( check_engine_state &&
                                        state.tool_quality_ids.count( quality.id ) == 0 &&
                                        !quality_id( quality.id ).is_valid() ) ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' references unknown quality '" + quality.id + "'" );
            }
            if( !native_int( quality.level ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has an invalid quality level" );
            }
        }
        if( definition.charged_qualities ) {
            std::set<std::string> ids;
            for( const quality_level &quality : *definition.charged_qualities ) {
                if( !ids.insert( quality.id ).second || quality.id.empty() ||
                    ( check_engine_state && state.tool_quality_ids.count( quality.id ) == 0 &&
                      !quality_id( quality.id ).is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has a duplicate or unknown charged quality '" +
                                              quality.id + "'" );
                }
            }
        }
        for( const std::string &flag : definition.flags ) {
            if( check_engine_state && state.json_flag_ids.count( flag ) == 0 && !flag_id( flag ).is_valid() ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' references unknown flag '" + flag + "'" );
            }
        }
        for( const auto &[damage, amount] : definition.melee_damage ) {
            if( damage.empty() || ( check_engine_state &&
                                    state.damage_type_ids.count( damage ) == 0 &&
                                    !damage_type_id( damage ).is_valid() ) ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' references unknown damage type '" + damage + "'" );
            }
            if( !finite_native_float( amount ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has invalid melee damage" );
            }
        }
        if( definition.ammunition ) {
            const item_definition_data::ammunition_data &ammo = *definition.ammunition;
            if( ammo.type.empty() ||
                ( check_engine_state && state.ammunition_type_ids.count( ammo.type ) == 0 &&
                  !ammotype( ammo.type ).is_valid() ) ||
                ( ammo.count && ( *ammo.count < 1 || !native_int( *ammo.count ) ) ) ||
                ( ammo.stack_size && ( *ammo.stack_size < 1 || !native_int( *ammo.stack_size ) ) ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has invalid ammunition values" );
            }
        }
        if( definition.tool ) {
            const auto &tool = *definition.tool;
            if( tool.ammo_types ) {
                for( const std::string &ammo : *tool.ammo_types ) {
                    if( ammo.empty() || ( check_engine_state &&
                                          state.ammunition_type_ids.count( ammo ) == 0 &&
                                          !ammotype( ammo ).is_valid() ) ) {
                        throw std::runtime_error( "item '" + definition.id + "' references unknown tool ammo '" + ammo +
                                                  "'" );
                    }
                }
            }
        }
        for( const auto &[ammo, capacity] : definition.magazine_ammo ) {
            if( ammo.empty() || capacity <= 0 || !native_int( capacity ) ||
                ( check_engine_state && state.ammunition_type_ids.count( ammo ) == 0 &&
                  !ammotype( ammo ).is_valid() ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has invalid magazine ammo" );
            }
        }
        for( const auto &[ammo, capacity] : definition.ammo_pocket ) {
            if( ammo.empty() || ( check_engine_state &&
                                  state.ammunition_type_ids.count( ammo ) == 0 &&
                                  !ammotype( ammo ).is_valid() ) ) {
                throw std::runtime_error( "item '" + definition.id + "' references unknown pocket ammo '" + ammo +
                                          "'" );
            }
        }
        if( definition.armor &&
            ( ( definition.armor->warmth && !native_int( *definition.armor->warmth ) ) ||
              ( definition.armor->max_worn && !native_int( *definition.armor->max_worn ) ) ) ) {
            throw std::runtime_error( "item '" + definition.id + "' has invalid armor values" );
        }
        for( const auto &authored : definition.pockets ) {
            const pocket_data &pocket = authored.native;
            for( const auto &[ammo, capacity] : pocket.ammo_restriction ) {
                if( ammo.is_empty() || ( check_engine_state &&
                                         state.ammunition_type_ids.count( ammo.str() ) == 0 &&
                                         !ammo.is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' references unknown pocket ammo '" + ammo.str() + "'" );
                }
            }
            if( check_engine_state && !pocket.default_magazine.is_null() &&
                !pocket.default_magazine.is_empty() &&
                state.declared_item_ids.count( pocket.default_magazine.str() ) == 0 &&
                !item::type_is_defined( pocket.default_magazine ) ) {
                throw std::runtime_error( "item '" + definition.id + "' references an unknown default magazine" );
            }
            for( const material_id &material : pocket.material_restriction ) {
                if( material.is_empty() || ( check_engine_state &&
                                             state.material_ids.count( material.str() ) == 0 &&
                                             !material.is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has an unknown container pocket material '" +
                                              material.str() + "'" );
                }
            }
            for( const flag_id &flag : pocket.get_flag_restrictions() ) {
                if( flag == flag_NULL || flag.str().empty() ||
                    ( check_engine_state && state.json_flag_ids.count( flag.str() ) == 0 && !flag.is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has an unknown container pocket flag '" + flag.str() + "'" );
                }
            }
            for( const itype_id &item_id : pocket.item_id_restriction ) {
                if( item_id.is_null() || item_id.str().empty() ||
                    ( check_engine_state && state.declared_item_ids.count( item_id.str() ) == 0 &&
                      !item::type_is_defined( item_id ) ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has an unknown container pocket item '" + item_id.str() + "'" );
                }
            }
        }
        for( const auto &portion : definition.armor_portions ) {
            if( !native_int( portion.encumbrance ) || !native_int( portion.coverage ) ||
                !finite_native_float( portion.material_thickness ) || portion.material_thickness < 0.0 ||
                !native_int( portion.environmental_protection ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has invalid armor portion values" );
            }
            for( const std::string &part : portion.covers ) {
                if( part.empty() || ( check_engine_state &&
                                      !ctx_defines( context.defines_body_part, part ) &&
                                      !bodypart_str_id( part ).is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id + "' references unknown body part '" + part +
                                              "'" );
                }
            }
            for( const std::string &part : portion.sub_parts ) {
                if( part.empty() || ( check_engine_state &&
                                      !ctx_defines( context.defines_sub_body_part, part ) &&
                                      !sub_bodypart_str_id( part ).is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id + "' references unknown body subpart '" + part +
                                              "'" );
                }
            }
            for( const std::string &material : portion.materials ) {
                if( material.empty() || ( check_engine_state &&
                                          state.material_ids.count( material ) == 0 &&
                                          !material_id( material ).is_valid() ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' references unknown armor material '" + material + "'" );
                }
            }
        }
        if( !definition.deploy_furniture.empty() && check_engine_state &&
            !( context.defines_furniture && context.defines_furniture( definition.deploy_furniture ) ) &&
            !furn_str_id( definition.deploy_furniture ).is_valid() ) {
            throw std::runtime_error( "item '" + definition.id + "' deploys unknown furniture '" +
                                      definition.deploy_furniture + "'" );
        }
        if( definition.activation ) {
            const auto &activation = *definition.activation;
            if( activation.move_cost < 0 || !native_int( activation.move_cost ) ) {
                throw std::runtime_error( "item '" + definition.id + "' has an invalid activation cost" );
            }
            for( const auto &effect : activation.effects ) {
                if( effect.id.empty() || effect.duration_turns < 0 || !native_int( effect.duration_turns ) ||
                    effect.intensity < 0 || !native_int( effect.intensity ) ) {
                    throw std::runtime_error( "item '" + definition.id + "' has invalid activation effect values" );
                }
            }
            for( const auto &dot : activation.damage_over_time ) {
                if( dot.damage_type.empty() || dot.duration_turns < 0 || !native_int( dot.duration_turns ) ||
                    !finite_native_float( dot.amount ) || dot.bodyparts.empty() ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has invalid activation damage_over_time values" );
                }
                if( check_engine_state && state.damage_type_ids.count( dot.damage_type ) == 0 &&
                    !damage_type_id( dot.damage_type ).is_valid() ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' references unknown damage type '" + dot.damage_type + "'" );
                }
                for( const std::string &bp : dot.bodyparts ) {
                    if( bp.empty() || ( check_engine_state &&
                                        !ctx_defines( context.defines_body_part, bp ) &&
                                        !bodypart_str_id( bp ).is_valid() ) ) {
                        throw std::runtime_error( "item '" + definition.id +
                                                  "' references unknown body part '" + bp + "'" );
                    }
                }
            }
        }
        if( definition.has_magazine_capacity &&
            ( definition.magazine_capacity <= 0 || !native_int( definition.magazine_capacity ) ) ) {
            throw std::runtime_error( "item '" + definition.id + "' has an invalid magazine capacity" );
        }
        if( definition.has_category &&
            ( definition.category.empty() || ( check_engine_state &&
                                               state.item_category_ids.count( definition.category ) == 0 &&
                                               !item_category_id( definition.category ).is_valid() ) ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references unknown category '" + definition.category + "'" );
        }
        if( definition.comestible ) {
            const item_definition_data::comestible_data &food = *definition.comestible;
            if( ( food.type != "FOOD" && food.type != "DRINK" && food.type != "MED" ) ||
                food.calories < 0 || food.calories > std::numeric_limits<int>::max() ||
                food.fun < std::numeric_limits<int>::min() ||
                food.fun > std::numeric_limits<int>::max() ||
                food.healthy < std::numeric_limits<int>::min() ||
                food.healthy > std::numeric_limits<int>::max() ||
                food.quench < std::numeric_limits<int>::min() ||
                food.quench > std::numeric_limits<int>::max() ||
                food.spoils_in_turns < 0 ||
                food.spoils_in_turns > std::numeric_limits<int>::max() ||
                !finite_native_float( food.freezing_point_celsius ) ||
                food.charges < 0 || food.charges > std::numeric_limits<int>::max() ||
                food.stack_size < 0 ||
                food.stack_size > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' has invalid comestible values" );
            }
            for( const auto &[vitamin_key, amount] : food.vitamins ) {
                if( vitamin_key.empty() ||
                    ( check_engine_state && state.vitamin_ids.count( vitamin_key ) == 0 &&
                      !vitamin_id( vitamin_key ).is_valid() ) ||
                    amount < std::numeric_limits<int>::min() ||
                    amount > std::numeric_limits<int>::max() ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' references an invalid vitamin '" +
                                              vitamin_key + "'" );
                }
            }
        }
        if( definition.default_container &&
            ( definition.default_container->empty() ||
              ( *definition.default_container != "null" &&
                state.declared_item_ids.count( *definition.default_container ) == 0 &&
                check_engine_state && !item::type_is_defined( itype_id( *definition.default_container ) ) ) ) ) {
            throw std::runtime_error( "item '" + definition.id + "' references an unknown default container" );
        }
        if( definition.book ) {
            const item_definition_data::book_data &book = *definition.book;
            if( ( check_engine_state && !book.skill.empty() &&
                  book.skill != skill_id::NULL_ID().str() &&
                  state.skill_ids.count( book.skill ) == 0 && !skill_id( book.skill ).is_valid() ) ||
                !native_int( book.required_level ) || !native_int( book.maximum_level ) ||
                book.intelligence < 0 ||
                book.intelligence > std::numeric_limits<int>::max() ||
                book.read_time_turns < 0 ||
                book.read_time_turns > std::numeric_limits<int>::max() ||
                book.fun < std::numeric_limits<int>::min() ||
                book.fun > std::numeric_limits<int>::max() ||
                book.chapters < 0 || book.chapters > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' has invalid book values" );
            }
            for( const book_proficiency_bonus &bonus : book.proficiencies ) {
                if( bonus.id.is_empty() ||
                    ( check_engine_state && state.proficiency_ids.count( bonus.id.str() ) == 0 &&
                      !bonus.id.is_valid() ) ||
                    !( bonus.time_factor >= 0.0f && bonus.time_factor < 1.0f ) ||
                    !( bonus.fail_factor >= 0.0f && bonus.fail_factor < 1.0f ) ||
                    !( bonus.cap > 0.0f && bonus.cap <= 1.0f ) ) {
                    throw std::runtime_error( "item '" + definition.id +
                                              "' has an invalid book proficiency bonus" );
                }
            }
        }
        for( const std::string &spell : definition.learned_spells ) {
            require_valid_id( spell, "learnable spell" );
        }
        const auto &item_factory = item_controller->get_generic_factory();
        const bool exists = definition.is_abstract ?
                            item_factory.find_abstract( definition.id ) != nullptr :
                            item_factory.is_valid( itype_id( definition.id ) );
        validate_op( entry.operation, exists,
                     definition.id, "item" );
        if( !definition.use_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.use_handler ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references missing handler '" + definition.use_handler + "'" );
        }
        if( !definition.tick_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.tick_handler ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references missing tick handler '" + definition.tick_handler + "'" );
        }
        if( !definition.consume_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.consume_handler ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' references missing consumption handler '" +
                                      definition.consume_handler + "'" );
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

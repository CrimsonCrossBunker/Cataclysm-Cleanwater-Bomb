#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::validate_professions_and_widgets(
    const runtime &owner_runtime, const bool check_engine_state,
    const character_content_validation_index &index ) const
{
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    const auto *pimpl_ = this;
    std::set<std::string> profession_ids;
    const auto staged_item_group = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_item_group, id );
    };
    const auto staged_proficiency = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_proficiency, id );
    };
    const auto staged_addiction = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_addiction, id );
    };
    const auto staged_achievement = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_achievement, id );
    };
    const auto staged_monster = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_monster, id );
    };
    const auto staged_martial_art = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->martial_arts, id );
    };
    const auto staged_trait_group = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_trait_group, id );
    };
    const auto staged_body_part = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_body_part, id );
    };
    const auto staged_body_graph = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_body_graph, id );
    };
    const auto staged_bionic = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->bionics, id );
    };
    const auto staged_spell = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->spells, id );
    };
    for( const profession_registration &entry : pimpl_->professions ) {
        if( !profession_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "profession '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    for( const profession_registration &entry : pimpl_->professions ) {
        const profession_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "profession" );
        if( !definition.start_handler.empty() &&
            owner_runtime.handlers.count( definition.start_handler ) == 0 ) {
            throw std::runtime_error(
                "profession '" + definition.id +
                "' references missing start handler '" +
                definition.start_handler + "'" );
        }
        if( definition.name_male.empty() || definition.name_female.empty() ||
            definition.description_male.empty() || definition.description_female.empty() ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' requires gendered names, descriptions, and one registration" );
        }
        if( !fits_native_int( definition.points ) ||
            ( definition.starting_cash && !fits_native_int( *definition.starting_cash ) ) ||
            !fits_native_int( definition.age_lower ) ||
            !fits_native_int( definition.age_upper ) ||
            definition.age_lower < 0 || definition.age_upper < definition.age_lower ||
            !fits_native_int( definition.martial_arts_choice_amount ) ||
            definition.martial_arts_choice_amount < 0 ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' has values outside the native range" );
        }
        if( definition.hard_requirement && definition.requirements.empty() ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' cannot have a hard requirement without achievements" );
        }
        for( const std::string *group : {
                 &definition.items_both, &definition.items_male, &definition.items_female
             } ) {
            require_valid_id( *group, "profession item group" );
            if( check_engine_state && !staged_item_group( *group ) &&
                !item_group::group_is_defined( item_group_id( *group ) ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' references unknown item group '" + *group + "'" );
            }
        }
        if( check_engine_state && !definition.no_bonus.empty() &&
            !index_defines( index.defines_item,  definition.no_bonus ) &&
            !item::type_is_defined( itype_id( definition.no_bonus ) ) ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' references unknown no-bonus item '" +
                                      definition.no_bonus + "'" );
        }
        if( check_engine_state && !definition.starting_vehicle.empty() &&
            !index_defines( index.defines_vehicle, definition.starting_vehicle ) &&
            !vproto_id( definition.starting_vehicle ).is_valid() ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' references unknown vehicle '" +
                                      definition.starting_vehicle + "'" );
        }
        if( check_engine_state && !staged_trait_group( definition.npc_background ) &&
            mutation_branch::get_group(
                trait_group::Trait_group_tag( definition.npc_background ) ) == nullptr ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' references unknown NPC background '" +
                                      definition.npc_background + "'" );
        }

        std::set < std::string > unique;
        for( const std::string &achievement : definition.requirements ) {
            require_valid_id( achievement, "profession achievement" );
            if( !unique.insert( achievement ).second ||
                ( check_engine_state && !staged_achievement( achievement ) &&
                  !achievement_id( achievement ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate achievement '" +
                                          achievement + "'" );
            }
        }
        unique.clear();
        for( const auto &[skill, level] : definition.skills ) {
            require_valid_id( skill, "profession skill" );
            if( !fits_native_int( level ) || level < 0 ||
                !unique.insert( skill ).second ||
                ( check_engine_state && !index_defines( index.defines_skill,  skill ) &&
                  !skill_id( skill ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or invalid skill '" +
                                          skill + "'" );
            }
        }
        unique.clear();
        for( const profession_addiction_definition_data &value : definition.addictions ) {
            require_valid_id( value.type, "profession addiction" );
            if( !fits_native_int( value.intensity ) || value.intensity <= 0 ||
                !unique.insert( value.type ).second ||
                ( check_engine_state && !staged_addiction( value.type ) &&
                  !addiction_id( value.type ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or invalid addiction '" +
                                          value.type + "'" );
            }
        }
        unique.clear();
        for( const std::string &bionic : definition.cbms ) {
            require_valid_id( bionic, "profession CBM" );
            if( !unique.insert( bionic ).second ||
                ( check_engine_state && !staged_bionic( bionic ) &&
                  !bionic_id( bionic ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate CBM '" + bionic + "'" );
            }
        }
        unique.clear();
        for( const std::string &proficiency : definition.proficiencies ) {
            require_valid_id( proficiency, "profession proficiency" );
            if( !unique.insert( proficiency ).second ||
                ( check_engine_state && !staged_proficiency( proficiency ) &&
                  !proficiency_id( proficiency ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate proficiency '" +
                                          proficiency + "'" );
            }
        }
        unique.clear();
        for( const std::string &recipe : definition.recipes ) {
            require_valid_id( recipe, "profession recipe" );
            if( !unique.insert( recipe ).second ||
                ( check_engine_state && !index_defines( index.defines_recipe,  recipe ) &&
                  !recipe_id( recipe ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate recipe '" + recipe + "'" );
            }
        }

        unique.clear();
        for( const profession_trait_definition_data &value : definition.traits ) {
            require_valid_id( value.trait, "profession trait" );
            const trait_id trait( value.trait );
            const bool staged = index_defines( index.defines_trait, value.trait );
            if( !unique.insert( value.trait ).second ||
                ( check_engine_state && !staged && !trait.is_valid() ) ||
                ( check_engine_state && !staged && !value.variant.empty() && trait.is_valid() &&
                  trait->variant( value.variant ) == nullptr ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or invalid trait '" +
                                          value.trait + "'" );
            }
        }
        for( const std::string &trait : definition.forbidden_traits ) {
            require_valid_id( trait, "profession forbidden trait" );
            if( !unique.insert( trait ).second ||
                ( check_engine_state && !index_defines( index.defines_trait, trait ) &&
                  !trait_id( trait ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or contradictory trait '" +
                                          trait + "'" );
            }
        }
        unique.clear();
        for( const std::string &flag : definition.flags ) {
            if( flag.empty() || !unique.insert( flag ).second ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an empty or duplicate flag" );
            }
        }
        unique.clear();
        for( const std::string &hobby : definition.hobbies ) {
            require_valid_id( hobby, "profession hobby" );
            if( !unique.insert( hobby ).second ||
                ( check_engine_state && profession_ids.count( hobby ) == 0 &&
                  !profession_id( hobby ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate hobby '" + hobby + "'" );
            }
        }
        unique.clear();
        for( const std::string &style : definition.martial_arts ) {
            require_valid_id( style, "profession martial art" );
            if( !unique.insert( style ).second ||
                ( check_engine_state && !staged_martial_art( style ) &&
                  !matype_id( style ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate martial art '" + style + "'" );
            }
        }
        for( const std::string &style : definition.martial_arts_choices ) {
            require_valid_id( style, "profession martial-art choice" );
            if( !unique.insert( style ).second ||
                ( check_engine_state && !staged_martial_art( style ) &&
                  !matype_id( style ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or contradictory martial-art choice '" +
                                          style + "'" );
            }
        }
        if( !definition.martial_arts_choices.empty() &&
            definition.martial_arts_choice_amount >
            static_cast < std::int64_t >( definition.martial_arts_choices.size() ) ) {
            throw std::runtime_error( "profession '" + definition.id +
                                      "' requests more martial arts than it offers" );
        }
        unique.clear();
        std::int64_t total_pets = 0;
        for( const auto &[monster, amount] : definition.pets ) {
            require_valid_id( monster, "profession pet" );
            if( !fits_native_int( amount ) || amount <= 0 || amount > 4096 ||
                total_pets > 4096 - amount || !unique.insert( monster ).second ||
                ( check_engine_state && !staged_monster( monster ) &&
                  !mtype_id( monster ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or invalid pet '" + monster + "'" );
            }
            total_pets += amount;
        }
        unique.clear();
        for( const auto &[spell, level] : definition.spells ) {
            require_valid_id( spell, "profession spell" );
            if( !fits_native_int( level ) || level < 0 ||
                !unique.insert( spell ).second ||
                ( check_engine_state && !staged_spell( spell ) &&
                  !spell_id( spell ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown, duplicate, or invalid spell '" + spell + "'" );
            }
        }
        unique.clear();
        for( const std::string &mission : definition.missions ) {
            require_valid_id( mission, "profession mission" );
            if( !unique.insert( mission ).second ||
                ( check_engine_state && !defines_mission_definition( mission ) &&
                  !mission_type_id( mission ).is_valid() ) ) {
                throw std::runtime_error( "profession '" + definition.id +
                                          "' has an unknown or duplicate mission '" + mission + "'" );
            }
        }
        validate_op( entry.operation, profession_id( definition.id ).is_valid(),
                     definition.id, "profession" );
    }

    for( const profession_patch &patch : pimpl_->profession_patches ) {
        require_valid_id( patch.target.str(), "profession patch target" );
        if( check_engine_state && profession_ids.count( patch.target.str() ) == 0 &&
            !patch.target.is_valid() ) {
            throw std::runtime_error( "unknown profession '" + patch.target.str() + "'" );
        }
        for( const std::string &flag : patch.remove_flags ) {
            require_valid_id( flag, "profession flag" );
        }
    }

    std::set < std::string > profession_group_ids;
    for( const profession_group_registration &entry : pimpl_->profession_groups ) {
        const profession_group_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "profession group" );
        if( !profession_group_ids.insert( definition.id ).second ||
            definition.professions.empty() ) {
            throw std::runtime_error( "profession group '" + definition.id +
                                      "' needs a unique id and at least one profession" );
        }
        std::set < std::string > professions;
        for( const std::string &profession : definition.professions ) {
            if( !professions.insert( profession ).second ||
                ( check_engine_state && profession_ids.count( profession ) == 0 &&
                  !profession_id( profession ).is_valid() ) ) {
                throw std::runtime_error( "profession group '" + definition.id +
                                          "' has an unknown or duplicate profession '" +
                                          profession + "'" );
            }
        }
        validate_op( entry.operation,
                     profession_group_id( definition.id ).is_valid(),
                     definition.id, "profession group" );
    }

    std::set < std::string > widget_ids;
    for( const widget_registration &entry : pimpl_->widgets ) {
        if( !widget_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "widget '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    const auto validate_widget_reference = [check_engine_state, &widget_ids](
    const std::string & owner, const std::string & child ) {
        if( child.empty() ||
            ( check_engine_state && widget_ids.count( child ) == 0 &&
              !widget_id( child ).is_valid() ) ) {
            throw std::runtime_error( "widget '" + owner +
                                      "' references unknown child widget '" + child + "'" );
        }
    };
    const auto validate_widget_clause = [&owner_runtime, &validate_widget_reference](
                                            const std::string & owner,
    const widget_clause_definition_data & clause ) {
        if( !fits_native_int( clause.value ) ) {
            throw std::runtime_error( "widget '" + owner +
                                      "' has a clause value outside the native range" );
        }
        if( !clause.color.empty() &&
            color_from_string( clause.color, report_color_error::no ) == c_unset ) {
            throw std::runtime_error( "widget '" + owner +
                                      "' has an unknown clause color '" + clause.color + "'" );
        }
        if( !clause.condition_handler.empty() &&
            owner_runtime.handlers.count( clause.condition_handler ) == 0 ) {
            throw std::runtime_error( "widget '" + owner +
                                      "' references missing condition handler '" +
                                      clause.condition_handler + "'" );
        }
        for( const std::string &child : clause.widgets ) {
            validate_widget_reference( owner, child );
        }
    };
    for( const widget_registration &entry : pimpl_->widgets ) {
        const widget_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "widget" );

        if( !fits_native_int( definition.width ) || definition.width < 0 ||
            !fits_native_int( definition.height ) || definition.height < 0 ||
            ( definition.padding &&
              ( !fits_native_int( *definition.padding ) || *definition.padding < 0 ) ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has dimensions outside the native range" );
        }
        static const std::set < std::string > styles = {
            "number", "graph", "text", "symbol", "legend", "widget",
            "layout", "sidebar", "clause"
        };
        static const std::set < std::string > arrangements = {
            "columns", "minimum_columns", "rows"
        };
        if( styles.count( definition.style ) == 0 ||
            arrangements.count( definition.arrange ) == 0 ||
            ( definition.fill != "bucket" && definition.fill != "pool" ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has an unknown style, arrangement, or fill mode" );
        }
        if( definition.style == "sidebar" &&
            ( !definition.separator || !definition.padding ) ) {
            throw std::runtime_error( "sidebar widget '" + definition.id +
                                      "' requires an explicit separator and padding" );
        }
        if( !definition.variable.empty() &&
            !io::string_to_enum_optional < widget_var > ( definition.variable ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has unknown variable '" + definition.variable + "'" );
        }
        if( definition.variable == "custom" ) {
            if( definition.custom_handler.empty() ||
                owner_runtime.handlers.count( definition.custom_handler ) == 0 ) {
                throw std::runtime_error( "custom widget '" + definition.id +
                                          "' requires a registered Lua value handler" );
            }
        } else if( !definition.custom_handler.empty() ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has a custom handler but is not a custom variable" );
        }
        if( !definition.direction.empty() &&
            !io::string_to_enum_optional < cardinal_direction > ( definition.direction ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has unknown direction '" + definition.direction + "'" );
        }
        if( !io::string_to_enum_optional < widget_alignment > ( definition.text_align ) ||
            !io::string_to_enum_optional < widget_alignment > ( definition.label_align ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' has an unknown alignment" );
        }
        std::set < std::string > unique;
        for( const std::string &bodypart : definition.bodyparts ) {
            require_valid_id( bodypart, "widget body part" );
            if( !unique.insert( bodypart ).second ||
                ( check_engine_state && !staged_body_part( bodypart ) &&
                  !bodypart_str_id( bodypart ).is_valid() ) ) {
                throw std::runtime_error( "widget '" + definition.id +
                                          "' has an unknown or duplicate body part '" + bodypart + "'" );
            }
        }
        if( check_engine_state && !definition.body_graph.empty() &&
            !staged_body_graph( definition.body_graph ) &&
            !bodygraph_id( definition.body_graph ).is_valid() ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' references unknown body graph '" +
                                      definition.body_graph + "'" );
        }
        for( const std::string &color : definition.colors ) {
            if( color.empty() ||
                color_from_string( color, report_color_error::no ) == c_unset ) {
                throw std::runtime_error( "widget '" + definition.id +
                                          "' has unknown color '" + color + "'" );
            }
        }
        if( !definition.breaks.empty() &&
            ( definition.colors.empty() ||
              definition.breaks.size() + 1 != definition.colors.size() ) ) {
            throw std::runtime_error( "widget '" + definition.id +
                                      "' requires one fewer break than colors" );
        }
        std::int64_t previous_break = std::numeric_limits < std::int64_t >::min();
        for( const std::int64_t value : definition.breaks ) {
            if( !fits_native_int( value ) || value <= previous_break ) {
                throw std::runtime_error( "widget '" + definition.id +
                                          "' requires increasing native-integer breaks" );
            }
            previous_break = value;
        }
        unique.clear();
        for( const std::string &flag : definition.flags ) {
            require_valid_id( flag, "widget flag" );
            if( !unique.insert( flag ).second ||
                ( check_engine_state && !index_defines( index.defines_json_flag,  flag ) &&
                  !flag_id( flag ).is_valid() ) ) {
                throw std::runtime_error( "widget '" + definition.id +
                                          "' has an unknown or duplicate flag '" + flag + "'" );
            }
        }
        for( const std::string &child : definition.widgets ) {
            validate_widget_reference( definition.id, child );
        }
        for( const widget_clause_definition_data &clause : definition.clauses ) {
            validate_widget_clause( definition.id, clause );
        }
        if( definition.default_clause ) {
            validate_widget_clause( definition.id, *definition.default_clause );
        }
        validate_op( entry.operation, widget_id( definition.id ).is_valid(),
                     definition.id, "widget" );
    }
    for( const sidebar_extension &extension : pimpl_->sidebar_extensions ) {
        require_valid_id( extension.target.str(), "sidebar" );
        if( check_engine_state && widget_ids.count( extension.target.str() ) == 0 &&
            !extension.target.is_valid() ) {
            throw std::runtime_error( "unknown sidebar '" + extension.target.str() + "'" );
        }
        for( const widget_id &child : extension.children ) {
            require_valid_id( child.str(), "child widget" );
            validate_widget_reference( extension.target.str(), child.str() );
        }
    }
    if( check_engine_state && ( !pimpl_->widgets.empty() || !pimpl_->sidebar_extensions.empty() ) ) {
        std::map<widget_id, widget> extended_sidebars;
        for( const sidebar_extension &extension : pimpl_->sidebar_extensions ) {
            const auto staged = std::find_if( pimpl_->widgets.begin(), pimpl_->widgets.end(),
            [&extension]( const widget_registration & entry ) {
                return entry.definition->id == extension.target.str();
            } );
            auto [sidebar, added] = extended_sidebars.try_emplace( extension.target );
            widget &target = sidebar->second;
            if( added && staged != pimpl_->widgets.end() ) {
                target._style = staged->definition->style;
                for( const std::string &child : staged->definition->widgets ) {
                    target._widgets.emplace_back( child );
                }
                target.child_list_edits.push_back( { pimpl_->owner, true, target._widgets, {} } );
            } else if( added ) {
                target = extension.target.obj();
            }
            if( target._style != "sidebar" ) {
                throw std::runtime_error( "widget '" + extension.target.str() + "' is not a sidebar" );
            }
            target.append_sidebar_children( pimpl_->owner, extension.children );
        }
        std::map < std::string, std::vector < std::string>> graph;
        for( const widget &value : widget::get_all() ) {
            std::vector < std::string > &children = graph[value.getId().str()];
            const auto extended = extended_sidebars.find( value.getId() );
            const auto &layout = extended == extended_sidebars.end() ?
                                 value._widgets : extended->second._widgets;
            for( const widget_id &child : layout ) {
                children.push_back( child.str() );
            }
            for( const widget_clause &clause : value._clauses ) {
                for( const widget_id &child : clause.widgets ) {
                    children.push_back( child.str() );
                }
            }
            for( const widget_id &child : value._default_clause.widgets ) {
                children.push_back( child.str() );
            }
        }
        for( const widget_registration &entry : pimpl_->widgets ) {
            const widget_definition_data &definition = *entry.definition;
            std::vector < std::string > &children = graph[definition.id];
            children = definition.widgets;
            const auto extended = extended_sidebars.find( widget_id( definition.id ) );
            if( extended != extended_sidebars.end() ) {
                children.clear();
                for( const widget_id &child : extended->second._widgets ) {
                    children.push_back( child.str() );
                }
            }
            for( const widget_clause_definition_data &clause : definition.clauses ) {
                children.insert( children.end(), clause.widgets.begin(), clause.widgets.end() );
            }
            if( definition.default_clause ) {
                children.insert( children.end(), definition.default_clause->widgets.begin(),
                                 definition.default_clause->widgets.end() );
            }
        }
        std::map < std::string, int > state;
        std::function < void( const std::string & ) > visit = [&]( const std::string & id ) {
            if( state[id] == 2 ) {
                return;
            }
            if( state[id] == 1 ) {
                throw std::runtime_error( "widget layout graph contains a cycle at '" + id + "'" );
            }
            state[id] = 1;
            const auto found = graph.find( id );
            if( found != graph.end() ) {
                for( const std::string &child : found->second ) {
                    visit( child );
                }
            }
            state[id] = 2;
        };
        for( const widget_registration &entry : pimpl_->widgets ) {
            visit( entry.definition->id );
        }
        for( const sidebar_extension &extension : pimpl_->sidebar_extensions ) {
            visit( extension.target.str() );
        }
    }

}

bool character_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state, const character_content_validation_index &index,
        std::string &error ) const
{
    try {
        pimpl_->validate_professions_and_widgets( owner_runtime, check_engine_state, index );
        pimpl_->validate_enchantments_and_bionics( owner_runtime, check_engine_state, index );
        pimpl_->validate_spells_and_missions( owner_runtime, check_engine_state, index );
        pimpl_->validate_combat_and_movement( owner_runtime, check_engine_state, index );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_character.h"

namespace cata::lua_platform
{

bool character_content_transaction::validate( const runtime &, bool,
        const character_content_validation_index &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

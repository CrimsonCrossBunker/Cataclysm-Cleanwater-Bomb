#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool world_content_transaction::apply( std::string &error )
{
    if( pimpl_->applied ) {
        error = "world content transaction was already applied";
        return false;
    }
    if( pimpl_->handle_token->state != lifecycle::building ) {
        error = "world content transaction is no longer building";
        return false;
    }
    pimpl_->handle_token->state = lifecycle::applying;
    try {
        pimpl_->apply_faction();
        pimpl_->apply_npc_class();
        pimpl_->apply_npc();
        pimpl_->apply_overmap_terrain();
        pimpl_->apply_overmap_special();
        pimpl_->apply_vehicle_part( error );
        pimpl_->apply_vehicle();
        pimpl_->apply_mapgens();
        pimpl_->handle_token->state = lifecycle::building;
        pimpl_->applied = true;
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

void world_content_transaction::impl::apply_faction()
{
    for( const registration<faction_data> &entry : factions ) {
        const faction_data &source = *entry.definition;
        const faction_id id( source.id );
        std::vector<faction_template> &registry = detail::faction_template_registry();
        const auto previous = std::find_if( registry.begin(), registry.end(),
        [&id]( const faction_template & value ) {
            return value.id == id;
        } );
        faction_undo.emplace_back(
            id, previous == registry.end() ? std::nullopt :
            std::optional<faction_template>( *previous ) );
        if( previous != registry.end() ) {
            registry.erase( previous );
        }
        faction_template native;
        native.id = id;
        native.set_name( source.name );
        native.desc = source.description.native();
        native.likes_u = source.likes;
        native.respects_u = source.respects;
        native.trusts_u = source.trusts;
        native.known_by_u = source.known;
        native.size = source.size;
        native.power = source.power;
        native.wealth = source.wealth;
        native.steal_persist = source.steal_persist;
        native.consumes_food = source.consumes_food;
        native.lone_wolf_faction = source.lone_wolf;
        native.limited_area_claim = source.limited_area;
        if( !source.currency.empty() ) {
            native.currency = itype_id( source.currency );
        } else {
            native.currency = itype_id::NULL_ID();
        }
        native.mon_faction = mfaction_str_id( source.monster_faction );
        if( source.food_calories > 0 || !source.food_vitamins.empty() ) {
            nutrients supply;
            supply.calories = static_cast<std::int64_t>( source.food_calories ) * 1000;
            for( const auto &[vitamin, amount] : source.food_vitamins ) {
                supply.set_vitamin( vitamin_id( vitamin ), amount );
            }
            native.add_to_food_supply( { { calendar::turn_zero, std::move( supply ) } } );
        }
        for( const price_rule_data &rule : source.price_rules ) {
            icg_entry base{ itype_id( rule.item ), item_category_id( rule.category ),
                            item_group_id( rule.group ), rule.message.native(), {}, {} };
            if( !rule.condition_handler.empty() ) {
                const std::string mod = owner;
                const std::string owner_id = source.id;
                const std::string selector_kind = !rule.item.empty() ? "item" :
                                                  !rule.group.empty() ? "group" :
                                                  !rule.category.empty() ? "category" : "all";
                const std::string selector_id = !rule.item.empty() ? rule.item :
                                                !rule.group.empty() ? rule.group : rule.category;
                const std::string handler = rule.condition_handler;
                base.platform_condition = [mod, owner_id, selector_kind, selector_id,
                                           handler]( const item * candidate,
                const npc & shopkeeper, const Character & customer ) {
                    return invoke_shop_condition_handler(
                               mod, owner_id, "faction_price_rule", selector_kind,
                               selector_id, handler, candidate, shopkeeper, customer ).value_or( false );
                };
            }
            faction_price_rule native_rule( base );
            native_rule.markup = rule.markup;
            native_rule.premium = rule.premium;
            native_rule.fixed_adj = rule.fixed_adjustment;
            native_rule.price = rule.price;
            native.price_rules.push_back( std::move( native_rule ) );
        }
        if( !source.currency.empty() ) {
            native.price_rules.emplace_back( native.currency, 1.0, 0.0 );
        }
        for( const auto &[target, flags] : source.relations ) {
            std::bitset<static_cast<std::size_t>( npc_factions::relationship::rel_types )> bits;
            for( const std::string &flag : flags ) {
                const auto relation = npc_factions::relation_strs.find( flag );
                if( relation == npc_factions::relation_strs.end() ) {
                    throw std::runtime_error( "faction '" + source.id +
                                              "' has unknown relation flag '" + flag + "'" );
                }
                bits.set( static_cast<std::size_t>( relation->second ) );
            }
            native.relations[target] = bits;
        }
        for( const faction_epilogue_data_definition &epilogue : source.epilogues ) {
            faction_epilogue_data native_epilogue;
            native_epilogue.epilogue = snippet_id( epilogue.id );
            native_epilogue.power_min = epilogue.power_min;
            native_epilogue.power_max = epilogue.power_max;
            for( const faction_epilogue_condition_data &condition :
                 epilogue.dynamic ) {
                faction_power_spec native_condition;
                native_condition.faction = faction_id( condition.faction );
                native_condition.power_min = condition.power_min;
                native_condition.power_max = condition.power_max;
                native_epilogue.dynamic_conditions.push_back(
                    native_condition );
            }
            native.epilogue_data.push_back( std::move( native_epilogue ) );
        }
        registry.push_back( std::move( native ) );
    }
}

void world_content_transaction::impl::apply_npc_class()
{
    for( const registration<npc_class_data> &entry : npc_classes ) {
        const npc_class_data &source = *entry.definition;
        const npc_class_id id( source.id );
        npc_class_undo.emplace_back(
            id, id.is_valid() ? std::optional<npc_class>( id.obj() ) : std::nullopt );
        npc_class native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.name = source.name.native();
        native.job_description = source.job_description.native();
        native.common = source.common;
        native.common_spawn_weight = source.common_spawn_weight;
        native.sells_belongings = source.sells_belongings;
        native.worn_override = item_group_id( source.worn );
        native.carry_override = item_group_id( source.carry );
        native.weapon_override = item_group_id( source.weapon );
        native.bye_message_override = source.bye_message;
        native.traits = trait_group::Trait_group_tag( source.traits );
        native.shop_cons_rates_id = shopkeeper_cons_rates_id( source.consumption_rates );
        native.shop_blacklist_id = shopkeeper_blacklist_id( source.blacklist );
        native.shop_whitelist_id = shopkeeper_whitelist_id( source.whitelist );
        native.restock_interval = time_duration::from_minutes( source.restock_minutes );
        native.work_hours_ = source.work_hours;
        native.bonus_str = make_distribution( source.strength );
        native.bonus_dex = make_distribution( source.dexterity );
        native.bonus_int = make_distribution( source.intelligence );
        native.bonus_per = make_distribution( source.perception );
        native.bonus_aggression = make_distribution( source.aggression );
        native.bonus_bravery = make_distribution( source.bravery );
        native.bonus_collector = make_distribution( source.collector );
        native.bonus_altruism = make_distribution( source.altruism );
        for( const auto &[category, rounds] : source.mutation_rounds ) {
            native.mutation_rounds[mutation_category_id( category )] =
                make_distribution( rounds );
        }
        for( const auto &[skill, value] : source.skills ) {
            native.skills[skill_id( skill )] = make_distribution( value );
        }
        for( const auto &[skill, value] : source.bonus_skills ) {
            native.bonus_skills[skill_id( skill )] = make_distribution( value );
        }
        for( const auto &[spell, level] : source.spells ) {
            native._starting_spells[spell_id( spell )] = level;
        }
        for( const auto &[bionic, chance] : source.bionics ) {
            native.bionic_list[bionic_id( bionic )] = chance;
        }
        for( const std::string &proficiency : source.proficiencies ) {
            native._starting_proficiencies.emplace_back( proficiency );
        }
        for( const shop_group_data &group : source.shop_groups ) {
            shopkeeper_item_group native_group( group.id, group.trust,
                                                group.strict, group.rigid );
            if( !group.refusal.empty() ) {
                native_group.refusal = group.refusal.native();
            }
            if( !group.condition_handler.empty() ) {
                const std::string mod = owner;
                const std::string owner_id = source.id;
                const std::string group_id = group.id;
                const std::string handler = group.condition_handler;
                native_group.platform_condition = [mod, owner_id, group_id, handler](
                const item *, const npc & shopkeeper, const Character & customer ) {
                    return invoke_shop_condition_handler(
                               mod, owner_id, "npc_class_shop_group", "group", group_id,
                               handler, nullptr, shopkeeper, customer ).value_or( false );
                };
            }
            native.shop_item_groups.push_back( std::move( native_group ) );
        }
        for( const price_rule_data &rule : source.price_rules ) {
            icg_entry base{ itype_id( rule.item ), item_category_id( rule.category ),
                            item_group_id( rule.group ), rule.message.native(), {}, {} };
            if( !rule.condition_handler.empty() ) {
                const std::string mod = owner;
                const std::string owner_id = source.id;
                const std::string selector_kind = !rule.item.empty() ? "item" :
                                                  !rule.group.empty() ? "group" :
                                                  !rule.category.empty() ? "category" : "all";
                const std::string selector_id = !rule.item.empty() ? rule.item :
                                                !rule.group.empty() ? rule.group : rule.category;
                const std::string handler = rule.condition_handler;
                base.platform_condition = [mod, owner_id, selector_kind, selector_id,
                                           handler]( const item * candidate,
                const npc & shopkeeper, const Character & customer ) {
                    return invoke_shop_condition_handler(
                               mod, owner_id, "npc_class_price_rule", selector_kind,
                               selector_id, handler, candidate, shopkeeper, customer ).value_or( false );
                };
            }
            faction_price_rule native_rule( base );
            native_rule.markup = rule.markup;
            native_rule.premium = rule.premium;
            native_rule.fixed_adj = rule.fixed_adjustment;
            native_rule.price = rule.price;
            native.shop_price_rules.push_back( std::move( native_rule ) );
        }
        detail::npc_class_registry().restore( native );
    }
}

void world_content_transaction::impl::apply_npc()
{
    for( const registration<npc_data> &entry : npcs ) {
        const npc_data &source = *entry.definition;
        const npc_template_id id( source.id );
        std::map<npc_template_id, npc_template> &registry = npc_template::get_npc_templates();
        npc_undo.emplace_back( id, registry.extract( id ) );
        npc_template native;
        native.guy.idz = id;
        native.guy.myclass = npc_class_id( source.npc_class );
        if( !source.faction.empty() ) {
            native.guy.set_fac_id( source.faction );
        }
        native.guy.set_attitude( static_cast<npc_attitude>( source.attitude ) );
        native.guy.mission = io::string_to_enum<npc_mission>( source.mission );
        native.guy.chatbin.first_topic = source.chat;
        if( !source.stole_item_chat.empty() ) {
            native.guy.chatbin.talk_stole_item = source.stole_item_chat;
        }
        for( const std::string &mission : source.missions_offered ) {
            native.guy.miss_ids.emplace_back( mission );
        }
        for( const auto &[slot, topic] : source.dialogue_topics ) {
            set_npc_dialogue_topic( native.guy.chatbin, slot, topic );
        }
        for( const auto &[slot, text] : source.snippets ) {
            set_npc_snippet( native.snippets, slot, text );
        }
        native.name_unique = source.unique_name.native();
        native.name_suffix = source.suffix.native();
        native.temp_suffix = source.temporary_suffix.native();
        native.gender_override = source.gender == "male" ? npc_template::gender::male :
                                 source.gender == "female" ? npc_template::gender::female :
                                 npc_template::gender::random;
        native.age = source.age;
        native.height = source.height;
        native.str = source.strength;
        native.dex = source.dexterity;
        native.intl = source.intelligence;
        native.per = source.perception;
        if( source.personality ) {
            native.personality.emplace();
            native.personality->aggression = ( *source.personality )[0];
            native.personality->bravery = ( *source.personality )[1];
            native.personality->collector = ( *source.personality )[2];
            native.personality->altruism = ( *source.personality )[3];
        }
        for( const std::string &eoc : source.death_eocs ) {
            native.guy.identity().death_eocs.emplace_back( eoc );
        }
        native.guy.identity().lua_platform_death_mod = owner;
        native.guy.identity().lua_platform_death_handler = source.death_handler;
        registry.emplace( id, std::move( native ) );
    }
}

void world_content_transaction::impl::apply_overmap_terrain()
{
    for( const registration<overmap_terrain_data> &entry : overmap_terrains ) {
        const overmap_terrain_data &source = *entry.definition;
        const oter_type_str_id id( source.id );
        overmap_terrain_undo.push_back( {
            id, id.is_valid() ? std::optional<oter_type_t>( id.obj() ) : std::nullopt, {}
        } );
        if( overmap_terrain_undo.back().previous ) {
            for( const oter_id &terrain :
                 overmap_terrain_undo.back().previous->directional_peers ) {
                detail::overmap_terrain_registry().erase( terrain.id() );
            }
        }
        oter_type_t native;
        native.id = id;
        native.src.emplace_back( id, mod_id( owner ) );
        native.was_loaded = true;
        native.name = source.name.native();
        native.symbol = UTF8_getch( source.symbol );
        native.color = color_from_string( source.color, report_color_error::no );
        native.see_cost = io::string_to_enum<oter_type_t::see_costs>( source.see_cost );
        native.travel_cost_type = io::string_to_enum<oter_travel_cost_type>(
                                      source.travel_cost );
        native.default_map_data = string_id<map_data_summary>( source.default_map_data );
        native.vision_levels = oter_vision_id( source.vision_levels );
        native.land_use_code = overmap_land_use_code_id( source.land_use_code );
        native.extras = source.extras;
        native.connect_group = source.connect_group;
        native.entry_EOC = effect_on_condition_id( source.entry_eoc );
        native.exit_EOC = effect_on_condition_id( source.exit_eoc );
        if( source.uniform_terrain ) {
            native.uniform_terrain = ter_str_id( *source.uniform_terrain );
        }
        for( const std::string &looks_like : source.looks_like ) {
            native.looks_like.push_back( looks_like );
        }
        for( const std::string &generator : source.post_process_generators ) {
            native.post_process_generators.emplace_back( generator );
        }
        native.mondensity = source.monster_density;
        if( source.static_spawns ) {
            native.static_spawns.group = mongroup_id( source.static_spawns->group );
            native.static_spawns.population = {
                source.static_spawns->population.minimum,
                source.static_spawns->population.maximum
            };
            native.static_spawns.chance = source.static_spawns->chance;
        }
        for( const std::string &flag : source.flags ) {
            native.set_flag( io::string_to_enum<oter_flags>( flag ) );
        }
        detail::overmap_terrain_type_registry().restore( native );
    }
}

void world_content_transaction::impl::apply_overmap_special()
{
    for( const registration<overmap_special_data> &entry : overmap_specials ) {
        const overmap_special_data &source = *entry.definition;
        const overmap_special_id id( source.id );
        overmap_special_undo.emplace_back(
            id, id.is_valid() ? std::optional<overmap_special>( id.obj() ) : std::nullopt );
        overmap_special native;
        native.id = id;
        native.was_loaded = true;
        native.subtype_ = source.subtype == "mutable" ?
                          overmap_special_subtype::mutable_ : overmap_special_subtype::fixed;
        native.constraints_.city_size = { source.city_size.minimum, source.city_size.maximum };
        native.constraints_.city_distance = {
            source.city_distance.minimum, source.city_distance.maximum
        };
        native.constraints_.occurrences = {
            source.occurrences.minimum, source.occurrences.maximum
        };
        native.rotatable_ = source.rotate;
        native.priority_ = source.priority;
        native.flags_.insert( source.flags.begin(), source.flags.end() );
        if( !source.eoc.empty() ) {
            native.eoc = effect_on_condition_id( source.eoc );
            native.has_eoc_ = true;
        }
        if( source.spawns ) {
            native.monster_spawns_.group = mongroup_id( source.spawns->group );
            native.monster_spawns_.population = {
                source.spawns->population.minimum, source.spawns->population.maximum
            };
            native.monster_spawns_.radius = {
                source.spawns->radius.minimum, source.spawns->radius.maximum
            };
        }
        for( const std::string &location : source.default_locations ) {
            native.default_locations_.insert( overmap_location_id( location ) );
        }
        if( source.subtype == "fixed" ) {
            auto fixed = make_shared_fast<fixed_overmap_special_data>();
            for( const special_terrain_data &terrain : source.terrains ) {
                cata::flat_set<overmap_location_id> locations;
                for( const std::string &location : terrain.locations ) {
                    locations.insert( overmap_location_id( location ) );
                }
                fixed->terrains.emplace_back(
                    tripoint_rel_omt( terrain.position.x, terrain.position.y, terrain.position.z ),
                    oter_str_id( terrain.terrain ), locations, terrain.flags );
                if( terrain.camp_owner ) {
                    fixed->terrains.back().camp_owner = faction_id( *terrain.camp_owner );
                    fixed->terrains.back().camp_name = terrain.camp_name.native();
                }
            }
            for( const special_connection_data &connection : source.connections ) {
                overmap_special_connection native_connection;
                native_connection.p = tripoint_rel_omt(
                                          connection.position.x, connection.position.y, connection.position.z );
                if( connection.from ) {
                    native_connection.from = tripoint_rel_omt(
                                                 ( *connection.from )[0], ( *connection.from )[1],
                                                 ( *connection.from )[2] );
                }
                native_connection.terrain = oter_type_str_id( connection.terrain );
                native_connection.connection = overmap_connection_id(
                                                   connection.connection );
                native_connection.existing = connection.existing;
                fixed->connections.push_back( native_connection );
            }
            native.data_ = std::move( fixed );
        } else {
            auto mutable_data = make_shared_fast<mutable_overmap_special_data>( id );
            for( const special_location_data &location : source.check_for_locations ) {
                overmap_special_locations native_location;
                native_location.p = tripoint_rel_omt(
                                        location.position.x, location.position.y, location.position.z );
                for( const std::string &allowed : location.locations ) {
                    native_location.locations.insert( overmap_location_id( allowed ) );
                }
                mutable_data->check_for_locations.push_back(
                    std::move( native_location ) );
            }
            for( const special_join_data &join : source.joins ) {
                mutable_overmap_join native_join;
                native_join.id = join.id;
                native_join.opposite_id = join.opposite;
                for( const std::string &location : join.into_locations ) {
                    native_join.into_locations.insert( overmap_location_id( location ) );
                }
                mutable_data->joins_vec.push_back( std::move( native_join ) );
            }
            for( const auto &[terrain_id, terrain] : source.mutable_terrains ) {
                mutable_overmap_terrain native_terrain;
                native_terrain.terrain = oter_str_id( terrain.terrain );
                for( const std::string &location : terrain.locations ) {
                    native_terrain.locations.insert( overmap_location_id( location ) );
                }
                for( const auto &[direction, join] : terrain.joins ) {
                    mutable_overmap_terrain_join native_join;
                    native_join.join_id = join.id;
                    native_join.alternative_join_ids.insert(
                        join.alternatives.begin(), join.alternatives.end() );
                    native_join.type = join.type == "available" ?
                                       join_type::available : join_type::mandatory;
                    native_terrain.joins.emplace(
                        read_cube_direction( direction ), std::move( native_join ) );
                }
                for( const auto &[direction, connection] : terrain.connections ) {
                    mutable_special_connection native_connection;
                    native_connection.connection = overmap_connection_id( connection );
                    native_terrain.connections.emplace(
                        read_cube_direction( direction ), native_connection );
                }
                if( terrain.camp_owner ) {
                    native_terrain.camp_owner = faction_id( *terrain.camp_owner );
                    native_terrain.camp_name = terrain.camp_name.native();
                }
                mutable_data->overmaps.emplace( terrain_id, std::move( native_terrain ) );
            }
            mutable_data->root = source.root;
            for( const std::vector<mutable_special_rule_data> &phase : source.phases ) {
                mutable_overmap_phase native_phase;
                for( const mutable_special_rule_data &rule : phase ) {
                    mutable_overmap_placement_rule native_rule;
                    native_rule.name = rule.name;
                    if( rule.maximum ) {
                        native_rule.max = make_integer_distribution( *rule.maximum );
                    }
                    if( rule.weight ) {
                        native_rule.weight = *rule.weight;
                    }
                    for( const mutable_special_piece_data &piece : rule.pieces ) {
                        mutable_overmap_placement_rule_piece native_piece;
                        native_piece.overmap_id = piece.overmap;
                        native_piece.pos = tripoint_rel_omt(
                                               piece.position.x, piece.position.y, piece.position.z );
                        native_piece.rot = read_rotation( piece.rotation );
                        native_rule.pieces.push_back( std::move( native_piece ) );
                    }
                    native_phase.rules.push_back( std::move( native_rule ) );
                }
                mutable_data->phases.push_back( std::move( native_phase ) );
            }
            native.data_ = std::move( mutable_data );
        }
        detail::overmap_special_registry().restore( native );
    }
    for( const auto &[id, flags] : overmap_special_flag_additions ) {
        const overmap_special_id target( id );
        if( !target.is_valid() ) {
            throw std::runtime_error( "cannot extend flags of unknown overmap special '" + id + "'" );
        }
        overmap_special native = target.obj();
        overmap_special_undo.emplace_back( target, native );
        native.flags_.insert( flags.begin(), flags.end() );
        detail::overmap_special_registry().restore( native );
    }
}

void world_content_transaction::impl::apply_mapgens()
{
    for( const staged_mapgen_definition &definition : mapgen_definitions ) {
        const std::string context = ( definition.nested_size ? "Lua nested mapgen " :
                                      "Lua update mapgen " ) + definition.id;
        sol::state_view lua( definition.build.lua_state() );
        const sol::object layout = sol::make_object( lua, mapgen_patch() );
        const sol::protected_function_result result = definition.build( layout );
        if( !result.valid() ) {
            const sol::error build_error = result;
            throw std::runtime_error( context + ": " + build_error.what() );
        }
        const mapgen_patch &patch = layout.as<const mapgen_patch &>();
        if( definition.nested_size ) {
            const nested_mapgen_id id( definition.id );
            const auto existing = nested_mapgens.find( id );
            if( existing != nested_mapgens.end() &&
                existing->second.funcs().get_weight() > std::numeric_limits<int>::max() - definition.weight ) {
                throw std::runtime_error( context + " exceeds the native total weight range" );
            }
            const auto prepared = patch.freeze_nested( *definition.nested_size, context );
            nested_mapgen_undo.emplace_back( id, prepared );
            nested_mapgens[id].add( prepared, definition.weight );
        } else {
            const update_mapgen_id id( definition.id );
            auto prepared = patch.freeze_update( context );
            update_mapgen_undo.emplace_back( id, prepared.get() );
            update_mapgens[id].add( std::move( prepared ) );
        }
    }
}

} // namespace cata::lua_platform

#else

#include "lua_platform_world_content.h"

namespace cata::lua_platform
{

bool world_content_transaction::apply( std::string &error )
{
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

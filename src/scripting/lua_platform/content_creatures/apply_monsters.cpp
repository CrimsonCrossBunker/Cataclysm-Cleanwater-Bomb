#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/creatures/monster.h"

static const material_id material_flesh( "flesh" );

namespace cata::lua_platform
{

void creatures_content_transaction::impl::apply_monster_scalar_fields(
    mtype &native, const monster_definition_data &source, const bool inherited,
    MonsterGenerator &generator ) const
{
    static const std::map<std::string, phase_id> monster_phases = {
        { "null", phase_id::PNULL }, { "solid", phase_id::SOLID },
        { "liquid", phase_id::LIQUID }, { "gas", phase_id::GAS },
        { "plasma", phase_id::PLASMA }
    };
    const auto set_option = [&]( const char *option, auto & target, auto value ) {
        if( !inherited || source.authored_options.count( option ) != 0 ) {
            target = std::move( value );
        }
    };
    set_option( "name", native.name, native_counted_name( source.name, source.plural_name ) );
    set_option( "description", native.description, source.description.empty() ? translation() :
                source.description.native() );
    set_option( "symbol", native.sym, source.symbol );
    set_option( "color", native.color, color_from_string( source.color, report_color_error::no ) );
    set_option( "color_grading_mask", native.color_grading, source.color_grading );
    set_option( "looks_like", native.looks_like, source.looks_like );
    set_option( "body_type", native.bodytype, source.body_type );
    set_option( "default_faction", native.default_faction,
                mfaction_str_id( source.default_faction ) );
    set_option( "harvest", native.harvest, harvest_id( source.harvest ) );
    set_option( "dissect", native.dissect, source.dissect.empty() ? harvest_id::NULL_ID() :
                harvest_id( source.dissect ) );
    set_option( "decay", native.decay, source.decay.empty() ? harvest_id::NULL_ID() :
                harvest_id( source.decay ) );
    set_option( "speed_description", native.speed_desc,
                speed_description_id( source.speed_description ) );
    set_option( "death_drops", native.death_drops, source.death_drops.empty() ? item_group_id() :
                item_group_id( source.death_drops ) );
    set_option( "volume_ml", native.volume,
                units::from_milliliter<std::int64_t>( source.volume_ml ) );
    set_option( "weight_grams", native.weight,
                units::from_gram<std::int64_t>( source.weight_grams ) );
    set_option( "phase", native.phase, monster_phases.at( source.phase ) );
    set_option( "difficulty_adjustment", native.difficulty_adjustment,
                static_cast<int>( source.difficulty_adjustment ) );
    set_option( "hp", native.hp, static_cast<int>( source.hp ) );
    set_option( "speed", native.speed, static_cast<int>( source.speed ) );
    set_option( "aggression", native.agro, static_cast<int>( source.aggression ) );
    set_option( "morale", native.morale, static_cast<int>( source.morale ) );
    set_option( "tracking_distance", native.tracking_distance,
                static_cast<int>( source.tracking_distance ) );
    set_option( "attack_cost", native.attack_cost, static_cast<int>( source.attack_cost ) );
    set_option( "grab_strength", native.grab_strength, static_cast<int>( source.grab_strength ) );
    set_option( "melee_skill", native.melee_skill, static_cast<int>( source.melee_skill ) );
    set_option( "melee_dice", native.melee_dice, static_cast<int>( source.melee_dice ) );
    set_option( "melee_sides", native.melee_sides, static_cast<int>( source.melee_sides ) );
    set_option( "melee_armor_penetration", native.melee_dice_ap,
                static_cast<int>( source.melee_armor_penetration ) );
    set_option( "dodge", native.sk_dodge, static_cast<int>( source.dodge ) );
    set_option( "vision_day", native.vision_day, static_cast<int>( source.vision_day ) );
    set_option( "vision_night", native.vision_night, static_cast<int>( source.vision_night ) );
    set_option( "regenerates", native.regenerates, static_cast<int>( source.regenerates ) );
    set_option( "bleed_rate", native.bleed_rate, static_cast<int>( source.bleed_rate ) );
    set_option( "status_chance_multiplier", native.status_chance_multiplier,
                static_cast<float>( source.status_chance_multiplier ) );
    set_option( "luminance", native.luminance, static_cast<float>( source.luminance ) );
    set_option( "regenerates_in_dark", native.regenerates_in_dark, source.regenerates_in_dark );
    set_option( "regenerates_morale", native.regen_morale, source.regenerates_morale );
    set_option( "aggressive_to_characters", native.aggro_character,
                source.aggressive_to_characters );
    if( !source.defense.empty() ) {
        native.sp_defense = generator.find_defense( source.defense ).value();
        native.def_chance = static_cast<unsigned int>( source.defense_chance );
    } else if( !inherited ) {
        native.sp_defense = &mdefense::none;
        native.def_chance = 0;
    }
    if( !inherited || !source.death_handler.empty() ) {
        native.mdeath_effect.lua_platform_mod = this->owner;
        native.mdeath_effect.lua_platform_handler = source.death_handler;
    }
    set_option( "death_corpse_type", native.mdeath_effect.corpse_type,
                io::string_to_enum<mdeath_type>( source.death_corpse_type ) );
    set_option( "death_message", native.mdeath_effect.death_message,
                source.death_message.native() );
}

void creatures_content_transaction::impl::apply_monster_attacks(
    mtype &native, const monster_definition_data &source, const bool inherited ) const
{
    if( !inherited || !source.attacks.empty() ) {
        native.special_attacks.clear();
        native.special_attacks_names.clear();
        native.lua_platform_attack_mod = this->owner;
        native.lua_platform_attack_handlers = source.attack_handlers;
    }
    for( const monster_attack_reference_definition_data &source_attack : source.attacks ) {
        const mtype_special_attack *prototype =
            detail::monster_attack_registry_find( source_attack.id );
        std::unique_ptr<mattack_actor> actor = prototype->get()->clone();
        if( source_attack.cooldown ) {
            actor->cooldown = *source_attack.cooldown;
        }
        const auto callback = source.attack_handlers.find( source_attack.id );
        if( callback != source.attack_handlers.end() && !actor->is_melee_attack() ) {
            actor = std::make_unique<lua_monster_attack_result_actor>(
                        std::move( actor ), source.id, this->owner, callback->second );
        }
        native.special_attacks.emplace( source_attack.id,
                                        mtype_special_attack( std::move( actor ) ) );
        native.special_attacks_names.push_back( source_attack.id );
    }
}

void creatures_content_transaction::impl::apply_monster_collections(
    mtype &native, const monster_definition_data &source, const bool inherited )
{
    static const std::map<std::string, mon_trigger> monster_triggers = {
        { "STALK", mon_trigger::STALK },
        { "PLAYER_WEAK", mon_trigger::HOSTILE_WEAK },
        { "PLAYER_CLOSE", mon_trigger::HOSTILE_CLOSE },
        { "HOSTILE_SEEN", mon_trigger::HOSTILE_SEEN },
        { "HURT", mon_trigger::HURT }, { "FIRE", mon_trigger::FIRE },
        { "FRIEND_DIED", mon_trigger::FRIEND_DIED },
        { "FRIEND_ATTACKED", mon_trigger::FRIEND_ATTACKED },
        { "SOUND", mon_trigger::SOUND },
        { "PLAYER_NEAR_BABY", mon_trigger::PLAYER_NEAR_BABY },
        { "MATING_SEASON", mon_trigger::MATING_SEASON },
        { "BRIGHT_LIGHT", mon_trigger::BRIGHT_LIGHT }
    };
    for( const ::weakpoint_family &family : source.weakpoint_families ) {
        auto &families = native.families.families;
        families.erase( std::remove_if( families.begin(), families.end(),
        [&family]( const ::weakpoint_family & existing ) {
            return existing.id == family.id;
        } ), families.end() );
        families.push_back( family );
    }
    if( !inherited || !source.materials.empty() ) {
        native.mat.clear();
        native.mat_portion_total = 0;
        if( source.materials.empty() ) {
            native.mat.emplace( material_flesh, 1 );
            native.mat_portion_total = 1;
        } else {
            for( const auto &[material, portions] : source.materials ) {
                native.mat.emplace( material_id( material ), static_cast<int>( portions ) );
                native.mat_portion_total += static_cast<int>( portions );
            }
        }
    }
    for( const std::string &species_name : source.species ) {
        native.species.emplace( species_name );
    }
    native.categories.insert( source.categories.begin(), source.categories.end() );
    for( const std::string &flag : source.flags ) {
        native.pre_flags_.emplace( flag );
    }
    if( !source.armor.empty() ) {
        native.armor = resistances{};
    }
    for( const auto &[damage_id, value] : source.armor ) {
        native.armor.set_resist( damage_type_id( damage_id ), static_cast<float>( value ) );
    }
    if( !source.melee_damage.empty() ) {
        native.melee_damage = damage_instance{};
    }
    for( const auto &[damage_id, value] : source.melee_damage ) {
        native.melee_damage.add_damage( damage_type_id( damage_id ),
                                        static_cast<float>( value.amount ),
                                        static_cast<float>( value.armor_penetration ) );
    }
    for( const std::string &set : source.weakpoint_sets ) {
        native.weakpoints_deferred.emplace_back( set );
    }
    for( const auto &[emission, interval_turns] : source.emissions ) {
        native.emit_fields.emplace( emit_id( emission ),
                                    time_duration::from_turns( static_cast<int>( interval_turns ) ) );
    }
    for( const auto &[item_id, amount] : source.starting_ammo ) {
        native.starting_ammo.emplace( itype_id( item_id ), static_cast<int>( amount ) );
    }
    for( const std::string &scent : source.tracked_scents ) {
        native.scents_tracked.emplace( scent );
    }
    for( const std::string &scent : source.ignored_scents ) {
        native.scents_ignored.emplace( scent );
    }
    for( const auto &[effect, amount] : source.regeneration_modifiers ) {
        native.regeneration_modifiers.emplace( efftype_id( effect ), static_cast<int>( amount ) );
    }
    for( const std::string &goal : source.goals ) {
        native.add_goal( goal );
    }
    for( const std::string &trigger : source.anger_triggers ) {
        native.anger.set( monster_triggers.at( trigger ) );
    }
    for( const std::string &trigger : source.fear_triggers ) {
        native.fear.set( monster_triggers.at( trigger ) );
    }
    for( const std::string &trigger : source.placate_triggers ) {
        native.placate.set( monster_triggers.at( trigger ) );
    }
}

void creatures_content_transaction::impl::apply_monster()
{
    auto &registry = detail::monster_type_registry();
    auto &generator = MonsterGenerator::generator();
    auto &loader = DynamicDataLoader::get_instance();
    if( ( !this->monsters.empty() || !this->monster_death_bindings.empty() ) &&
        !loader.is_data_finalized() ) {
        registry.resolve_deferred();
    }
    const auto find_parent = [&registry]( const std::string & id ) -> const mtype * {
        const mtype_id parent_id( id );
        return registry.is_valid( parent_id ) ? &registry.obj( parent_id ) : registry.find_abstract( id );
    };
    std::vector<std::size_t> order;
    std::string inheritance_error;
    if( !detail::resolve_platform_inheritance_order( this->monsters,
    []( const monster_registration & entry ) {
    return entry.definition->id;
}, []( const monster_registration & entry ) {
    return entry.definition->copy_from;
}, [&find_parent]( const std::string & id ) {
    return find_parent( id ) != nullptr;
    }, order, inheritance_error, "monster" ) ) {
        throw std::runtime_error( inheritance_error );
    }
    for( const std::size_t index : order ) {
        const monster_registration &entry = this->monsters[index];
        const monster_definition_data &source = *entry.definition;
        const mtype_id id( source.id );
        const mtype *previous = id.is_valid() ? &id.obj() : nullptr;
        if( ( entry.operation == definition_operation::add ||
              entry.operation == definition_operation::upsert ) && previous && !previous->src.empty() &&
            loader.source_load_order( previous->src.back().second.str() ) >
            loader.source_load_order( this->owner ) ) {
            continue;
        }
        this->monster_undo.emplace_back( id, previous ? std::optional<mtype>( *previous ) : std::nullopt );
        const bool inherited = !source.copy_from.empty();
        mtype native;
        if( inherited ) {
            if( loader.is_data_finalized() ) {
                throw std::runtime_error( "monster inheritance requires the authored, unscaled registry" );
            }
            native = *find_parent( source.copy_from );
            native.armor_proportional.reset();
            native.armor_relative.reset();
            native.weakpoints_deferred_deleted.clear();
            if( native.looks_like.empty() ) {
                native.looks_like = source.copy_from;
            }
        }
        native.id = id;
        mod_tracker::assign_src( native, this->owner );
        native.was_loaded = true;
        apply_monster_scalar_fields( native, source, inherited, generator );
        apply_monster_collections( native, source, inherited );
        apply_monster_attacks( native, source, inherited );
        mtype &inserted = registry.restore( native );
        generator.finalize_lua_first_mtype_if_ready( inserted, loader.is_data_finalized() );
    }
    for( const auto &[id, handler] : this->monster_death_bindings ) {
        const mtype_id native_id( id );
        if( !registry.is_valid( native_id ) ) {
            throw std::runtime_error( "death binding references unknown monster '" + id + "'" );
        }
        mtype native = registry.obj( native_id );
        this->monster_undo.emplace_back( native_id, native );
        native.mdeath_effect.lua_platform_mod = this->owner;
        native.mdeath_effect.lua_platform_handler = handler;
        registry.restore( native );
    }
    if( !this->monsters.empty() ) {
        if( !loader.is_data_finalized() ) {
            registry.resolve_deferred();
        }
        generator.refresh_hallucination_monsters();
    }
    this->next_apply_phase = creatures_content_apply_phase::finalize;
}


void creatures_content_transaction::impl::apply_finalize()
{
    for( const field_type_registration &entry : this->field_types ) {
        field_type &native = const_cast<field_type &>(
                                 field_type_str_id( entry.definition->id ).obj() );
        native.finalize();
    }
    if( !this->wound_fixes.empty() ) {
        detail::wound_fix_registry().finalize();
        for( const wound_fix_registration &entry : this->wound_fixes ) {
            const wound_fix &native = wound_fix_id( entry.definition->id ).obj();
            if( native.requirement_refs.size() != entry.definition->requirements.size() ) {
                throw std::runtime_error( "wound fix '" + entry.definition->id +
                                          "' changed its requirement references while applying" );
            }
        }
    }
    if( !this->wound_types.empty() || !this->wound_fixes.empty() ||
        !this->body_parts.empty() ) {
        detail::refresh_wound_fix_links();
        detail::refresh_body_part_wound_cache();
    }
    this->applied = true;
    this->next_apply_phase = creatures_content_apply_phase::finalize;
}

bool creatures_content_transaction::apply_phase( const creatures_content_apply_phase phase,
        std::string &error )
{
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        error = "creature content transaction is no longer building";
        return false;
    }
    if( phase != pimpl_->next_apply_phase ) {
        error = "creature content apply phases must be executed in order";
        return false;
    }
    try {
        if( phase == creatures_content_apply_phase::foundations ) {
            pimpl_->apply_foundations();
        } else if( phase == creatures_content_apply_phase::behavior ) {
            pimpl_->apply_behavior();
        } else if( phase == creatures_content_apply_phase::effect_type ) {
            pimpl_->apply_effect_type();
        } else if( phase == creatures_content_apply_phase::sub_body_part ) {
            pimpl_->apply_sub_body_part();
        } else if( phase == creatures_content_apply_phase::wound_type ) {
            pimpl_->apply_wound_type();
        } else if( phase == creatures_content_apply_phase::body_part ) {
            pimpl_->apply_body_part();
        } else if( phase == creatures_content_apply_phase::anatomy ) {
            pimpl_->apply_anatomy();
        } else if( phase == creatures_content_apply_phase::body_graph ) {
            pimpl_->apply_body_graph();
        } else if( phase == creatures_content_apply_phase::field_type ) {
            pimpl_->apply_field_type();
        } else if( phase == creatures_content_apply_phase::monster_attack ) {
            pimpl_->apply_monster_attack();
        } else if( phase == creatures_content_apply_phase::weakpoint_set ) {
            pimpl_->apply_weakpoint_set();
        } else if( phase == creatures_content_apply_phase::morale_type ) {
            pimpl_->apply_morale_type();
        } else if( phase == creatures_content_apply_phase::disease_type ) {
            pimpl_->apply_disease_type();
        } else if( phase == creatures_content_apply_phase::wound_fix ) {
            pimpl_->apply_wound_fix();
        } else if( phase == creatures_content_apply_phase::monster ) {
            pimpl_->apply_monster();
        } else if( phase == creatures_content_apply_phase::mutation ) {
            pimpl_->apply_mutation();
        } else if( phase == creatures_content_apply_phase::finalize ) {
            pimpl_->apply_finalize();
        }
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback_all();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}


namespace creatures_detail
{

bool lua_monster_attack_actor::call( monster &attacker ) const
{
    if( attacker.is_dead_state() ) {
        return false;
    }
    return invoke_monster_attack_handler(
               owner_, id, handler_, attacker, attacker.attack_target() ).value_or( false );
}

bool lua_monster_attack_result_actor::call( monster &attacker ) const
{
    if( attacker.is_dead_state() ) {
        return false;
    }
    Creature *target = attacker.attack_target();
    if( !inner_->call( attacker ) ) {
        return false;
    }
    invoke_monster_attack_result_handler(
        monster_type_, id, owner_, handler_, attacker, target, -1 );
    return true;
}

} // namespace creatures_detail

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_creatures.h"

namespace cata::lua_platform
{

bool creatures_content_transaction::apply_phase( creatures_content_apply_phase,
        std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

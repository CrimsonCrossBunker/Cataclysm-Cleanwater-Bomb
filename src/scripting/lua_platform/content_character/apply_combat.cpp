#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::apply_profession_item()
{
    if( !this->profession_item_substitutions.empty() ||
        !this->profession_item_bonuses.empty() ) {
        this->profession_item_substitution_undo =
            detail::profession_item_substitution_registry_snapshot();
    }
    for( const profession_item_substitution_registration &entry :
         this->profession_item_substitutions ) {
        detail::profession_item_substitution_native_entry native;
        native.item = entry.definition->id;
        native.rules = entry.definition->rules;
        detail::profession_item_substitution_registry_set( native );
    }
    for( const profession_item_bonus_registration &entry :
         this->profession_item_bonuses ) {
        detail::profession_item_bonus_native_entry native;
        native.group = entry.definition->id;
        native.requirements = entry.definition->requirements;
        detail::profession_item_bonus_registry_set( native );
    }
}

void character_content_transaction::impl::apply_technique()
{
    for( const technique_registration &entry : this->techniques ) {
        const matec_id id( entry.definition->id );
        this->technique_undo.emplace_back(
            id, id.is_valid() ? std::optional < ma_technique > ( id.obj() ) :
            std::nullopt );
        const technique_definition_data &source = *entry.definition;
        ma_technique native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.name = source.name.native();
        native.description = source.description.empty() ? translation() :
                             source.description.native();
        if( !source.avatar_message.empty() ) {
            native.avatar_message = source.avatar_message.native();
        }
        if( !source.npc_message.empty() ) {
            native.npc_message = source.npc_message.native();
        }
        native.crit_tec = source.crit_tec;
        native.crit_ok = source.crit_ok;
        native.manual_activation = source.manual_activation;
        native.cooldown = source.cooldown_turns > 0 ?
                          time_duration::from_turns( source.cooldown_turns ) :
                          time_duration::from_seconds( static_cast<int>( std::ceil( source.cooldown_seconds ) ) );
        native.lua_platform_cooldown_handler = source.cooldown_handler;
        native.grapple_action = source.grapple_action;
        native.grapple_power = static_cast<int>( source.grapple_power );
        native.grapple_stamina = static_cast<int>( source.grapple_stamina );
        native.grapple_cooldown = time_duration::from_turns( source.grapple_cooldown_turns );
        native.lua_platform_grapple_handler = source.grapple_handler;
        native.wall_adjacent = source.wall_adjacent;
        native.reach_tec = source.reach_tec;
        native.reach_ok = source.reach_ok;
        native.needs_ammo = source.needs_ammo;
        native.defensive = source.defensive;
        native.disarms = source.disarms;
        native.take_weapon = source.take_weapon;
        native.side_switch = source.side_switch;
        native.dummy = source.dummy;
        native.dodge_counter = source.dodge_counter;
        native.block_counter = source.block_counter;
        native.miss_recovery = source.miss_recovery;
        native.grab_break = source.grab_break;
        native.weighting = static_cast < int >( source.weighting );
        native.repeat_min = static_cast < int >( source.repeat_min );
        native.repeat_max = static_cast < int >( source.repeat_max );
        native.down_dur = static_cast < int >( source.down_dur );
        native.stun_dur = static_cast < int >( source.stun_dur );
        native.knockback_dist = static_cast < int >( source.knockback_dist );
        native.knockback_spread = static_cast < float >( source.knockback_spread );
        native.knockback_follow = source.knockback_follow;
        native.aoe = source.aoe;
        native.flags = source.flags;
        native.reqs.unarmed_allowed = source.unarmed_allowed;
        native.reqs.melee_allowed = source.melee_allowed;
        native.reqs.strictly_unarmed = source.strictly_unarmed;
        for( const std::string &category : source.weapon_categories ) {
            native.reqs.weapon_categories_allowed.emplace_back( category );
        }
        std::ostringstream bonus_stream;
        JsonOut bonuses( bonus_stream );
        bonuses.start_object();
        bonuses.member( "flat_bonuses" );
        bonuses.start_array();
        bonuses.start_object();
        bonuses.member( "stat", "hit" );
        bonuses.member( "scale", source.accuracy_bonus );
        bonuses.end_object();
        bonuses.end_array();
        bonuses.member( "mult_bonuses" );
        bonuses.start_array();
        bonuses.start_object();
        bonuses.member( "stat", "movecost" );
        bonuses.member( "scale", source.move_cost_multiplier );
        bonuses.end_object();
        for( const auto &[type, multiplier] : source.damage_multipliers ) {
            bonuses.start_object();
            bonuses.member( "stat", "damage" );
            bonuses.member( "type", type );
            bonuses.member( "scale", multiplier );
            bonuses.end_object();
        }
        bonuses.end_array();
        bonuses.end_object();
        native.bonuses.load( json_loader::from_string( bonus_stream.str() ).get_object() );
        for( const std::string &vector : source.attack_vectors ) {
            native.attack_vectors.emplace_back( vector );
        }
        for( const auto &[skill, level] : source.min_skills ) {
            native.reqs.min_skill.emplace_back( skill_id( skill ),
                                                static_cast < int >( level ) );
        }
        native.lua_platform_mod = this->owner;
        native.lua_platform_condition_handler = source.condition_handler;
        native.lua_platform_charge_damage_handler = source.charge_damage_handler;
        native.lua_platform_apply_mod = this->owner;
        native.lua_platform_apply_handler = source.apply_handler;
        if( !source.position_handler.empty() ) {
            native.flags.insert( "LUA_POSITION_TECHNIQUE" );
            native.lua_platform_apply_handler = source.position_handler;
        }
        native.was_loaded = true;
        if( entry.operation == definition_operation::replace ||
            ( entry.operation == definition_operation::upsert && id.is_valid() ) ) {
            detail::ma_technique_registry().restore( native );
        } else {
            detail::ma_technique_registry().restore( native );
        }
    }
    if( !this->techniques.empty() ) {
        detail::ma_technique_registry().finalize();
    }
}

void character_content_transaction::impl::apply_martial_art()
{
    for( const martial_art_registration &entry : this->martial_arts ) {
        const matype_id id( entry.definition->id );
        this->martial_art_undo.emplace_back(
            id, id.is_valid() ? std::optional < martialart > ( id.obj() ) :
            std::nullopt );
        const martial_art_definition_data &source = *entry.definition;
        martialart native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.name = source.name.native();
        native.description = source.description.empty() ? translation() :
                             source.description.native();
        if( !source.initiate_avatar.empty() ) {
            native.initiate.emplace_back( source.initiate_avatar.native() );
        }
        if( !source.initiate_npc.empty() ) {
            native.initiate.emplace_back( source.initiate_npc.native() );
        }
        native.priority = static_cast < int >( source.priority );
        native.primary_skill = source.primary_skill.empty() ?
                               skill_id::NULL_ID() : skill_id( source.primary_skill );
        native.learn_difficulty = static_cast < int >( source.learn_difficulty );
        native.teachable = source.teachable;
        native.arm_block = static_cast < int >( source.arm_block );
        native.leg_block = static_cast < int >( source.leg_block );
        native.arm_block_with_bio_armor_arms = source.arm_block_with_bio_armor_arms;
        native.leg_block_with_bio_armor_legs = source.leg_block_with_bio_armor_legs;
        native.strictly_unarmed = source.strictly_unarmed;
        native.strictly_melee = source.strictly_melee;
        native.allow_all_weapons = source.allow_all_weapons;
        native.force_unarmed = source.force_unarmed;
        native.prevent_weapon_blocking = source.prevent_weapon_blocking;
        for( const auto &[skill, level] : source.autolearn_skills ) {
            native.autolearn_skills.emplace_back( skill, static_cast < int >( level ) );
        }
        for( const std::string &technique : source.techniques ) {
            native.techniques.insert( matec_id( technique ) );
        }
        for( const std::string &weapon : source.weapons ) {
            native.weapons.insert( itype_id( weapon ) );
        }
        for( const std::string &category : source.weapon_categories ) {
            native.weapon_category.insert( weapon_category_id( category ) );
        }
        for( const auto &[phase, handler] : source.handlers ) {
            native.set_lua_phase_handler( phase, this->owner, handler );
        }
        native.was_loaded = true;
        detail::martialart_registry().restore( native );
    }
    for( const technique_registration &entry : this->techniques ) {
        for( const std::string &style : entry.definition->styles ) {
            const matype_id id( style );
            martialart native = id.obj();
            this->martial_art_undo.emplace_back( id, native );
            native.techniques.insert( matec_id( entry.definition->id ) );
            detail::martialart_registry().restore( native );
        }
    }
    if( !this->martial_art_undo.empty() ) {
        detail::martialart_registry().finalize();
    }
}

void character_content_transaction::impl::apply_magic_type()
{
    for( const magic_type_registration &entry : this->magic_types ) {
        const magic_type_id id( entry.definition->id );
        this->magic_type_undo.emplace_back(
            id, id.is_valid() ? std::optional < magic_type > ( id.obj() ) : std::nullopt );
        const magic_type_definition_data &source = *entry.definition;
        magic_type native;
        native.id = id;
        native.src_mod = mod_id( this->owner );
        native.was_loaded = true;
        native.energy_source = platform_magic_energy_type( source.energy_source );
        if( !source.vitamin.empty() ) {
            native.vitamin_energy_source_ = vitamin_id( source.vitamin );
        }
        native.energy_color_ = color_from_string(
                                   source.energy_color, report_color_error::no );
        native.cannot_cast_flags = source.cannot_cast_flags;
        native.cannot_cast_message = source.cannot_cast_message;
        if( source.max_book_level ) {
            native.max_book_level = static_cast < int >( *source.max_book_level );
        }
        native.failure_cost_percent = source.failure_cost_fraction;
        native.failure_exp_percent = source.failure_experience_fraction;
        native.lua_formula_mod = this->owner;
        native.lua_level_for_experience_handler = source.level_for_experience_handler;
        native.lua_experience_for_level_handler = source.experience_for_level_handler;
        native.lua_casting_experience_handler = source.casting_experience_handler;
        native.lua_failure_chance_handler = source.failure_chance_handler;
        native.lua_failure_cost_handler = source.failure_cost_handler;
        native.lua_failure_experience_handler = source.failure_experience_handler;
        native.lua_failure_mod = this->owner;
        native.lua_failure_handler = source.failure_handler;
        detail::magic_type_registry().restore( native );
    }
    if( !this->magic_types.empty() ) {
        detail::magic_type_registry().finalize();
    }
}

void character_content_transaction::impl::apply_movement_mode()
{
    for( const movement_mode_registration &entry : this->movement_modes ) {
        const move_mode_id id( entry.definition->id );
        this->movement_mode_undo.emplace_back(
            id, id.is_valid() ? std::optional < move_mode > ( id.obj() ) : std::nullopt );
        const movement_mode_definition_data &source = *entry.definition;
        move_mode native;
        native.id = id;
        native.src.emplace_back( id, mod_id( this->owner ) );
        native.was_loaded = true;
        native._name = source.name.native();
        native._type = *platform_movement_mode_type( source.kind );
        native._letter = source.character_symbol;
        native._panel_letter = source.panel_symbol;
        native._panel_color = color_from_string(
                                  source.panel_color, report_color_error::no );
        native._symbol_color = color_from_string(
                                   source.symbol_color, report_color_error::no );
        native._exertion_level = static_cast < float >( source.exertion );
        native._exertion_level_animal_riding =
            static_cast < float >( source.riding_exertion );
        native._stamina_multiplier = static_cast < float >( source.stamina_multiplier );
        native._sound_multiplier = static_cast < float >( source.sound_multiplier );
        native._move_speed_mult = static_cast < float >( source.speed_multiplier );
        native._mech_power_use = static_cast < int >( source.mech_power_kilojoules );
        native._swim_speed_mod = static_cast < int >( source.swim_speed_modifier );
        native._stop_hauling = source.stop_hauling;
        for( const movement_mode_message_definition_data &messages : source.messages ) {
            const steed_type steed = *platform_steed_type( messages.steed );
            native.prepare_messages[steed] = messages.prepare.native();
            native.change_messages_success[steed] = messages.success.native();
            native.change_messages_fail[steed] = messages.failure.native();
        }
        detail::movement_mode_registry().restore( native );
    }
    if( !this->movement_modes.empty() ) {
        detail::refresh_movement_mode_registry();
    }
}

bool character_content_transaction::apply_phase(
    const character_content_apply_phase phase, std::string &error )
{
    if( pimpl_->applied ) {
        error = "character content transaction for '" + pimpl_->owner + "' was already applied";
        return false;
    }
    if( pimpl_->token->lifecycle != handle_lifecycle::building ) {
        error = "character content transaction for '" + pimpl_->owner +
                "' is no longer building";
        return false;
    }
    if( static_cast < int >( phase ) != static_cast < int>( pimpl_->applied_phase_count ) ) {
        error = "character content apply phases must be executed in order";
        return false;
    }
    try {
        switch( phase ) {
            case character_content_apply_phase::profession:
                pimpl_->apply_profession();
                break;
            case character_content_apply_phase::profession_group:
                pimpl_->apply_profession_group();
                break;
            case character_content_apply_phase::widget:
                pimpl_->apply_widget();
                break;
            case character_content_apply_phase::enchantment:
                pimpl_->apply_enchantment();
                break;
            case character_content_apply_phase::bionic:
                pimpl_->apply_bionic();
                break;
            case character_content_apply_phase::spell:
                pimpl_->apply_spell();
                break;
            case character_content_apply_phase::mission_definition:
                pimpl_->apply_mission_definition();
                break;
            case character_content_apply_phase::profession_item:
                pimpl_->apply_profession_item();
                break;
            case character_content_apply_phase::technique:
                pimpl_->apply_technique();
                break;
            case character_content_apply_phase::martial_art:
                pimpl_->apply_martial_art();
                break;
            case character_content_apply_phase::magic_type:
                pimpl_->apply_magic_type();
                break;
            case character_content_apply_phase::movement_mode:
                pimpl_->apply_movement_mode();
                break;
        }
        ++pimpl_->applied_phase_count;
        if( pimpl_->applied_phase_count ==
            static_cast < std::size_t >( character_content_apply_phase::movement_mode ) + 1 ) {
            pimpl_->applied = true;
        }
        pimpl_->next_apply_phase =
            static_cast < character_content_apply_phase >( pimpl_->applied_phase_count );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        rollback_all();
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_character.h"

namespace cata::lua_platform
{

bool character_content_transaction::apply_phase( character_content_apply_phase,
        std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

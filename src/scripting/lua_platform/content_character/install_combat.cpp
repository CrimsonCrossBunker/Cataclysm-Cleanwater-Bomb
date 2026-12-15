#include "scripting/lua_platform/lua_platform_content_character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"
#include "scripting/lua_platform/content_character/handles_professions.h"
#include "scripting/lua_platform/content_character/handles_abilities.h"
#include "scripting/lua_platform/content_character/handles_combat_bionics.h"

namespace cata::lua_platform
{
void character_content_transaction::impl::install_profession_item_substitution(
    sol::table &content )
{
    content.set_function( "ProfessionItemSubstitution", [this](
    const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_item_substitution_definition_data > ();
        definition->id = options.get_or( "item", options.get_or( "id", std::string() ) );
        return profession_item_substitution_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_profession_item_bonus( sol::table &content )
{
    content.set_function( "ProfessionItemBonus", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < profession_item_bonus_definition_data > ();
        definition->id = options.get_or( "group", options.get_or( "id", std::string() ) );
        return profession_item_bonus_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_technique( sol::table &content )
{
    content.set_function( "Technique", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < technique_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), "", "technique name" );
        definition->description = detail::read_singular_text(
                                      options.get < sol::object > ( "description" ), "", "technique description" );
        definition->avatar_message = detail::read_singular_text(
                                         options.get < sol::object > ( "avatar_message" ), "", "technique avatar message" );
        definition->npc_message = detail::read_singular_text(
                                      options.get < sol::object > ( "npc_message" ), "", "technique NPC message" );
        definition->crit_tec = options.get_or( "crit_tec", false );
        definition->crit_ok = options.get_or( "crit_ok", false );
        definition->manual_activation = options.get_or( "manual_activation", false );
        definition->cooldown_seconds = options.get_or( "cooldown_seconds", 0.0 );
        definition->cooldown_handler = options.get_or( "cooldown_duration", std::string() );
        definition->cooldown_turns = options.get_or( "cooldown_turns", std::int64_t( 0 ) );
        definition->grapple_action = options.get_or( "grapple_action", std::string() );
        definition->grapple_power = options.get_or( "grapple_power", std::int64_t( 100 ) );
        definition->grapple_stamina = options.get_or( "grapple_stamina", std::int64_t( 0 ) );
        definition->grapple_cooldown_turns = options.get_or(
                "grapple_cooldown_turns", std::int64_t( 0 ) );
        definition->grapple_handler = options.get_or( "grapple_plan", std::string() );
        definition->position_handler = options.get_or( "position_plan", std::string() );
        definition->wall_adjacent = options.get_or( "wall_adjacent", false );
        definition->reach_tec = options.get_or( "reach_tec", false );
        definition->reach_ok = options.get_or( "reach_ok", false );
        definition->needs_ammo = options.get_or( "needs_ammo", false );
        definition->defensive = options.get_or( "defensive", false );
        definition->disarms = options.get_or( "disarms", false );
        definition->take_weapon = options.get_or( "take_weapon", false );
        definition->side_switch = options.get_or( "side_switch", false );
        definition->dummy = options.get_or( "dummy", false );
        definition->dodge_counter = options.get_or( "dodge_counter", false );
        definition->block_counter = options.get_or( "block_counter", false );
        definition->miss_recovery = options.get_or( "miss_recovery", false );
        definition->grab_break = options.get_or( "grab_break", false );
        definition->weighting = options.get_or < std::int64_t > ( "weighting", 1 );
        definition->repeat_min = options.get_or < std::int64_t > ( "repeat_min", 1 );
        definition->repeat_max = options.get_or < std::int64_t > ( "repeat_max", 1 );
        definition->down_dur = options.get_or < std::int64_t > ( "down_dur", 0 );
        definition->stun_dur = options.get_or < std::int64_t > ( "stun_dur", 0 );
        definition->knockback_dist = options.get_or < std::int64_t > ( "knockback_dist", 0 );
        definition->knockback_spread = options.get_or( "knockback_spread", 0.0 );
        definition->knockback_follow = options.get_or( "knockback_follow", false );
        definition->aoe = options.get_or( "aoe", std::string() );
        definition->unarmed_allowed = options.get_or( "unarmed_allowed", false );
        definition->melee_allowed = options.get_or( "melee_allowed", false );
        definition->strictly_unarmed = options.get_or( "strictly_unarmed", false );
        definition->condition_handler = options.get_or(
                                            "active_when",
                                            options.get_or( "condition_handler", std::string() ) );
        definition->charge_damage_handler = options.get_or( "charge_damage", std::string() );
        definition->apply_handler = options.get_or(
                                        "on_apply",
                                        options.get_or( "apply_handler", std::string() ) );
        return technique_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_martial_art( sol::table &content )
{
    content.set_function( "MartialArt", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < martial_art_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), "", "martial-art name" );
        definition->description = detail::read_singular_text(
                                      options.get < sol::object > ( "description" ), "", "martial-art description" );
        definition->initiate_avatar = detail::read_singular_text(
                                          options.get < sol::object > ( "initiate_avatar" ), "", "martial-art avatar message" );
        definition->initiate_npc = detail::read_singular_text(
                                       options.get < sol::object > ( "initiate_npc" ), "", "martial-art NPC message" );
        definition->priority = options.get_or < std::int64_t > ( "priority", 0 );
        definition->primary_skill = options.get_or( "primary_skill", std::string() );
        definition->learn_difficulty = options.get_or < std::int64_t > ( "learn_difficulty", 0 );
        definition->teachable = options.get_or( "teachable", true );
        definition->arm_block = options.get_or < std::int64_t > ( "arm_block", 0 );
        definition->leg_block = options.get_or < std::int64_t > ( "leg_block", 0 );
        definition->arm_block_with_bio_armor_arms =
            options.get_or( "arm_block_with_bio_armor_arms", false );
        definition->leg_block_with_bio_armor_legs =
            options.get_or( "leg_block_with_bio_armor_legs", false );
        definition->strictly_unarmed = options.get_or( "strictly_unarmed", false );
        definition->strictly_melee = options.get_or( "strictly_melee", false );
        definition->allow_all_weapons = options.get_or( "allow_all_weapons", false );
        definition->force_unarmed = options.get_or( "force_unarmed", false );
        definition->prevent_weapon_blocking =
            options.get_or( "prevent_weapon_blocking", false );
        for( const char *phase : {
                 "static", "move", "pause", "hit", "attack", "dodge",
                 "block", "gethit", "miss", "crit", "kill"
             } ) {
            const std::string handler = options.get_or(
                                            std::string( "on_" ) + phase, std::string() );
            if( !handler.empty() ) {
                definition->handlers.emplace( phase, handler );
            }
        }
        return martial_art_definition_handle{
            std::move( definition ), this->token

        };
    } );
}

void character_content_transaction::impl::install_magic_type( sol::table &content )
{
    content.set_function( "MagicType", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < magic_type_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->energy_source = options.get_or( "energy", std::string( "none" ) );
        definition->vitamin = options.get_or( "vitamin", std::string() );
        definition->energy_color = options.get_or( "energy_color", std::string( "cyan" ) );
        if( const sol::optional < std::string > message =
                options.get < sol::optional < std::string>>( "cannot_cast_message" ) ) {
            definition->cannot_cast_message = *message;

        }
        if( const sol::optional < std::int64_t > maximum =
                options.get < sol::optional < std::int64_t>>( "max_book_level" ) ) {
            definition->max_book_level = *maximum;
        }
        definition->failure_cost_fraction = options.get_or(
                                                "failure_cost_fraction", 0.0 );
        definition->failure_experience_fraction = options.get_or(
                "failure_experience_fraction", 0.2 );
        definition->level_for_experience_handler = options.get_or(
                    "get_level_formula", std::string() );
        definition->experience_for_level_handler = options.get_or(
                    "exp_for_level_formula", std::string() );
        definition->casting_experience_handler = options.get_or(
                    "casting_xp_formula", std::string() );
        definition->failure_chance_handler = options.get_or(
                    "failure_chance_formula", std::string() );
        definition->failure_handler = options.get_or(
                                          "on_failure", std::string() );
        return magic_type_definition_handle{
            std::move( definition ), this->token
        };
    } );
}

void character_content_transaction::impl::install_movement_mode( sol::table &content )
{
    content.set_function( "MovementMode", [this]( const sol::table & options ) {
        if( this->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared < movement_mode_definition_data > ();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get < sol::object > ( "name" ), definition->id, "movement-mode name" );
        definition->kind = options.get_or( "kind", std::string( "walking" ) );
        definition->panel_color = options.get_or( "panel_color", std::string( "white" ) );
        definition->symbol_color = options.get_or( "symbol_color", std::string( "white" ) );
        definition->exertion = options.get_or( "exertion", 1.0 );
        definition->riding_exertion = options.get_or( "riding_exertion", 0.0 );
        definition->stamina_multiplier = options.get_or(
                                             "stamina_multiplier", 1.0 );
        definition->sound_multiplier = options.get_or(
                                           "sound_multiplier", 1.0 );
        definition->speed_multiplier = options.get_or(
                                           "speed_multiplier", 1.0 );
        definition->mech_power_kilojoules = options.get_or < std::int64_t > (
                                                "mech_power_kilojoules", 2 );
        definition->swim_speed_modifier = options.get_or < std::int64_t > (
                                              "swim_speed_modifier", 0 );
        definition->stop_hauling = options.get_or( "stop_hauling", false );
        const auto read_symbol = [&options]( const char *name ) {
            const std::string symbol = options.get_or( name, std::string() );
            const utf8_wrapper wrapped( symbol );
            if( wrapped.size() != 1 ) {
                throw std::runtime_error( std::string( "movement-mode " ) + name +
                                          " must be one Unicode codepoint" );
            }
            return wrapped.at( 0 );
        };
        definition->character_symbol = read_symbol( "character_symbol" );
        definition->panel_symbol = read_symbol( "panel_symbol" );
        return movement_mode_definition_handle{
            std::move( definition ), this->token
        };
    } );
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

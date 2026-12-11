#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

void apply_item_melee_and_magazine(
    const item_definition_data &definition, itype &native )
{
    if( definition.clear_melee_damage ) {
        native.melee.damage_map.clear();
    }
    for( const auto &[damage, amount] : definition.melee_damage ) {
        native.melee.damage_map[damage_type_id( damage )] = static_cast<float>( amount );
    }
    if( definition.clear_melee_damage || !definition.melee_damage.empty() ) {
        native.melee.finalize();
    }
    if( definition.melee_factors ) {
        item_melee_damage factors = *definition.melee_factors;
        factors.finalize();
        native.melee.scale( factors );
    }
    if( definition.melee_bonuses ) {
        item_melee_damage bonuses = *definition.melee_bonuses;
        bonuses.finalize();
        native.melee += bonuses;
    }
    if( !definition.magazine_ammo.empty() ) {
        if( !native.magazine ) {
            native.magazine = cata::make_value<islot_magazine>();
        }
        native.magazine->was_loaded = true;
        native.magazine->type.clear();
        native.magazine->capacity = 0;
        pocket_data pocket( pocket_type::MAGAZINE );
        for( const auto &[ammo, capacity] : definition.magazine_ammo ) {
            native.magazine->type.emplace( ammo );
            native.magazine->capacity = std::max(
                                            native.magazine->capacity,
                                            static_cast<int>( capacity ) );
            pocket.ammo_restriction.emplace(
                ammotype( ammo ), static_cast<int>( capacity ) );
        }
        if( definition.has_magazine_capacity ) {
            native.magazine->capacity = static_cast<int>( definition.magazine_capacity );
        }
        native.pockets.erase( std::remove_if( native.pockets.begin(), native.pockets.end(),
        []( const pocket_data & value ) {
            return value.type == pocket_type::MAGAZINE;
        } ),
        native.pockets.end() );
        native.pockets.push_back( std::move( pocket ) );
    }
    if( definition.countdown_interval ) {
        native.countdown_interval = *definition.countdown_interval;
    }
    if( definition.transform_result ) {
        native.transform_into = *definition.transform_result;
    }
}

void apply_item_builtin_use_actions(
    const item_definition_data &definition, itype &native )
{
    if( definition.clear_use_actions ) {
        native.use_methods.clear();
    }
    for( const auto *action : {
             &definition.transform_use, &definition.delayed_transform_use
         } ) {
        if( *action ) {
            auto actor = make_item_transform_actor( **action );
            const std::string type = actor->type;
            if( ( *action )->ammo_scale ) {
                native.ammo_scale.emplace( type, *( *action )->ammo_scale );
            }
            native.use_methods.insert_or_assign( type, use_function( std::move( actor ) ) );
        }
    }
    for( const std::string &action : definition.native_use_actions ) {
        native.use_methods.insert_or_assign( action, Item_factory::usage_from_string( action ) );
    }
    if( !definition.deploy_appliance.empty() ) {
        auto actor = std::make_unique<deploy_appliance_actor>();
        actor->appliance_base = itype_id( definition.deploy_appliance );
        native.use_methods.insert_or_assign( "deploy_appliance", use_function( std::move( actor ) ) );
    }
    if( definition.reveal_map ) {
        const auto &reveal = *definition.reveal_map;
        auto actor = std::make_unique<reveal_map_actor>();
        actor->radius = static_cast<int>( reveal.radius );
        actor->atlas_jurisdiction = reveal.atlas_jurisdiction;
        actor->omt_types = reveal.terrains;
        actor->message = reveal.message.native();
        native.use_methods.insert_or_assign( "reveal_map", use_function( std::move( actor ) ) );
    }
    if( !definition.learned_spells.empty() ) {
        auto actor = std::make_unique<learn_spell_actor>();
        actor->spells = definition.learned_spells;
        native.use_methods.insert_or_assign( "learn_spell", use_function( std::move( actor ) ) );
    }
    if( definition.martial_arts_manual ) {
        native.use_methods.insert_or_assign( "MA_MANUAL",
                                             Item_factory::usage_from_string( "MA_MANUAL" ) );
    }
    if( !definition.deploy_furniture.empty() ) {
        auto actor = std::make_unique<deploy_furn_actor>();
        actor->furn_type = furn_str_id( definition.deploy_furniture );
        native.use_methods.insert_or_assign( "deploy_furn", use_function( std::move( actor ) ) );
    }
    if( !definition.capture_size.empty() ) {
        native.properties["creature_size_capacity"] = definition.capture_size;
    }
    if( definition.capture_on_use ) {
        native.use_methods.insert_or_assign( "CAPTURE_MONSTER_ACT",
                                             Item_factory::usage_from_string( "CAPTURE_MONSTER_ACT" ) );
    }
    if( definition.healing ) {
        native.use_methods.insert_or_assign( "heal",
                                             use_function( std::make_unique<heal_actor>( *definition.healing ) ) );
    }
    if( definition.use_message ) {
        auto actor = std::make_unique<message_iuse>();
        actor->name = definition.use_message->name.native();
        actor->message = definition.use_message->message.native();
        native.use_methods.insert_or_assign( "message", use_function( std::move( actor ) ) );
    }
    if( definition.spell_use ) {
        native.use_methods.insert_or_assign( "cast_spell",
                                             use_function( std::make_unique<cast_spell_actor>( *definition.spell_use ) ) );
    }
    if( definition.cable_link ) {
        const auto &link = *definition.cable_link;
        if( link.ammo_scale ) {
            native.ammo_scale.emplace( "link_up", *link.ammo_scale );
        }
        native.use_methods.insert_or_assign( "link_up",
                                             use_function( std::make_unique<link_up_actor>( link.actor ) ) );
    }
    if( definition.monster_deployment ) {
        native.use_methods.insert_or_assign( "place_monster",
                                             use_function( std::make_unique<place_monster_iuse>( definition.monster_deployment->actor ) ) );
    }
    if( definition.fire_starting ) {
        native.use_methods.insert_or_assign( "firestarter",
                                             use_function( std::make_unique<firestarter_actor>( *definition.fire_starting ) ) );
    }
    if( definition.trap_placement ) {
        native.use_methods.insert_or_assign( "place_trap",
                                             use_function( std::make_unique<place_trap_actor>( definition.trap_placement->actor ) ) );
    }
    if( definition.play_instrument ) {
        native.use_methods.insert_or_assign( "play_instrument",
                                             use_function( std::make_unique<play_instrument_iuse>() ) );
    }
    if( !definition.assembled_belt.is_empty() ) {
        auto actor = std::make_unique<ammobelt_actor>();
        actor->belt = definition.assembled_belt;
        native.use_methods.insert_or_assign( "ammobelt", use_function( std::move( actor ) ) );
    }
}

void apply_item_drug_and_lua_use_actions(
    const item_definition_data &definition, const std::string &owner, itype &native )
{
    if( definition.activation ) {
        const auto &source = *definition.activation;
        auto actor = std::make_unique<consume_drug_iuse>();
        actor->activation_message = source.message.native();
        actor->moves = static_cast<int>( source.move_cost );
        for( const auto &effect : source.effects ) {
            const efftype_id effect_id( effect.id );
            if( !effect_id.is_valid() ) {
                throw std::runtime_error( "item '" + definition.id +
                                          "' activates unknown effect '" + effect.id + "'" );
            }
            iuse::effect_data native_effect( effect_id,
                                             time_duration::from_turns( static_cast<int>( effect.duration_turns ) ),
                                             bodypart_str_id::NULL_ID().id(), effect.permanent );
            native_effect.intensity = static_cast<int>( effect.intensity );
            actor->effects.push_back( std::move( native_effect ) );
        }
        for( const auto &dot : source.damage_over_time ) {
            damage_over_time_data native_dot;
            native_dot.type = damage_type_id( dot.damage_type );
            native_dot.duration = time_duration::from_turns( static_cast<int>( dot.duration_turns ) );
            native_dot.amount = dot.amount;
            for( const std::string &bp : dot.bodyparts ) {
                native_dot.bps.push_back( bodypart_str_id( bp ).id() );
            }
            actor->damage_over_time.push_back( std::move( native_dot ) );
        }
        native.use_methods.insert_or_assign( "consume_drug", use_function( std::move( actor ) ) );
    }
    if( !definition.use_handler.empty() ) {
        const std::string action_id = definition.use_action_id.empty() ?
                                      "lua_platform:" + owner + ":" + definition.use_handler :
                                      definition.use_action_id;
        const bool inserted = native.use_methods.emplace(
                                  action_id,
                                  use_function( std::make_unique<lua_platform_iuse_actor>(
                                          owner, definition.use_handler, definition.use_label,
                                          definition.use_description ) ) ).second;
        if( !inserted && ( !definition.use_action_id.empty() || definition.use_ammo_scale ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' already has use action '" + action_id + "'" );
        }
        if( definition.use_ammo_scale ) {
            native.ammo_scale.insert_or_assign( action_id, *definition.use_ammo_scale );
        }
    }
}

void apply_item_tick_and_consume_actions(
    const item_definition_data &definition, const std::string &owner, itype &native )
{
    if( definition.clear_tick_actions ) {
        native.tick_action.clear();
    }
    for( const std::string &action : definition.native_tick_actions ) {
        native.tick_action.insert_or_assign( action, Item_factory::usage_from_string( action ) );
    }
    if( definition.tick_transform ) {
        const item_transform_action &transform = *definition.tick_transform;
        if( transform.ammo_scale ) {
            native.ammo_scale.emplace( "transform", *transform.ammo_scale );
        }
        native.tick_action.insert_or_assign( "transform",
                                             use_function( make_item_transform_actor( transform ) ) );
    }
    if( definition.tick_sound ) {
        native.tick_action.insert_or_assign( "sound",
                                             use_function( std::make_unique<sound_iuse>( definition.tick_sound->actor ) ) );
    }
    if( definition.tick_music ) {
        native.tick_action.insert_or_assign( "musical_instrument",
                                             use_function( std::make_unique<musical_instrument_actor>( definition.tick_music->actor ) ) );
    }
    if( const auto *action = std::get_if<std::string>( &definition.expiry_action ) ) {
        native.countdown_action = Item_factory::usage_from_string( *action );
    } else if( const auto *spell = std::get_if<cast_spell_actor>( &definition.expiry_action ) ) {
        native.countdown_action = use_function( std::make_unique<cast_spell_actor>( *spell ) );
    }
    if( !definition.tick_handler.empty() ) {
        const std::string action_id = "lua_platform:" + owner + ":" +
                                      definition.tick_handler;
        native.tick_action.emplace(
            action_id,
            use_function( std::make_unique<lua_platform_iuse_actor>(
                              owner, definition.tick_handler,
                              authored_text{ definition.tick_handler, std::nullopt }, std::nullopt ) ) );
    }
    if( !definition.consume_handler.empty() ) {
        if( !native.comestible ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' has on_consume but no comestible slot" );
        }
        native.comestible->lua_platform_mod = owner;
        native.comestible->lua_platform_consume_handler = definition.consume_handler;
    }
    for( const auto &[original, replacement] : definition.material_replacements ) {
        native.replace_material( original, replacement );
    }
}

} // namespace

void items_content_transaction::impl::apply_item_actions(
    const item_definition_data &definition, itype &native ) const
{
    apply_item_melee_and_magazine( definition, native );
    apply_item_builtin_use_actions( definition, native );
    apply_item_drug_and_lua_use_actions( definition, owner, native );
    apply_item_tick_and_consume_actions( definition, owner, native );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

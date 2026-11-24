#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::items_detail
{

void apply_item_actions( const std::string &owner, const item_definition_data &definition,
                         itype &native )
{
    itype *const native_ptr = &native;
    if( definition.clear_melee_damage ) {
        native_ptr->melee.damage_map.clear();
    }
    for( const auto &[damage, amount] : definition.melee_damage ) {
        native_ptr->melee.damage_map[damage_type_id( damage )] = static_cast<float>( amount );
    }
    if( definition.clear_melee_damage || !definition.melee_damage.empty() ) {
        native_ptr->melee.finalize();
    }
    if( definition.melee_factors ) {
        item_melee_damage factors = *definition.melee_factors;
        factors.finalize();
        native_ptr->melee.scale( factors );
    }
    if( definition.melee_bonuses ) {
        item_melee_damage bonuses = *definition.melee_bonuses;
        bonuses.finalize();
        native_ptr->melee += bonuses;
    }
    if( !definition.magazine_ammo.empty() ) {
        if( !native_ptr->magazine ) {
            native_ptr->magazine = cata::make_value<islot_magazine>();
        }
        native_ptr->magazine->was_loaded = true;
        native_ptr->magazine->type.clear();
        native_ptr->magazine->capacity = 0;
        pocket_data pocket( pocket_type::MAGAZINE );
        for( const auto &[ammo, capacity] : definition.magazine_ammo ) {
            native_ptr->magazine->type.emplace( ammo );
            native_ptr->magazine->capacity = std::max(
                                                 native_ptr->magazine->capacity,
                                                 static_cast<int>( capacity ) );
            pocket.ammo_restriction.emplace(
                ammotype( ammo ), static_cast<int>( capacity ) );
        }
        if( definition.has_magazine_capacity ) {
            native_ptr->magazine->capacity = static_cast<int>( definition.magazine_capacity );
        }
        native_ptr->pockets.erase( std::remove_if( native_ptr->pockets.begin(), native_ptr->pockets.end(),
        []( const pocket_data & value ) {
            return value.type == pocket_type::MAGAZINE;
        } ),
        native_ptr->pockets.end() );
        native_ptr->pockets.push_back( std::move( pocket ) );
    }
    if( definition.countdown_interval ) {
        native_ptr->countdown_interval = *definition.countdown_interval;
    }
    if( definition.transform_result ) {
        native_ptr->transform_into = *definition.transform_result;
    }
    if( definition.clear_use_actions ) {
        native_ptr->use_methods.clear();
    }
    for( const auto *action : {
             &definition.transform_use, &definition.delayed_transform_use
         } ) {
        if( *action ) {
            auto actor = make_item_transform_actor( **action );
            const std::string type = actor->type;
            if( ( *action )->ammo_scale ) {
                native_ptr->ammo_scale.emplace( type, *( *action )->ammo_scale );
            }
            native_ptr->use_methods.insert_or_assign( type, use_function( std::move( actor ) ) );
        }
    }
    for( const std::string &action : definition.native_use_actions ) {
        native_ptr->use_methods.insert_or_assign( action, Item_factory::usage_from_string( action ) );
    }
    if( !definition.deploy_appliance.empty() ) {
        auto actor = std::make_unique<deploy_appliance_actor>();
        actor->appliance_base = itype_id( definition.deploy_appliance );
        native_ptr->use_methods.insert_or_assign( "deploy_appliance", use_function( std::move( actor ) ) );
    }
    if( definition.reveal_map ) {
        const auto &reveal = *definition.reveal_map;
        auto actor = std::make_unique<reveal_map_actor>();
        actor->radius = static_cast<int>( reveal.radius );
        actor->atlas_jurisdiction = reveal.atlas_jurisdiction;
        actor->omt_types = reveal.terrains;
        actor->message = reveal.message.native();
        native_ptr->use_methods.insert_or_assign( "reveal_map", use_function( std::move( actor ) ) );
    }
    if( !definition.learned_spells.empty() ) {
        auto actor = std::make_unique<learn_spell_actor>();
        actor->spells = definition.learned_spells;
        native_ptr->use_methods.insert_or_assign( "learn_spell", use_function( std::move( actor ) ) );
    }
    if( definition.martial_arts_manual ) {
        native_ptr->use_methods.insert_or_assign( "MA_MANUAL",
                Item_factory::usage_from_string( "MA_MANUAL" ) );
    }
    if( !definition.deploy_furniture.empty() ) {
        auto actor = std::make_unique<deploy_furn_actor>();
        actor->furn_type = furn_str_id( definition.deploy_furniture );
        native_ptr->use_methods.insert_or_assign( "deploy_furn", use_function( std::move( actor ) ) );
    }
    if( !definition.capture_size.empty() ) {
        native_ptr->properties["creature_size_capacity"] = definition.capture_size;
    }
    if( definition.capture_on_use ) {
        native_ptr->use_methods.insert_or_assign( "CAPTURE_MONSTER_ACT",
                Item_factory::usage_from_string( "CAPTURE_MONSTER_ACT" ) );
    }
    if( definition.healing ) {
        native_ptr->use_methods.insert_or_assign( "heal",
                use_function( std::make_unique<heal_actor>( *definition.healing ) ) );
    }
    if( definition.use_message ) {
        auto actor = std::make_unique<message_iuse>();
        actor->name = definition.use_message->name.native();
        actor->message = definition.use_message->message.native();
        native_ptr->use_methods.insert_or_assign( "message", use_function( std::move( actor ) ) );
    }
    if( definition.spell_use ) {
        native_ptr->use_methods.insert_or_assign( "cast_spell",
                use_function( std::make_unique<cast_spell_actor>( *definition.spell_use ) ) );
    }
    if( definition.cable_link ) {
        const auto &link = *definition.cable_link;
        if( link.ammo_scale ) {
            native_ptr->ammo_scale.emplace( "link_up", *link.ammo_scale );
        }
        native_ptr->use_methods.insert_or_assign( "link_up",
                use_function( std::make_unique<link_up_actor>( link.actor ) ) );
    }
    if( definition.monster_deployment ) {
        native_ptr->use_methods.insert_or_assign( "place_monster",
                use_function( std::make_unique<place_monster_iuse>( definition.monster_deployment->actor ) ) );
    }
    if( definition.fire_starting ) {
        native_ptr->use_methods.insert_or_assign( "firestarter",
                use_function( std::make_unique<firestarter_actor>( *definition.fire_starting ) ) );
    }
    if( definition.trap_placement ) {
        native_ptr->use_methods.insert_or_assign( "place_trap",
                use_function( std::make_unique<place_trap_actor>( definition.trap_placement->actor ) ) );
    }
    if( definition.play_instrument ) {
        native_ptr->use_methods.insert_or_assign( "play_instrument",
                use_function( std::make_unique<play_instrument_iuse>() ) );
    }
    if( !definition.assembled_belt.is_empty() ) {
        auto actor = std::make_unique<ammobelt_actor>();
        actor->belt = definition.assembled_belt;
        native_ptr->use_methods.insert_or_assign( "ammobelt", use_function( std::move( actor ) ) );
    }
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
        native_ptr->use_methods.insert_or_assign( "consume_drug", use_function( std::move( actor ) ) );
    }
    if( !definition.use_handler.empty() ) {
        const std::string action_id = definition.use_action_id.empty() ?
                                      "lua_platform:" + owner + ":" + definition.use_handler :
                                      definition.use_action_id;
        const bool inserted = native_ptr->use_methods.emplace(
                                  action_id,
                                  use_function( std::make_unique<lua_platform_iuse_actor>(
                                          owner, definition.use_handler, definition.use_label,
                                          definition.use_description ) ) ).second;
        if( !inserted && ( !definition.use_action_id.empty() || definition.use_ammo_scale ) ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' already has use action '" + action_id + "'" );
        }
        if( definition.use_ammo_scale ) {
            native_ptr->ammo_scale.insert_or_assign( action_id, *definition.use_ammo_scale );
        }
    }
    if( definition.clear_tick_actions ) {
        native_ptr->tick_action.clear();
    }
    for( const std::string &action : definition.native_tick_actions ) {
        native_ptr->tick_action.insert_or_assign( action, Item_factory::usage_from_string( action ) );
    }
    if( definition.tick_transform ) {
        const item_transform_action &transform = *definition.tick_transform;
        if( transform.ammo_scale ) {
            native_ptr->ammo_scale.emplace( "transform", *transform.ammo_scale );
        }
        native_ptr->tick_action.insert_or_assign( "transform",
                use_function( make_item_transform_actor( transform ) ) );
    }
    if( definition.tick_sound ) {
        native_ptr->tick_action.insert_or_assign( "sound",
                use_function( std::make_unique<sound_iuse>( definition.tick_sound->actor ) ) );
    }
    if( definition.tick_music ) {
        native_ptr->tick_action.insert_or_assign( "musical_instrument",
                use_function( std::make_unique<musical_instrument_actor>( definition.tick_music->actor ) ) );
    }
    if( const auto *action = std::get_if<std::string>( &definition.expiry_action ) ) {
        native_ptr->countdown_action = Item_factory::usage_from_string( *action );
    } else if( const auto *spell = std::get_if<cast_spell_actor>( &definition.expiry_action ) ) {
        native_ptr->countdown_action = use_function( std::make_unique<cast_spell_actor>( *spell ) );
    }
    if( !definition.tick_handler.empty() ) {
        const std::string action_id = "lua_platform:" + owner + ":" +
                                      definition.tick_handler;
        native_ptr->tick_action.emplace(
            action_id,
            use_function( std::make_unique<lua_platform_iuse_actor>(
                              owner, definition.tick_handler,
                              authored_text{ definition.tick_handler, std::nullopt }, std::nullopt ) ) );
    }
    if( !definition.consume_handler.empty() ) {
        if( !native_ptr->comestible ) {
            throw std::runtime_error( "item '" + definition.id +
                                      "' has on_consume but no comestible slot" );
        }
        native_ptr->comestible->lua_platform_mod = owner;
        native_ptr->comestible->lua_platform_consume_handler = definition.consume_handler;
    }
    for( const auto &[original, replacement] : definition.material_replacements ) {
        native_ptr->replace_material( original, replacement );
    }
}

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM

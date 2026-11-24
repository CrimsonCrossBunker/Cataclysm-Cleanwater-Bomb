#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::append_fingerprint_definitions( std::uint64_t &state ) const
{
    const auto *pimpl_ = this;
    for( const auto &entry : pimpl_->items ) {
        const auto &v = *entry.definition;
        hash_part( state, "item" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, v.is_abstract ? "abstract" : "concrete" );
        // An omitted patch field inherits its source; an explicitly
        // supplied default value overwrites it. Both have identical
        // stored values, so include presence in the reload fingerprint.
        for( const bool present : {
                 v.has_name, v.has_description, v.has_symbol,
                 v.has_mass, v.has_volume, v.has_price, v.has_price_postapoc,
                 v.has_color, v.has_category, v.has_looks_like, v.has_magazine_capacity
             } ) {
            hash_part( state, present ? "present" : "absent" );
        }
        hash_part( state, v.id );
        hash_part( state, v.copy_from );
        hash_part( state, v.name );
        hash_part( state, v.description );
        const auto hash_text = [&state]( const std::optional<localized_text> &text ) {
            hash_part( state, text ? "localized" : "literal" );
            if( text ) {
                hash_part( state, text->context ? "context" : "no_context" );
                hash_part( state, text->context.value_or( "" ) );
                hash_part( state, text->plural ? "plural" : "no_plural" );
                hash_part( state, text->plural.value_or( "" ) );
            }
        };
        hash_text( v.translated_name );
        hash_text( v.translated_description );
        hash_part( state, v.symbol );
        hash_part( state, std::to_string( v.mass_grams ) );
        if( v.mass_milligrams ) {
            hash_part( state, "mass_milligrams" );
            hash_part( state, std::to_string( *v.mass_milligrams ) );
        }
        hash_part( state, std::to_string( v.volume_ml ) );
        hash_part( state, v.longest_side ? std::to_string( units::to_millimeter( *v.longest_side ) ) :
                   "inherit_length" );
        hash_part( state, std::to_string( v.price_cents ) );
        hash_part( state, std::to_string( v.price_postapoc_cents ) );
        hash_part( state, v.color );
        hash_part( state, v.category );
        hash_part( state, v.looks_like );
        hash_part( state, v.ascii_picture.value_or( "inherit_picture" ) );
        hash_part( state, v.snippet_category.value_or( "inherit_snippets" ) );
        hash_part( state, v.melee_to_hit ? std::to_string( *v.melee_to_hit ) : "inherit_accuracy" );
        hash_part( state, v.electronic_size_kb ? std::to_string( *v.electronic_size_kb ) :
                   "inherit_file_size" );
        hash_part( state, v.stackable ? ( *v.stackable ? "stackable" : "nonstackable" ) :
                   "inherit_stackable" );
        hash_part( state, v.stack_size ? std::to_string( *v.stack_size ) : "inherit_stack_size" );
        hash_part( state, v.light ? std::to_string( *v.light ) : "inherit_light" );
        hash_part( state, v.max_worn ? std::to_string( *v.max_worn ) : "inherit_max_worn" );
        hash_part( state, v.insulation ? std::to_string( *v.insulation ) : "inherit_insulation" );
        hash_part( state, v.display_type ? std::to_string( static_cast<int>( *v.display_type ) ) :
                   "inherit_display_type" );
        hash_part( state, v.expand_snippets ? ( *v.expand_snippets ? "expand" : "unexpanded" ) :
                   "inherit_expand_snippets" );
        for( const auto &list : {
                 &v.techniques, &v.weapon_categories, &v.field_emissions, &v.repair_materials,
                 &v.removed_techniques, &v.removed_qualities
             } ) {
            hash_part( state, *list ? std::to_string( ( *list )->size() ) : "inherit_list" );
            if( *list ) {
                for( const auto &id : **list ) {
                    hash_part( state, id );
                }
            }
        }
        hash_part( state, v.phase ? std::to_string( static_cast<int>( *v.phase ) ) :
                   "inherit_phase" );
        hash_part( state, v.fall_damage_reduction ? std::to_string( *v.fall_damage_reduction ) :
                   "inherit_fall_damage_reduction" );
        hash_part( state, v.repair_like ? v.repair_like->str() : "inherit_repair_like" );
        hash_part( state, v.source_monster ? v.source_monster->str() : "inherit_source_monster" );
        for( const auto &[field, member] : item_measurement_changes::fields ) {
            if( const auto &change = v.measurements.*member ) {
                hash_part( state, field );
                if( change->factor ) {
                    std::ostringstream factor;
                    factor << std::hexfloat << *change->factor;
                    hash_part( state, factor.str() );
                } else {
                    hash_part( state, std::to_string( change->offset ) );
                }
            }
        }
        for( const auto &[original, replacement] : v.material_replacements ) {
            hash_part( state, "replace_material" );
            hash_part( state, original.str() );
            hash_part( state, replacement.str() );
        }
        for( const auto &[id, weight] : v.faults ) {
            hash_part( state, "item_fault" );
            hash_part( state, id.str() );
            hash_part( state, std::to_string( weight ) );
        }
        for( const auto &[weight, extra, multiplier, id] : v.fault_groups ) {
            std::ostringstream factor;
            factor << std::hexfloat << multiplier;
            hash_part( state, "item_fault_group" );
            hash_part( state, id );
            hash_part( state, std::to_string( weight ) );
            hash_part( state, std::to_string( extra ) );
            hash_part( state, factor.str() );
        }
        if( v.throwing_damage ) {
            hash_part( state, "throwing_damage" );
            hash_item_damage( state, *v.throwing_damage );
        }
        if( v.throwing_recovery_chance ) {
            hash_part( state, "throwing_recovery_chance" );
            hash_part( state, std::to_string( *v.throwing_recovery_chance ) );
        }
        if( v.replace_throw_correction ) {
            hash_part( state, v.throw_correction ? "replace_throw_correction" : "clear_throw_correction" );
            if( v.throw_correction ) {
                hash_throw_correction( state, *v.throw_correction );
            }
        }
        if( v.minimum_skills ) {
            hash_part( state, "minimum_skills" );
            hash_part( state, std::to_string( v.minimum_skills->size() ) );
            for( const auto &[skill, level] : *v.minimum_skills ) {
                hash_part( state, skill.str() );
                hash_part( state, std::to_string( level ) );
            }
        }
        if( v.clear_mounted_charge ) {
            hash_part( state, "clear_mounted_charge" );
        } else if( v.mounted_charge ) {
            std::ostringstream factors;
            factors << std::hexfloat << v.mounted_charge->multiplier_per_step << ' '
                    << v.mounted_charge->max_multiplier;
            hash_part( state, "mounted_charge" );
            hash_part( state, v.mounted_charge->damage_type );
            hash_part( state, std::to_string( v.mounted_charge->max_steps ) );
            hash_part( state, factors.str() );
        }
        for( const auto *adjustment : {
                 &v.melee_factors, &v.melee_bonuses
             } ) {
            if( *adjustment ) {
                const item_melee_damage &damage = **adjustment;
                const std::map<damage_type_id, float> ordered( damage.damage_map.begin(),
                        damage.damage_map.end() );
                hash_part( state, damage.default_value == 1.0f ? "melee_factors" : "melee_bonuses" );
                for( const auto &[type, value] : ordered ) {
                    std::ostringstream exact;
                    exact << std::hexfloat << value;
                    hash_part( state, type.str() );
                    hash_part( state, exact.str() );
                }
            }
        }
        hash_part( state, v.replace_qualities ? "replace_qualities" : "inherit_qualities" );
        if( v.charged_qualities ) {
            hash_part( state, "charged_qualities" );
            hash_part( state, std::to_string( v.charged_qualities->size() ) );
            for( const quality_level &quality : *v.charged_qualities ) {
                std::ostringstream speed;
                speed << std::hexfloat << quality.speed;
                hash_part( state, quality.id );
                hash_part( state, std::to_string( quality.level ) );
                hash_part( state, speed.str() );
            }
        }
        for( const auto &[quality, offset] : v.quality_adjustments ) {
            hash_part( state, "adjust_quality" );
            hash_part( state, quality.str() );
            hash_part( state, std::to_string( offset ) );
        }
        hash_part( state, v.replace_pockets ? "replace_pockets" : "inherit_pockets" );
        hash_part( state, v.variant_kind ? std::to_string( static_cast<int>( *v.variant_kind ) ) :
                   "inherit_variant_kind" );
        if( v.variants ) {
            hash_part( state, "replace_item_variants" );
            for( const auto &variant : *v.variants ) {
                hash_part( state, variant.id );
                hash_part( state, variant.name.raw );
                hash_text( variant.name.translated );
                hash_part( state, variant.description );
                hash_part( state, variant.symbol.value_or( "inherit_symbol" ) );
                hash_part( state, variant.color.value_or( "inherit_color" ) );
                hash_part( state, variant.ascii_picture );
                hash_part( state, std::to_string( variant.weight ) );
                hash_part( state, variant.append ? "append" : "replace" );
                hash_part( state, variant.expand_snippets ? "expand" : "keep_snippets" );
            }
        }
        if( v.conditional_names ) {
            hash_part( state, "replace_item_conditional_names" );
            hash_part( state, std::to_string( v.conditional_names->size() ) );
            for( const auto &rule : *v.conditional_names ) {
                hash_part( state, std::to_string( rule.kind ) );
                hash_part( state, rule.key );
                hash_part( state, rule.value );
                hash_part( state, rule.name.raw );
                hash_text( rule.name.translated );
            }
        }
        hash_part( state, v.default_container ? "container" : "inherit_container" );
        hash_part( state, v.default_container.value_or( "" ) );
        hash_part( state, std::to_string( v.magazine_capacity ) );
        hash_part( state, v.clear_use_actions ? "clear_use_actions" : "inherit_use_actions" );
        hash_part( state, v.deploy_appliance );
        if( v.reveal_map ) {
            hash_part( state, "reveal_map" );
            hash_part( state, std::to_string( v.reveal_map->radius ) );
            hash_part( state, v.reveal_map->atlas_jurisdiction );
            hash_part( state, v.reveal_map->message );
            for( const auto &[target, match] : v.reveal_map->terrains ) {
                hash_part( state, target );
                hash_part( state, std::to_string( static_cast<int>( match ) ) );
            }
        }
        hash_part( state, std::to_string( v.native_use_actions.size() ) );
        for( const auto &action : v.native_use_actions ) {
            hash_part( state, action );
        }
        hash_part( state, v.martial_arts_manual ? "martial_arts_manual" : "inherit_manual" );
        hash_part( state, v.clear_flags ? "clear_item_flags" : "inherit_item_flags" );
        hash_part( state, v.clear_melee_damage ? "clear_melee_damage" : "inherit_melee_damage" );
        hash_part( state, v.clear_tick_actions ? "clear_tick_actions" : "inherit_tick_actions" );
        for( const std::string &action : v.native_tick_actions ) {
            hash_part( state, "native_on_tick" );
            hash_part( state, action );
        }
        if( v.tick_transform ) {
            hash_part( state, "transform_on_tick" );
            hash_item_transform_action( state, *v.tick_transform );
        }
        if( v.tick_sound ) {
            const auto &sound = *v.tick_sound;
            hash_part( state, "sound_on_tick" );
            hash_part( state, sound.message );
            hash_part( state, std::to_string( sound.actor.sound_volume ) );
            hash_part( state, io::enum_to_string( sound.actor.sound_type ) );
            hash_part( state, sound.actor.sound_id );
            hash_part( state, sound.actor.sound_variant );
        }
        if( v.tick_music ) {
            const auto &music = *v.tick_music;
            hash_part( state, "music_on_tick" );
            for( const int value : {
                     music.actor.volume, music.actor.fun, music.actor.fun_bonus,
                     music.actor.speed_penalty, to_turns<int>( music.actor.description_frequency )
                 } ) {
                hash_part( state, std::to_string( value ) );
            }
            for( const auto *texts : {
                     &music.player_text, &music.npc_text
                 } ) {
                hash_part( state, std::to_string( texts->size() ) );
                for( const authored_text &message : *texts ) {
                    hash_part( state, message );
                }
            }
        }
        hash_part( state, v.tick_handler );
        hash_part( state, v.has_tool ? "tool" : "inherit_tool" );
        if( v.tool ) {
            for( const auto &setting : item_definition_data::tool_data::charge_settings ) {
                const auto &charge = ( *v.tool ).*setting.authored;
                hash_part( state, charge ? std::to_string( *charge ) : "inherit" );
            }
            hash_part( state, v.tool->power_draw ?
                       std::to_string( units::to_milliwatt( *v.tool->power_draw ) ) : "inherit_power" );
            hash_part( state, v.tool->subtype ? v.tool->subtype->str() : "inherit_subtype" );
            if( v.tool->revert_message ) {
                hash_part( state, "tool_revert_message" );
                hash_part( state, *v.tool->revert_message );
            }
            hash_part( state, v.tool->ammo_types ? "tool_ammo" : "inherit_tool_ammo" );
            if( v.tool->ammo_types ) {
                for( const std::string &ammo : *v.tool->ammo_types ) {
                    hash_part( state, ammo );
                }
            }
        }
        for( const auto &authored : v.pockets ) {
            const pocket_data &pocket = authored.native;
            hash_part( state, io::enum_to_string( pocket.type ) );
            hash_part( state, std::to_string( pocket.ememory_max / 1_KB ) );
            for( const auto &[ammo, capacity] : pocket.ammo_restriction ) {
                hash_part( state, "pocket_ammo" );
                hash_part( state, ammo.str() );
                hash_part( state, std::to_string( capacity ) );
            }
            hash_part( state, std::to_string( units::to_milliliter( pocket.raw_volume_capacity ) ) );
            hash_part( state, std::to_string( units::to_milligram( pocket.max_contains_weight ) ) );
            hash_part( state, std::to_string( units::to_millimeter( pocket.max_item_length ) ) );
            hash_part( state, std::to_string( units::to_millimeter( pocket.min_item_length ) ) );
            hash_part( state, std::to_string( units::to_milliliter( pocket.min_item_volume ) ) );
            hash_part( state, pocket.max_item_volume ?
                       std::to_string( units::to_milliliter( *pocket.max_item_volume ) ) : "no_maximum_item_volume" );
            hash_part( state, std::to_string( units::to_milliliter( pocket.magazine_well ) ) );
            hash_part( state, std::to_string( pocket.moves ) );
            hash_part( state, std::to_string( pocket.weight_multiplier ) );
            hash_part( state, std::to_string( pocket.volume_encumber_modifier ) );
            std::ostringstream factors;
            factors << std::hexfloat << pocket.spoil_multiplier << ' ' << pocket.volume_multiplier << ' '
                    << pocket.insulation;
            if( pocket.sealed_data ) {
                factors << ' ' << pocket.sealed_data->spoil_multiplier;
            }
            hash_part( state, factors.str() );
            for( const bool option : {
                     pocket.watertight, pocket.airtight, pocket.open_container,
                     pocket.transparent, pocket.fire_protection, pocket.rigid, pocket.holster,
                     pocket.forbidden
                 } ) {
                hash_part( state, option ? "yes" : "no" );
            }
            hash_part( state, pocket.default_magazine.str() );
            hash_part( state, authored.description );
            for( const material_id &material : pocket.material_restriction ) {
                hash_part( state, "allowed_material" );
                hash_part( state, material.str() );
            }
            for( const flag_id &flag : pocket.get_flag_restrictions() ) {
                hash_part( state, "allowed_flag" );
                hash_part( state, flag.str() );
            }
            for( const itype_id &item_id : pocket.item_id_restriction ) {
                hash_part( state, "allowed_item" );
                hash_part( state, item_id.str() );
            }
        }
        hash_part( state, v.has_armor ? "armor" : "inherit_armor" );
        if( v.armor ) {
            hash_part( state, v.armor->warmth ? std::to_string( *v.armor->warmth ) : "inherit_warmth" );
            hash_part( state, v.armor->max_worn ? std::to_string( *v.armor->max_worn ) : "inherit_max_worn" );
        }
        for( const auto &portion : v.armor_portions ) {
            hash_part( state, "armor_portion" );
            hash_part( state, std::to_string( portion.encumbrance ) );
            hash_part( state, std::to_string( portion.coverage ) );
            hash_part( state, std::to_string( portion.material_thickness ) );
            hash_part( state, std::to_string( portion.environmental_protection ) );
            for( const std::string &material : portion.materials ) {
                hash_part( state, "armor_material" );
                hash_part( state, material );
            }
            for( const std::string &part : portion.covers ) {
                hash_part( state, "body_part" );
                hash_part( state, part );
            }
            for( const std::string &part : portion.sub_parts ) {
                hash_part( state, "sub_part" );
                hash_part( state, part );
            }
        }
        for( const auto &[ammo, capacity] : v.ammo_pocket ) {
            hash_part( state, "ammo_pocket" );
            hash_part( state, ammo );
            hash_part( state, std::to_string( capacity ) );
        }
        for( const std::string &enchantment : v.passive_enchantments ) {
            hash_part( state, "passive_enchantment" );
            hash_part( state, enchantment );
        }
        hash_part( state, v.deploy_furniture );
        hash_part( state, v.capture_size );
        hash_part( state, v.capture_on_use ? "capture_on_use" : "no_capture_action" );
        if( v.use_message ) {
            hash_part( state, "message_on_use" );
            hash_part( state, v.use_message->name );
            hash_part( state, v.use_message->message );
        }
        if( v.cable_link ) {
            const auto &link = *v.cable_link;
            const link_up_actor &actor = link.actor;
            hash_part( state, "link_cable" );
            hash_part( state, link.menu_text );
            hash_part( state, std::to_string( actor.cable_length ) );
            hash_part( state, std::to_string( units::to_milliwatt( actor.charge_rate ) ) );
            hash_part( state, std::to_string( actor.move_cost ) );
            std::ostringstream efficiency;
            efficiency << std::hexfloat << actor.efficiency;
            hash_part( state, efficiency.str() );
            hash_part( state, link.ammo_scale ? std::to_string( *link.ammo_scale ) : "inherit_ammo_scale" );
            for( const link_state target : actor.targets ) {
                hash_part( state, "target" );
                hash_part( state, io::enum_to_string( target ) );
            }
            for( const std::string &id : actor.can_extend ) {
                hash_part( state, "can_extend" );
                hash_part( state, id );
            }
        }
        if( v.play_instrument ) {
            hash_part( state, "play_instrument" );
        }
        if( v.monster_deployment ) {
            const auto &deployment = *v.monster_deployment;
            const place_monster_iuse &actor = deployment.actor;
            hash_part( state, "deploy_monster" );
            hash_part( state, actor.mtypeid.str() );
            hash_part( state, deployment.friendly_message );
            hash_part( state, deployment.hostile_message );
            hash_part( state, actor.place_randomly ? "random" : "choose" );
            hash_part( state, actor.is_pet ? "pet" : "programmed" );
            hash_part( state, std::to_string( actor.moves ) );
            hash_part( state, std::to_string( actor.difficulty ) );
            hash_part( state, std::to_string( actor.need_charges ) );
            hash_part( state, std::to_string( actor.skills.size() ) );
            for( const skill_id &skill : actor.skills ) {
                hash_part( state, skill.str() );
            }
        }
        if( v.fire_starting ) {
            const firestarter_actor &actor = *v.fire_starting;
            hash_part( state, "firestarter" );
            hash_part( state, std::to_string( actor.moves_cost_fast ) );
            hash_part( state, std::to_string( actor.moves_cost_slow ) );
            hash_part( state, actor.need_sunlight ? "sunlight" : "any_light" );
            hash_part( state, std::to_string( actor.qualities_needed.size() ) );
            for( const auto &[quality, level] : actor.qualities_needed ) {
                hash_part( state, quality.str() );
                hash_part( state, std::to_string( level ) );
            }
        }
        if( v.trap_placement ) {
            const auto &placement = *v.trap_placement;
            const place_trap_actor &actor = placement.actor;
            const auto hash_placement = [&state]( const place_trap_actor::data & data,
            const authored_text & message ) {
                hash_part( state, data.trap.str() );
                hash_part( state, std::to_string( data.moves ) );
                hash_part( state, std::to_string( data.practice ) );
                hash_part( state, message );
            };
            hash_part( state, "place_trap" );
            hash_placement( actor.unburied_data, placement.message );
            hash_placement( actor.buried_data, placement.buried_message );
            hash_part( state, placement.bury_question );
            hash_part( state, actor.needs_neighbor_terrain.str() );
            hash_part( state, actor.outer_layer_trap.str() );
            for( const bool option : {
                     actor.allow_underwater, actor.allow_under_player,
                     actor.needs_solid_neighbor
                 } ) {
                hash_part( state, option ? "enabled" : "disabled" );
            }
        }
        if( v.healing ) {
            const heal_actor &heal = *v.healing;
            hash_part( state, "heal" );
            hash_part( state, std::to_string( heal.move_cost ) );
            hash_part( state, std::to_string( heal.bleed ) );
            std::ostringstream values;
            values << std::hexfloat;
            for( float value : {
                     heal.limb_power, heal.head_power, heal.torso_power,
                     heal.limb_scaling, heal.head_scaling, heal.torso_scaling,
                     heal.bandages_power, heal.bandages_scaling, heal.disinfectant_power,
                     heal.disinfectant_scaling, heal.bite, heal.infect
                 } ) {
                values << value << ' ';
            }
            hash_part( state, values.str() );
            hash_part( state, heal.used_up_item_id.str() );
            hash_part( state, std::to_string( heal.used_up_item_quantity ) );
            hash_part( state, std::to_string( heal.used_up_item_charges ) );
            for( const flag_id &flag : heal.used_up_item_flags ) {
                hash_part( state, flag.str() );
            }
        }
        for( const auto *entry : {
                 &v.transform_use, &v.delayed_transform_use
             } ) {
            if( *entry ) {
                hash_item_transform_action( state, **entry );
            }
        }
        if( v.transform_result ) {
            hash_part( state, "automatic_transform" );
            hash_item_transformation( state, *v.transform_result );
        }
        if( v.countdown_interval ) {
            hash_part( state, "countdown" );
            hash_part( state, std::to_string( to_turns<int>( *v.countdown_interval ) ) );
        }
        if( v.spell_use ) {
            hash_item_spell_action( state, *v.spell_use );
        }
        if( const auto *action = std::get_if<std::string>( &v.expiry_action ) ) {
            hash_part( state, "native_on_expiry" );
            hash_part( state, *action );
        } else if( const auto *spell = std::get_if<cast_spell_actor>( &v.expiry_action ) ) {
            hash_part( state, "spell_on_expiry" );
            hash_item_spell_action( state, *spell );
        }
        if( !v.assembled_belt.is_empty() ) {
            hash_part( state, "ammobelt" );
            hash_part( state, v.assembled_belt.str() );
        }
        if( v.activation ) {
            hash_part( state, "activate_effects" );
            hash_part( state, v.activation->message );
            hash_part( state, std::to_string( v.activation->move_cost ) );
            for( const auto &effect : v.activation->effects ) {
                hash_part( state, effect.id );
                hash_part( state, std::to_string( effect.duration_turns ) );
                hash_part( state, std::to_string( effect.intensity ) );
                hash_part( state, effect.permanent ? "permanent" : "temporary" );
            }
            for( const auto &dot : v.activation->damage_over_time ) {
                hash_part( state, dot.damage_type );
                hash_part( state, std::to_string( dot.duration_turns ) );
                hash_part( state, std::to_string( dot.amount ) );
                for( const std::string &bp : dot.bodyparts ) {
                    hash_part( state, bp );
                }
            }
        }
        if( !v.learned_spells.empty() ) {
            hash_part( state, "learn_spells" );
            for( const std::string &spell : v.learned_spells ) {
                hash_part( state, spell );
            }
        }
        hash_part( state, v.use_handler );
        if( !v.use_action_id.empty() ) {
            hash_part( state, "use_action_id" );
            hash_part( state, v.use_action_id );
        }
        if( v.use_ammo_scale ) {
            hash_part( state, "use_ammo_scale" );
            hash_part( state, std::to_string( *v.use_ammo_scale ) );
        }
        hash_part( state, v.use_label.raw );
        hash_text( v.use_label.translated );
        hash_part( state, v.use_description ? "use_description" : "no_use_description" );
        if( v.use_description ) {
            hash_part( state, v.use_description->raw );
            hash_text( v.use_description->translated );
        }
        hash_part( state, v.consume_handler );
        if( v.ammunition ) {
            const item_definition_data::ammunition_data &ammo = *v.ammunition;
            hash_part( state, "ammunition" );
            hash_part( state, ammo.type );
            hash_part( state, ammo.count ? std::to_string( *ammo.count ) : "inherited_count" );
            hash_part( state, ammo.stack_size ? std::to_string( *ammo.stack_size ) : "inherited_stack_size" );
            if( ammo.damage ) {
                hash_part( state, "ammo_damage" );
                hash_item_damage( state, *ammo.damage );
            }
            if( ammo.dispersion ) {
                hash_part( state, "ammo_dispersion" );
                hash_part( state, std::to_string( *ammo.dispersion ) );
            }
            if( ammo.loudness ) {
                hash_part( state, "ammo_loudness" );
                hash_part( state, std::to_string( *ammo.loudness ) );
            }
            if( ammo.recovery_chance ) {
                hash_part( state, "ammo_recovery_chance" );
                hash_part( state, std::to_string( *ammo.recovery_chance ) );
            }
        }
        if( v.comestible ) {
            const item_definition_data::comestible_data &food = *v.comestible;
            hash_part( state, "comestible" );
            hash_part( state, food.type );
            hash_part( state, std::to_string( food.calories ) );
            hash_part( state, std::to_string( food.fun ) );
            hash_part( state, std::to_string( food.healthy ) );
            hash_part( state, std::to_string( food.quench ) );
            hash_part( state, std::to_string( food.spoils_in_turns ) );
            hash_part( state, std::to_string( food.freezing_point_celsius ) );
            hash_part( state, std::to_string( food.charges ) );
            hash_part( state, std::to_string( food.stack_size ) );
            for( const auto &[vitamin_key, amount] : food.vitamins ) {
                hash_part( state, vitamin_key );
                hash_part( state, std::to_string( amount ) );
            }
        }
        if( v.book ) {
            const item_definition_data::book_data &book = *v.book;
            hash_part( state, "book" );
            hash_part( state, book.skill );
            hash_part( state, book.martial_art );
            hash_part( state, std::to_string( book.required_level ) );
            hash_part( state, std::to_string( book.maximum_level ) );
            hash_part( state, std::to_string( book.intelligence ) );
            hash_part( state, std::to_string( book.read_time_turns ) );
            hash_part( state, std::to_string( book.fun ) );
            hash_part( state, std::to_string( book.chapters ) );
            hash_part( state, book.scannable ? "scannable" : "unscannable" );
            hash_part( state, book.generic ? "generic" : "specific" );
            for( const book_proficiency_bonus &bonus : book.proficiencies ) {
                hash_part( state, bonus.id.str() );
                std::ostringstream factors;
                factors << std::hexfloat << bonus.time_factor << ' ' << bonus.fail_factor << ' ' << bonus.cap;
                hash_part( state, factors.str() );
                hash_part( state, bonus.include_prereqs ? "include_prerequisites" : "no_prerequisites" );
            }
        }
        for( const auto &m : v.materials ) {
            hash_part( state, m.id );
            hash_part( state, std::to_string( m.portions ) );
        }
        for( const auto &q : v.qualities ) {
            hash_part( state, q.id );
            hash_part( state, std::to_string( q.level ) );
            hash_part( state, std::to_string( q.speed ) );
        }
        for( const auto &id : v.flags ) {
            hash_part( state, id );
        }
        for( const auto &[id, amount] : v.melee_damage ) {
            hash_part( state, id );
            hash_part( state, std::to_string( amount ) );
        }
        for( const auto &[id, amount] : v.magazine_ammo ) {
            hash_part( state, id );
            hash_part( state, std::to_string( amount ) );
        }
    }
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

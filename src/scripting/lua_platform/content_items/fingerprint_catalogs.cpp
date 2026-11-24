#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::append_fingerprint_catalogs(
    const items_content_fingerprint_phase phase, std::uint64_t &state ) const
{
    const auto *pimpl_ = this;
    switch( phase ) {
        case items_content_fingerprint_phase::foundations:
            for( const auto &entry : pimpl_->item_migrations ) {
                const migration &native = entry->specification;
                hash_part( state, "item_migration" );
                hash_part( state, std::to_string( entry->from.size() ) );
                for( const itype_id &id : entry->from ) {
                    hash_part( state, id.str() );
                }
                hash_part( state, native.replace.str() );
                hash_part( state, native.variant );
                hash_part( state, native.from_variant ? "from_variant" : "blanket" );
                if( native.from_variant ) {
                    hash_part( state, *native.from_variant );
                }
                hash_part( state, std::to_string( native.charges ) );
                hash_part( state, native.sealed ? "sealed" : "unsealed" );
                hash_part( state, native.reset_item_vars ? "reset_vars" : "keep_vars" );
                hash_part( state, std::to_string( native.flags.size() ) );
                for( const std::string &flag : native.flags ) {
                    hash_part( state, flag );
                }
                hash_part( state, std::to_string( native.contents.size() ) );
                for( const migration::content &carried : native.contents ) {
                    hash_part( state, carried.id.str() );
                    hash_part( state, std::to_string( carried.count ) );
                }
            }
            for( const json_flag_registration &entry : pimpl_->json_flags ) {
                hash_part( state, "json_flag" );
                hash_part( state, operation_name( entry.operation ) );
                const auto &v = *entry.definition;
                hash_part( state, v.id );
                hash_part( state, v.info );
                hash_part( state, v.restriction );
                hash_part( state, v.name );
                hash_part( state, v.item_prefix );
                hash_part( state, v.item_suffix );
                hash_part( state, v.requires_flag );
                hash_part( state, std::to_string( v.taste_modifier ) );
                hash_part( state, v.inherit ? "inherit" : "local" );
                hash_part( state, v.craft_inherit ? "craft_inherit" : "no_craft_inherit" );
                for( const auto &id : v.conflicts ) {
                    hash_part( state, id );
                }
            }
            for( const math_function_registration &entry : pimpl_->math_functions ) {
                hash_part( state, "math_function" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, std::to_string( entry.definition->num_args ) );
                hash_part( state, entry.definition->expression );
            }
            for( const tool_quality_registration &entry : pimpl_->tool_qualities ) {
                hash_part( state, "tool_quality" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, entry.definition->name );
                for( const auto &[level, text] : entry.definition->usages ) {
                    hash_part( state, std::to_string( level ) );
                    hash_part( state, text );
                }
            }
            for( const skill_display_registration &entry : pimpl_->skill_displays ) {
                hash_part( state, "skill_display" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, entry.definition->label );
            }
            for( const skill_registration &entry : pimpl_->skills ) {
                hash_part( state, "skill" );
                hash_part( state, operation_name( entry.operation ) );
                const auto &v = *entry.definition;
                hash_part( state, v.id );
                hash_part( state, v.name );
                hash_part( state, v.description );
                hash_part( state, v.display_category );
                hash_part( state, std::to_string( v.sort_rank ) );
                hash_part( state, v.consumes_focus ? "focus" : "no_focus" );
                hash_part( state, v.teachable ? "teachable" : "not_teachable" );
                hash_part( state, v.obsolete ? "obsolete" : "current" );
                hash_part( state, std::to_string( v.attack_min_time ) );
                hash_part( state, std::to_string( v.attack_base_time ) );
                hash_part( state, std::to_string( v.attack_reduction_per_level ) );
                hash_part( state, std::to_string( v.companion_combat_rank_factor ) );
                hash_part( state, std::to_string( v.companion_survival_rank_factor ) );
                hash_part( state, std::to_string( v.companion_industry_rank_factor ) );
                hash_part( state, "tags" );
                for( const auto &tag : v.tags ) {
                    hash_part( state, tag );
                }
                hash_part( state, "companion_practice" );
                for( const auto &[id, weight] : v.companion_practice ) {
                    hash_part( state, id );
                    hash_part( state, std::to_string( weight ) );
                }
                hash_part( state, "theory_descriptions" );
                for( const auto &[level, description] : v.theory_descriptions ) {
                    hash_part( state, std::to_string( level ) );
                    hash_part( state, description );
                }
                hash_part( state, "practice_descriptions" );
                for( const auto &[level, description] : v.practice_descriptions ) {
                    hash_part( state, std::to_string( level ) );
                    hash_part( state, description );
                }
                for( const auto &id : v.requires_all_traits ) {
                    hash_part( state, "all" );
                    hash_part( state, id );
                }
                for( const auto &id : v.requires_any_traits ) {
                    hash_part( state, "any" );
                    hash_part( state, id );
                }
            }
            for( const vitamin_registration &entry : pimpl_->vitamins ) {
                hash_part( state, "vitamin" );
                hash_part( state, operation_name( entry.operation ) );
                const auto &v = *entry.definition;
                hash_part( state, v.id );
                hash_part( state, v.name );
                hash_part( state, v.type );
                hash_part( state, v.deficiency );
                hash_part( state, v.excess );
                hash_part( state, std::to_string( v.minimum ) );
                hash_part( state, std::to_string( v.maximum ) );
                hash_part( state, std::to_string( v.rate_turns ) );
                hash_part( state, v.weight_micrograms ? std::to_string( *v.weight_micrograms ) : "no_weight" );
                for( const auto &[start, end] : v.disease ) {
                    hash_part( state, std::to_string( start ) );
                    hash_part( state, std::to_string( end ) );
                }
                for( const auto &[start, end] : v.disease_excess ) {
                    hash_part( state, std::to_string( start ) );
                    hash_part( state, std::to_string( end ) );
                }
                for( const auto &[id, rate] : v.decays_into ) {
                    hash_part( state, id );
                    hash_part( state, std::to_string( rate ) );
                }
                for( const auto &id : v.flags ) {
                    hash_part( state, id );
                }
            }
            break;
        case items_content_fingerprint_phase::damage_types:
            for( const damage_type_registration &entry : pimpl_->damage_types ) {
                hash_part( state, "damage_type" );
                hash_part( state, operation_name( entry.operation ) );
                const auto &v = *entry.definition;
                hash_part( state, v.id );
                hash_part( state, v.name );
                hash_part( state, v.skill );
                hash_part( state, v.magic_color );
                hash_part( state, v.derived_from );
                hash_part( state, v.on_hit_handler );
                hash_part( state, v.on_damage_handler );
                hash_part( state, std::to_string( v.derived_factor ) );
                hash_part( state, std::to_string( v.bash_conversion_factor ) );
                hash_part( state, std::to_string( v.melee_crit_dmg_mult ) );
                hash_part( state, std::to_string( v.melee_crit_dmg_mult_per_skill ) );
                hash_part( state, std::to_string( v.melee_crit_armor_mult ) );
                hash_part( state, std::to_string( v.melee_crit_armor_penetration ) );
                hash_part( state, v.melee_only ? "melee" : "ranged" );
                hash_part( state, v.physical ? "physical" : "nonphysical" );
                hash_part( state, v.monster_difficulty ? "monster_difficulty" : "ordinary" );
                hash_part( state, v.no_resist ? "no_resist" : "resisted" );
                hash_part( state, v.edged ? "edged" : "blunt" );
                hash_part( state, v.environmental ? "environmental" : "direct" );
                hash_part( state, v.material_required ? "material_required" : "material_optional" );
                for( const auto &id : v.character_immune_flags ) {
                    hash_part( state, "character" );
                    hash_part( state, id );
                }
                for( const auto &id : v.monster_immune_flags ) {
                    hash_part( state, "monster" );
                    hash_part( state, id );
                }
            }
            break;
        case items_content_fingerprint_phase::materials:
            for( const material_registration &entry : pimpl_->materials ) {
                hash_part( state, "material" );
                hash_part( state, operation_name( entry.operation ) );
                const auto &v = *entry.definition;
                hash_part( state, v.id );
                hash_part( state, v.copy_from );
                hash_part( state, v.name );
                hash_part( state, v.salvaged_into );
                for( const std::string &rep : v.repaired_with ) {
                    hash_part( state, rep );
                }
                hash_part( state, v.repaired_with_name );
                hash_part( state, v.bash_damage_verb );
                hash_part( state, v.cut_damage_verb );
                hash_part( state, v.chip_resistance ? std::to_string( *v.chip_resistance ) : "default" );
                hash_part( state, v.breathability ? std::to_string( *v.breathability ) : "default" );
                hash_part( state, v.repair_difficulty ? std::to_string( *v.repair_difficulty ) : "default" );
                hash_part( state, v.wind_resistance ? std::to_string( *v.wind_resistance ) : "no_wind" );
                hash_part( state, v.density ? std::to_string( *v.density ) : "default" );
                hash_part( state, v.sheet_thickness ? std::to_string( *v.sheet_thickness ) : "default" );
                hash_part( state, v.specific_heat_liquid ? std::to_string( *v.specific_heat_liquid ) : "default" );
                hash_part( state, v.specific_heat_solid ? std::to_string( *v.specific_heat_solid ) : "default" );
                hash_part( state, v.latent_heat ? std::to_string( *v.latent_heat ) : "default" );
                hash_part( state, v.freezing_point ? std::to_string( *v.freezing_point ) : "default" );
                hash_part( state, !v.rotting ? "default" : *v.rotting ? "rotting" : "stable" );
                hash_part( state, !v.soft ? "default" : *v.soft ? "soft" : "hard" );
                hash_part( state, !v.uncomfortable ? "default" : *v.uncomfortable ? "uncomfortable" :
                           "comfortable" );
                hash_part( state, !v.conductive ? "default" : *v.conductive ? "conductive" : "insulating" );
                for( const authored_text &id : v.damage_adjectives ) {
                    hash_part( state, id );
                }
                for( const auto &[id, amount] : v.resistances ) {
                    hash_part( state, id );
                    hash_part( state, std::to_string( amount ) );
                }
                for( const auto &[id, amount] : v.vitamins ) {
                    hash_part( state, id );
                    hash_part( state, std::to_string( amount ) );
                }
                for( const auto &burn : v.burn_data ) {
                    hash_part( state, burn.immune ? "immune" : "burnable" );
                    hash_part( state, std::to_string( burn.volume_ml_per_turn ) );
                    hash_part( state, std::to_string( burn.fuel ) );
                    hash_part( state, std::to_string( burn.smoke ) );
                    hash_part( state, std::to_string( burn.burn ) );
                }
                for( const auto &[id, amount] : v.burn_products ) {
                    hash_part( state, id );
                    hash_part( state, std::to_string( amount ) );
                }
                hash_part( state, v.has_fuel ? "fuel" : "no_fuel" );
                hash_part( state, std::to_string( v.fuel_energy_kilojoules ) );
                hash_part( state, v.fuel_pump_terrain );
                hash_part( state, v.perpetual_fuel ? "perpetual" : "consumed" );
                hash_part( state, std::to_string( v.explosion_chance_hot ) );
                hash_part( state, std::to_string( v.explosion_chance_cold ) );
                hash_part( state, std::to_string( v.explosion_factor ) );
                hash_part( state, v.fiery_explosion ? "fiery" : "ordinary" );
                hash_part( state, std::to_string( v.fuel_size_factor ) );
            }
            break;
        case items_content_fingerprint_phase::catalogs:
            for( const auto &entry : pimpl_->proficiency_categories ) {
                hash_part( state, "proficiency_category" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, entry.definition->name );
                hash_part( state, entry.definition->description );
            }
            for( const auto &entry : pimpl_->proficiencies ) {
                const auto &v = *entry.definition;
                hash_part( state, "proficiency" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.name );
                hash_part( state, v.description );
                hash_part( state, v.category );
                hash_part( state, std::to_string( v.time_to_learn_turns ) );
                hash_part( state, std::to_string( v.time_multiplier ) );
                hash_part( state, std::to_string( v.skill_penalty ) );
                hash_part( state, std::to_string( v.weakpoint_bonus ) );
                hash_part( state, std::to_string( v.weakpoint_penalty ) );
                hash_part( state, v.can_learn ? "learnable" : "fixed" );
                hash_part( state, v.ignore_focus ? "ignore_focus" : "use_focus" );
                hash_part( state, v.teachable ? "teachable" : "not_teachable" );
                for( const auto &id : v.required ) {
                    hash_part( state, id );
                }
                for( const auto &bonus : v.bonuses ) {
                    hash_part( state, bonus.category );
                    hash_part( state, bonus.attribute );
                    hash_part( state, std::to_string( bonus.value ) );
                }
            }
            for( const auto &entry : pimpl_->weapon_categories ) {
                hash_part( state, "weapon_category" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, entry.definition->name );
                for( const auto &id : entry.definition->proficiencies ) {
                    hash_part( state, id );
                }
            }
            for( const auto &entry : pimpl_->item_categories ) {
                const auto &v = *entry.definition;
                hash_part( state, "item_category" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.header );
                hash_part( state, v.noun );
                hash_part( state, std::to_string( v.sort_rank ) );
                hash_part( state, std::to_string( v.spawn_rate ) );
                hash_part( state, v.zone );
                for( const auto &p : v.priority_zones ) {
                    hash_part( state, p.zone );
                    hash_part( state, p.filthy ? "filthy" : "flagged" );
                    for( const auto &id : p.flags ) {
                        hash_part( state, id );
                    }
                }
            }
            for( const auto &entry : pimpl_->crafting_categories ) {
                const auto &v = *entry.definition;
                hash_part( state, "recipe_category" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.hidden ? "hidden" : "visible" );
                hash_part( state, v.practice ? "practice" : "ordinary" );
                hash_part( state, v.building ? "building" : "not_building" );
                hash_part( state, v.wildcard ? "wildcard" : "concrete" );
                for( const auto &id : v.subcategories ) {
                    hash_part( state, id );
                }
            }
            for( const auto &entry : pimpl_->ammunition_types ) {
                hash_part( state, "ammunition_type" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                hash_part( state, entry.definition->name );
                hash_part( state, entry.definition->default_item );
            }
            break;
        case items_content_fingerprint_phase::ammunition_effects:
            for( const auto &entry : pimpl_->ammo_effects ) {
                const auto &v = *entry.definition;
                hash_part( state, "ammo_effect" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, std::to_string( v.trigger_chance ) );
                const auto field = [&state]( const auto & f ) {
                    hash_part( state, f.field );
                    hash_part( state, std::to_string( f.intensity_min ) );
                    hash_part( state, std::to_string( f.intensity_max ) );
                    hash_part( state, std::to_string( f.radius ) );
                    hash_part( state, std::to_string( f.height ) );
                    hash_part( state, std::to_string( f.chance ) );
                    hash_part( state, std::to_string( f.footprint ) );
                    hash_part( state, f.passable_only ? "passable" : "any_tile" );
                };
                for( const auto &f : v.field_bursts ) {
                    hash_part( state, "field_burst" );
                    field( f );
                }
                for( const auto &f : v.trails ) {
                    hash_part( state, "trail" );
                    field( f );
                }
                const auto effect = [&state]( const auto & e ) {
                    hash_part( state, e.effect );
                    hash_part( state, std::to_string( e.duration_turns ) );
                    hash_part( state, std::to_string( e.intensity_min ) );
                    hash_part( state, std::to_string( e.intensity_max ) );
                    hash_part( state, std::to_string( e.chance ) );
                    hash_part( state, std::to_string( e.radius ) );
                    hash_part( state, std::to_string( e.hits_min ) );
                    hash_part( state, std::to_string( e.hits_max ) );
                    hash_part( state, e.touch_skin ? "touch_skin" : "through_armor" );
                    hash_part( state, e.all_body_parts ? "all_body_parts" : "random_parts" );
                };
                for( const auto &e : v.on_hit_effects ) {
                    hash_part( state, "on_hit" );
                    effect( e );
                }
                for( const auto &e : v.area_effects ) {
                    hash_part( state, "area_effect" );
                    effect( e );
                }
                hash_part( state, v.has_explosion ? "explosion" : "no_explosion" );
                hash_part( state, std::to_string( v.explosion_power ) );
                hash_part( state, std::to_string( v.explosion_distance_factor ) );
                hash_part( state, std::to_string( v.explosion_max_noise ) );
                hash_part( state, v.explosion_fire ? "fire" : "no_fire" );
                hash_part( state, v.explosion_light );
                hash_part( state, v.has_shrapnel ? "shrapnel" : "no_shrapnel" );
                hash_part( state, std::to_string( v.casing_mass ) );
                hash_part( state, std::to_string( v.fragment_mass ) );
                hash_part( state, std::to_string( v.fragment_recovery ) );
                hash_part( state, v.fragment_drop );
                hash_part( state, v.flashbang ? "flashbang" : "no_flashbang" );
                hash_part( state, v.emp ? "emp" : "no_emp" );
                hash_part( state, v.foamcrete ? "foamcrete" : "no_foamcrete" );
                hash_part( state, v.cast_spells_on_miss ? "spells_always" : "spells_on_damage" );
                for( const auto &s : v.spells ) {
                    hash_part( state, s.spell );
                    hash_part( state, std::to_string( s.level ) );
                    hash_part( state, s.self ? "self" : "impact" );
                }
                hash_part( state, v.impact_handler );
            }
            break;
        case items_content_fingerprint_phase::metadata:
            for( const auto &entry : pimpl_->scent_types ) {
                hash_part( state, "scent_type" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, entry.definition->id );
                for( const auto &id : entry.definition->receptive_species ) {
                    hash_part( state, id );
                }
            }
            break;
        case items_content_fingerprint_phase::item_groups: {
            const auto hash_entries = [&state]( const auto & self,
            const std::vector<item_group_entry_definition_data> &entries ) -> void {
for( const auto &e : entries )
            {
                if( e.event != holiday::none ) {
                        hash_part( state, "event" );
                        hash_part( state, io::enum_to_string( e.event ) );
                    }
                    if( e.subgroup ) {
                        hash_part( state, *e.subgroup == Item_group::G_COLLECTION ? "collection" : "distribution" );
                        hash_part( state, std::to_string( e.probability ) );
                        hash_part( state, std::to_string( e.children.size() ) );
                        self( self, e.children );
                        continue;
                    }
                    hash_part( state, e.group ? "group" : "item" );
                    hash_part( state, e.id );
                    hash_part( state, std::to_string( e.probability ) );
                    hash_part( state, e.variant );
                    if( e.variant_specified && e.variant.empty() ) {
                        hash_part( state, "explicit_empty_variant" );
                    }
                    if( e.count_specified && e.count_min == 1 && e.count_max == 1 ) {
                        hash_part( state, "explicit_single_count" );
                    }
                    hash_part( state, std::to_string( e.count_min ) );
                    hash_part( state, std::to_string( e.count_max ) );
                    hash_part( state, std::to_string( e.charges_min ) );
                    hash_part( state, std::to_string( e.charges_max ) );
                    if( e.charges_specified && e.charges_min == -1 && e.charges_max == -1 ) {
                        hash_part( state, "explicit_default_charges" );
                    }
                    if( e.wrapper_variant ) {
                        hash_part( state, "wrapper_variant" );
                        hash_part( state, *e.wrapper_variant );
                    }
                    if( e.sealed ) {
                        hash_part( state, *e.sealed ? "sealed" : "unsealed" );
                    }
                    if( e.active ) {
                        hash_part( state, *e.active ? "active" : "inactive" );
                    }
                    hash_part( state, e.container ? ( e.container->group ? "container_group" :
                                                      "container" ) : "default_container" );
                    hash_part( state, e.container ? e.container->id : "" );
                    if( e.ammo ) {
                        hash_part( state, e.ammo->group ? "ammo_group" : "ammo_item" );
                        hash_part( state, e.ammo->id );
                    }
                    if( e.artifact ) {
                        hash_part( state, "artifact" );
                        hash_part( state, e.artifact->id.str() );
                        hash_part( state, std::to_string( e.artifact->rules.power_level ) );
                        hash_part( state, std::to_string( e.artifact->rules.max_attributes ) );
                        hash_part( state, std::to_string( e.artifact->rules.max_negative_power ) );
                        hash_part( state, e.artifact->rules.resonant ? "resonant" : "ordinary" );
                    }
                    for( const std::string &flag : e.flags ) {
                        hash_part( state, "flag" );
                        hash_part( state, flag );
                    }
                    for( const std::string &component : e.components ) {
                        hash_part( state, "component" );
                        hash_part( state, component );
                    }
                    if( e.variables ) {
                        hash_part( state, "variables" );
                        hash_part( state, std::to_string( e.variables->size() ) );
                        for( const auto &[key, value] : *e.variables ) {
                            std::ostringstream encoded;
                            JsonOut out( encoded, false );
                            value.serialize( out );
                            hash_part( state, key );
                            hash_part( state, encoded.str() );
                        }
                    }
                    hash_part( state, e.wrapper ? "wrapper" : "no_wrapper" );
                    hash_part( state, e.wrapper.value_or( "" ) );
                    if( e.damage ) {
                        hash_part( state, "damage" );
                        hash_part( state, std::to_string( e.damage->first ) );
                        hash_part( state, std::to_string( e.damage->second ) );
                    }
                    if( e.dirt ) {
                        hash_part( state, "dirt" );
                        hash_part( state, std::to_string( e.dirt->first ) );
                        hash_part( state, std::to_string( e.dirt->second ) );
                    }
                    if( !e.contents.empty() ) {
                        hash_part( state, "contents" );
                        hash_part( state, std::to_string( e.contents.size() ) );
                        for( const auto &child : e.contents ) {
                            hash_part( state, child.group ? "group" : "item" );
                            hash_part( state, child.id );
                        }
                    }
                }
            };
            for( const auto &entry : pimpl_->item_groups ) {
                const auto &v = *entry.definition;
                hash_part( state, "item_group" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.kind );
                hash_part( state, std::to_string( v.with_ammo ) );
                hash_part( state, std::to_string( v.with_magazine ) );
                if( v.container ) {
                    hash_part( state, "container" );
                    hash_part( state, *v.container );
                    if( v.container_variant ) {
                        hash_part( state, "container_variant" );
                        hash_part( state, *v.container_variant );
                    }
                    hash_part( state, io::enum_to_string( v.overflow ) );
                }
                if( !v.sealed ) {
                    hash_part( state, "unsealed" );
                }
                hash_entries( hash_entries, v.entries );
            }
            break;
        }
        case items_content_fingerprint_phase::requirements:
            for( const auto &entry : pimpl_->requirements ) {
                const auto &v = *entry.definition;
                hash_part( state, "requirement" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.name );
                hash_part( state, v.merge ? "merge" : "whole" );
                const auto hash_groups = [&]( const requirement_definition_data & source ) {
                    for( const auto &g : source.components ) {
                        hash_part( state, "components" );
                        for( const auto &e : g ) {
                            hash_part( state, e.id );
                            hash_part( state, std::to_string( e.count ) );
                            hash_part( state, e.requirement ? "requirement" : "item" );
                        }
                    }
                    for( const auto &g : source.tools ) {
                        hash_part( state, "tools" );
                        for( const auto &e : g ) {
                            hash_part( state, e.id );
                            hash_part( state, std::to_string( e.count ) );
                            hash_part( state, e.requirement ? "requirement" : "item" );
                        }
                    }
                    for( const auto &g : source.qualities ) {
                        hash_part( state, "qualities" );
                        for( const auto &e : g ) {
                            hash_part( state, e.id );
                            hash_part( state, std::to_string( e.level ) );
                            hash_part( state, std::to_string( e.count ) );
                        }
                    }
                };
                hash_groups( v );
                if( v.alternatives ) {
                    hash_part( state, "alternatives" );
                    hash_groups( *v.alternatives );
                }
            }
            break;
        case items_content_fingerprint_phase::recipe_groups:
            for( const auto &entry : pimpl_->recipe_groups ) {
                const auto &v = *entry.definition;
                hash_part( state, "recipe_group" );
                hash_part( state, operation_name( entry.operation ) );
                hash_part( state, v.id );
                hash_part( state, v.building_type );
                for( const auto &r : v.recipes ) {
                    hash_part( state, r.id );
                    hash_part( state, r.description );
                    for( const auto &t : r.terrains ) {
                        hash_part( state, t.overmap_terrain );
                        hash_part( state, t.match_type );
                        for( const auto &[p, values] : t.parameters ) {
                            hash_part( state, p );
                            for( const auto &value : values ) {
                                hash_part( state, value );
                            }
                        }
                    }
                }
            }
            break;
        default:
            break;
    }
}

void items_content_transaction::append_fingerprint( const items_content_fingerprint_phase phase,
        std::uint64_t &state ) const
{
    switch( phase ) {
        case items_content_fingerprint_phase::foundations:
        case items_content_fingerprint_phase::damage_types:
        case items_content_fingerprint_phase::materials:
        case items_content_fingerprint_phase::catalogs:
        case items_content_fingerprint_phase::ammunition_effects:
        case items_content_fingerprint_phase::metadata:
        case items_content_fingerprint_phase::item_groups:
        case items_content_fingerprint_phase::requirements:
        case items_content_fingerprint_phase::recipe_groups:
            pimpl_->append_fingerprint_catalogs( phase, state );
            break;
        case items_content_fingerprint_phase::definitions:
            pimpl_->append_fingerprint_definitions( state );
            break;
        case items_content_fingerprint_phase::recipes:
            pimpl_->append_fingerprint_recipes( state );
            break;
    }
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_items.h"

namespace cata::lua_platform
{

void items_content_transaction::append_fingerprint( items_content_fingerprint_phase,
        std::uint64_t & ) const {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

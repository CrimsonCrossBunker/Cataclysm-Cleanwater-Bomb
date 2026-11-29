
#include <cata_lazy.h>
#include <crafting_enums.h>
#include <global_vars.h>
#include <item_components.h>
#include <item_contents.h>
#include <item_location.h>
#include <item_pocket.h>
#include <item_uid.h>
#include <math_parser_diag_value.h>
#include <safe_reference.h>
#include <type_id.h>
#include <visitable.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "avatar.h"
#include "bionics.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "craft_command.h"
#include "creature.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enum_bitset.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h"
#include "game_constants.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "mill.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_tname.h"
#include "item_transformation.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "weighted_list.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"


static const fault_id fault_emp_reboot( "fault_emp_reboot" );
static const itype_id itype_blood( "blood" );
static const skill_id skill_weapon( "weapon" );
static const std::string flag_BLACKPOWDER_FOULING_DAMAGE( "BLACKPOWDER_FOULING_DAMAGE" );

bool ccb::domains::items::process_internal( item &item_self,  map &here, Character *carrier, const tripoint_bub_ms &pos,
                             float insulation, const temperature_flag flag, float spoil_modifier, bool watertight_container )
{
    if( item_self.ethereal ) {
        diag_value const &eth = item_self.get_value( "ethereal" );
        if( eth.is_empty() ) {
            return true;
        }
        double const set = eth.dbl() - 1;
        item_self.set_var( "ethereal", set );
        const bool processed = set <= 0;
        if( processed && carrier != nullptr ) {
            carrier->add_msg_if_player( _( "Your %s disappears!" ), item_self.tname() );
        }
        return processed;
    }

    // How this works: it checks what kind of processing has to be done
    // (e.g. for food, for drying towels, lit cigars), and if that matches,
    // call the processing function. If that function returns true, the item
    // has been destroyed by the processing, so no further processing has to be
    // done.
    // Otherwise processing continues. This allows items that are processed as
    // food and as litcig and as ...

    if( item_self.wetness > 0 ) {
        item_self.wetness -= 1;
    }

    if( ccb::domains::items::has_link_data( item_self ) ) {
        ccb::domains::items::process_link( item_self,  here, carrier, pos );
    }

    // Remaining stuff is only done for active items.
    if( item_self.active ) {

        if( item_self.wetness && item_self.has_flag( flag_WATER_BREAK ) ) {
            item_self.deactivate();
            ccb::domains::items::set_random_fault_of_type( item_self,  "wet", true );
            if( item_self.has_flag( flag_ELECTRONIC ) ) {
                ccb::domains::items::set_random_fault_of_type( item_self,  "shorted", true );
            }
        }

        if( !item_self.is_food() && item_self.item_counter > 0 ) {
            item_self.item_counter--;
        }

        if( calendar::turn >= item_self.countdown_point ) {
            item_self.active = false;
            if( item_self.type->countdown_action ) {
                item_self.type->countdown_action.call( carrier, item_self, pos );
            }
            item_self.countdown_point = calendar::turn_max;
            if( item_self.type->transform_into ) {
                item_self.type->transform_into.value().transform( carrier, item_self, true );

                item_self.active = ccb::domains::items::needs_processing( item_self );
            } else {
                return true;
            }
            // Result may not fit current pocket; queue overflow to spill
            // into a fitting ancestor pocket or onto the ground.
            if( carrier ) {
                carrier->invalidate_inventory_validity_cache();
            }
        }

        for( const emit_id &e : item_self.type->emits ) {
            here.emit_field( pos, e );
        }

        if( item_self.tags_state().requires_tags_processing ) {
            // `mark` becomes true if any of the flags that require processing are present
            bool mark = false;
            const auto mark_flag = [&mark]() {
                mark = true;
                return true;
            };

            if( item_self.has_flag( flag_FAKE_SMOKE ) && mark_flag() && ccb::domains::items::process_fake_smoke( item_self,  here, carrier, pos ) ) {
                return true;
            }
            if( item_self.has_flag( flag_FAKE_MILL ) && mark_flag() && ccb::domains::items::process_fake_mill( item_self,  here, carrier, pos ) ) {
                return true;
            }
            if( item_self.is_corpse() && mark_flag() && ccb::domains::items::process_corpse( item_self,  here, carrier, pos ) ) {
                return true;
            }
            if( item_self.has_flag( flag_WET ) && mark_flag() && ccb::domains::items::process_wet( item_self,  carrier, pos ) ) {
                // Drying items are never destroyed, but we want to exit so they don't get processed as tools.
                return false;
            }
            if( item_self.has_flag( flag_LITCIG ) && mark_flag() && ccb::domains::items::process_litcig( item_self,  here, carrier, pos ) ) {
                return true;
            }
            if( ( item_self.has_flag( flag_WATER_EXTINGUISH ) || item_self.has_flag( flag_WIND_EXTINGUISH ) ) &&
                mark_flag() && ccb::domains::items::process_extinguish( item_self,  here, carrier, pos ) ) {
                return false;
            }
            if( item_self.has_flag( flag_CABLE_SPOOL ) && mark_flag() ) {
                // DO NOT process this as a tool! It really isn't!
                // Cables have been reworked and shouldn't be active items anymore.
                item_self.active = false;
                return false;
            }
            if( item_self.has_flag( flag_IS_UPS ) && mark_flag() ) {
                // DO NOT process this as a tool! It really isn't!
                return ccb::domains::items::process_linked_item( item_self,  carrier, pos, link_state::ups );
            }
            if( ( item_self.has_flag( flag_SOLARPACK ) || item_self.has_flag( flag_SOLARPACK_ON ) ) && mark_flag() ) {
                // DO NOT process this as a tool! It really isn't!
                return ccb::domains::items::process_linked_item( item_self,  carrier, pos, link_state::solarpack );
            }

            if( !mark ) {
                // no flag checks above were successful and no additional processing logic
                // that could've changed flags was executed
                item_self.tags_state().requires_tags_processing = false;
            }
        }

        if( item_self.is_tool() ) {
            return ccb::domains::items::process_tool( item_self,  carrier, pos );
        }
        // All foods that go bad have temperature
        if( ccb::domains::items::has_temperature( item_self ) &&
            ccb::domains::items::process_temperature_rot( item_self,  insulation, pos, here, carrier, flag, spoil_modifier,
                                     watertight_container ) ) {
            if( item_self.is_comestible() ) {
                ccb::domains::maps::rotten_item_spawn( here,  item_self, pos );
            }
            if( item_self.is_corpse() ) {
                ccb::domains::maps::handle_decayed_corpse( here,  item_self, here.get_abs( pos ) );
            }
            return true;
        }
    } else {
        // guns are never active so we only need to tick this on inactive items. For performance reasons.
        if( ccb::domains::items::has_fault_flag( item_self,  flag_BLACKPOWDER_FOULING_DAMAGE ) ) {
            return ccb::domains::items::process_blackpowder_fouling( item_self,  carrier );
        }
        if( item_self.get_var( "gun_heat", 0 ) > 0 ) {
            return ccb::domains::items::process_gun_cooling( item_self,  carrier );
        }
        if( ccb::domains::items::has_fault( item_self,  fault_emp_reboot ) ) {
            if( one_in( 60 ) ) {
                if( !one_in( 20 ) ) {
                    ccb::domains::items::remove_fault( item_self,  fault_emp_reboot );
                    if( carrier ) {
                        carrier->add_msg_if_player( m_good, _( "Your %s reboots successfully." ), item_self.tname() );
                    }
                } else {
                    ccb::domains::items::remove_fault( item_self,  fault_emp_reboot );
                    ccb::domains::items::set_random_fault_of_type( item_self,  "shorted", true );
                    if( carrier ) {
                        carrier->add_msg_if_player( m_bad, _( "Your %s fails to reboot properly." ), item_self.tname() );
                    }
                }
            }
            return false;
        }
    }
    return false;
}

void ccb::domains::items::mod_charges( item &item_self,  int mod )
{
    if( ccb::domains::items::has_infinite_charges( item_self ) ) {
        return;
    }

    if( !item_self.count_by_charges() ) {
        debugmsg( "Tried to remove %s by charges, but item is not counted by charges.", item_self.tname() );
    } else if( mod < 0 && item_self.charges + mod < 0 ) {
        debugmsg( "Tried to remove charges that do not exist, removing maximum available charges instead." );
        item_self.charges = 0;
    } else if( mod > 0 && item_self.charges >= item::INFINITE_CHARGES - mod ) {
        item_self.charges = item::INFINITE_CHARGES - 1; // Highly unlikely, but finite charges should not become infinite.
    } else {
        item_self.charges += mod;
    }
}

void ccb::domains::items::preserve_location( item &item_self,  const tripoint_abs_ms &location )
{
    if( item_self.has_flag( flag_PRESERVE_SPAWN_LOC ) && !item_self.has_var( "spawn_location" ) ) {
        // TODO migrate from old reveal_map_center, can be removed somewhere in the future
        if( item_self.has_var( "reveal_map_center" ) ) {
            item_self.set_var( "spawn_location", item_self.get_var( "reveal_map_center", tripoint_abs_ms::invalid ) );
            ccb::domains::items::remove_var( item_self,  "reveal_map_center" );
        } else {
            item_self.set_var( "spawn_location", location );
        }
    }
    for( item *subitem : ccb::domains::items::all_items_ptr( item_self ) ) {
        ccb::domains::items::preserve_location( *(subitem),  location );
    }
}

bool item::is_seed() const
{
    return !!type->seed;
}

std::string ccb::domains::items::get_plant_name( const item &item_self )
{
    if( !item_self.type->seed ) {
        return std::string{};
    }
    return item_self.type->seed->plant_name.translated();
}

bool ccb::domains::items::is_dangerous( const item &item_self )
{
    if( item_self.has_flag( flag_DANGEROUS ) ) {
        return true;
    }

    // Note: Item should be dangerous regardless of what type of a container is it
    // Visitable interface would skip some options
    for( const item *it : item_self.get_contents().all_items_top() ) {
        if( ccb::domains::items::is_dangerous( *(it) ) ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::items::is_tainted( const item &item_self )
{
    return item_self.runtime_state().corpse_ptr() && item_self.runtime_state().corpse_ptr()->has_flag( mon_flag_POISON );
}

std::string item::type_name( unsigned int quantity, bool use_variant, bool use_cond_name,
                             bool use_corpse ) const
{
    const auto iter = tags_state_.item_vars.find( "name" );
    std::string ret_name;
    if( typeId() == itype_blood ) {
        if( runtime_state_.corpse_ptr() == nullptr || runtime_state_.corpse_ptr()->id.is_null() ) {
            return npgettext( "item name", "human blood", "human blood", quantity );
        } else {
            return string_format( npgettext( "item name", "%s blood",
                                             "%s blood",  quantity ),
                                  runtime_state_.corpse_ptr()->nname() );
        }
    } else if( iter != tags_state_.item_vars.end() ) {
        return iter->second.str();
    } else if( use_variant && ccb::domains::items::has_itype_variant( *this ) ) {
        ret_name = ccb::domains::items::itype_variant( *this ).alt_name.translated( quantity );
    } else {
        ret_name = type->nname( quantity );
    }

    // Apply conditional names, in order.
    std::vector<conditional_name> const &cond_names =
        use_cond_name ? type->conditional_names : std::vector<conditional_name> {};
    for( const conditional_name &cname : cond_names ) {
        // Lambda for searching for a item ID among all components.
        std::function<bool( const item_components & )> component_id_equals =
        [&]( const item_components & components ) {
            for( const item_components::type_vector_pair &tvp : components ) {
                for( const item &component : tvp.second ) {
                    if( component.typeId().str() == cname.condition ) {
                        return true;
                    }
                }
            }
            return false;
        };
        // Lambda for recursively searching for a item ID substring among all components.
        std::function<bool ( const item_components & )> component_id_contains =
        [&]( const item_components & components ) {
            for( const item_components::type_vector_pair &tvp : components ) {
                for( const item &component : tvp.second ) {
                    if( component.typeId().str().find( cname.condition ) != std::string::npos ||
                        component_id_contains( component.components ) ) {
                        return true;
                    }
                }
            }
            return false;
        };
        switch( cname.type ) {
            case condition_type::FLAG:
                if( has_flag( flag_id( cname.condition ) ) ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::VITAMIN:
                if( ccb::domains::items::has_vitamin( *this,  vitamin_id( cname.condition ) ) ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::COMPONENT_ID:
                if( component_id_equals( components ) ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::COMPONENT_ID_SUBSTRING:
                if( component_id_contains( components ) ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::VAR:
                if( has_var( cname.condition ) && get_var( cname.condition ) == cname.value ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::SNIPPET_ID:
                if( has_var( cname.condition + "_snippet_id" ) &&
                    get_var( cname.condition + "_snippet_id" ) == cname.value ) {
                    ret_name = string_format( cname.name.translated( quantity ), ret_name );
                }
                break;
            case condition_type::num_condition_types:
                break;
        }
    }

    // Identify who this corpse belonged to, if applicable.
    if( runtime_state_.corpse_ptr() != nullptr && use_corpse && has_flag( flag_CORPSE ) ) {
        if( runtime_state_.corpse_name_ref().empty() ) {
            //~ %1$s: name of corpse with modifiers;  %2$s: species name
            ret_name = string_format( pgettext( "corpse ownership qualifier", "%1$s of a %2$s" ),
                                      ret_name, runtime_state_.corpse_ptr()->nname() );
        } else {
            //~ %1$s: name of corpse with modifiers;  %2$s: proper name;  %3$s: species name
            ret_name = string_format( pgettext( "corpse ownership qualifier", "%1$s of %2$s, %3$s" ),
                                      ret_name, runtime_state_.corpse_name_ref(), runtime_state_.corpse_ptr()->nname() );
        }
    }

    return ret_name;
}

const mtype *ccb::domains::items::get_corpse_mon( const item &item_self )
{
    return item_self.runtime_state().corpse_ptr();
}

std::string ccb::domains::items::get_corpse_name( const item &item_self )
{
    return item_self.runtime_state().corpse_name_ref();
}

std::string item::nname( const itype_id &id, unsigned int quantity )
{
    const itype *t = find_type( id );
    return t->nname( quantity );
}

std::string item::tname( const itype_id &id, unsigned int quantity,
                         const tname::segment_bitset &segments )
{
    item item_temp( id );
    return item_temp.tname( quantity, segments );
}

bool item::count_by_charges( const itype_id &id )
{
    const itype *t = find_type( id );
    return t->count_by_charges();
}

bool item::type_is_defined( const itype_id &id )
{
    return item_controller->has_template( id );
}

const itype *item::find_type( const itype_id &type )
{
    return item_controller->find_template( type );
}

std::optional<ammotype> ccb::domains::items::ammotype_of(  const itype_id &id )
{
    if( id.is_null() ) {
        return std::nullopt;
    }
    const itype *t = item::find_type( id );
    if( t == nullptr || !t->ammo ) {
        return std::nullopt;
    }
    return t->ammo->type;
}

bool ccb::domains::items::has_label( const item &item_self )
{
    return item_self.has_var( "item_label" );
}

std::string ccb::domains::items::label( const item &item_self,  unsigned int quantity, bool use_variant,
                         bool use_cond_name, bool use_corpse )
{
    if( ccb::domains::items::has_label( item_self ) ) {
        return item_self.get_var( "item_label" );
    }

    return item_self.type_name( quantity, use_variant, use_cond_name, use_corpse );
}

bool ccb::domains::items::has_infinite_charges( const item &item_self )
{
    return item_self.charges == item::INFINITE_CHARGES;
}

skill_id ccb::domains::items::contextualize_skill( const item &item_self,  const skill_id &id )
{
    if( id->is_contextual_skill() ) {
        if( id == skill_weapon ) {
            if( item_self.is_gun() ) {
                return ccb::domains::items::gun_skill( item_self );
            } else if( item_self.is_melee() ) {
                return ccb::domains::items::melee_skill( item_self );
            }
        }
    }

    return id;
}

bool ccb::domains::items::on_drop( item &item_self,  const tripoint_bub_ms &pos )
{
    return ccb::domains::items::on_drop( item_self,  pos, get_map() );
}

bool ccb::domains::items::on_drop( item &item_self,  const tripoint_bub_ms &pos, map &m, Character *dropper )
{
    Character &player_character = dropper ? *dropper : get_avatar();

    // dropping liquids, even currently frozen ones, on the ground makes them
    // dirty
    if( item_self.made_of_from_type( phase_id::LIQUID ) && !m.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) &&
        !item_self.has_own_flag( flag_DIRTY ) ) {
        item_self.set_flag( flag_DIRTY );
    }

    return item_self.type->drop_action && item_self.type->drop_action.call( &player_character, item_self, &m, pos );
}

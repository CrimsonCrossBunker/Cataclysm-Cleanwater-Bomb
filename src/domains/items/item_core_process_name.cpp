
#include "domains/systems/cata_lazy.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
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

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"


static const fault_id fault_emp_reboot( "fault_emp_reboot" );
static const itype_id itype_blood( "blood" );
static const skill_id skill_weapon( "weapon" );
static const std::string flag_BLACKPOWDER_FOULING_DAMAGE( "BLACKPOWDER_FOULING_DAMAGE" );

namespace
{

bool process_active_countdown( item &item_self, map &here, Character *carrier,
                              const tripoint_bub_ms &pos )
{
    item_self.active = false;
    if( item_self.type->countdown_action ) {
        item_self.type->countdown_action.call( carrier, item_self, &here, pos );
    }
    item_self.countdown_point = calendar::turn_max;
    if( item_self.type->transform_into ) {
        item_self.type->transform_into.value().transform( carrier, item_self, true );
        item_self.active = ccb::domains::items::needs_processing( item_self );
    } else {
        return true;
    }
    if( carrier ) {
        carrier->invalidate_inventory_validity_cache();
    }
    return false;
}

std::optional<bool> process_active_item_tags( item &item_self, map &here, Character *carrier,
        const tripoint_bub_ms &pos )
{
    bool mark = false;
    const auto mark_flag = [&mark]() {
        mark = true;
        return true;
    };

    if( item_self.has_flag( flag_FAKE_SMOKE ) && mark_flag() &&
        ccb::domains::items::process_fake_smoke( item_self, here, carrier, pos ) ) {
        return true;
    }
    if( item_self.has_flag( flag_FAKE_MILL ) && mark_flag() &&
        ccb::domains::items::process_fake_mill( item_self, here, carrier, pos ) ) {
        return true;
    }
    if( item_self.is_corpse() && mark_flag() &&
        ccb::domains::items::process_corpse( item_self, here, carrier, pos ) ) {
        return true;
    }
    if( item_self.has_flag( flag_WET ) && mark_flag() &&
        ccb::domains::items::process_wet( item_self, carrier, pos ) ) {
        return false;
    }
    if( item_self.has_flag( flag_LITCIG ) && mark_flag() &&
        ccb::domains::items::process_litcig( item_self, here, carrier, pos ) ) {
        return true;
    }
    if( ( item_self.has_flag( flag_WATER_EXTINGUISH ) || item_self.has_flag( flag_WIND_EXTINGUISH ) ) &&
        mark_flag() && ccb::domains::items::process_extinguish( item_self, here, carrier, pos ) ) {
        return false;
    }
    if( item_self.has_flag( flag_CABLE_SPOOL ) && mark_flag() ) {
        item_self.active = false;
        return false;
    }
    if( item_self.has_flag( flag_IS_UPS ) && mark_flag() ) {
        return ccb::domains::items::process_linked_item( item_self, carrier, pos, link_state::ups );
    }
    if( ( item_self.has_flag( flag_SOLARPACK ) || item_self.has_flag( flag_SOLARPACK_ON ) ) &&
        mark_flag() ) {
        return ccb::domains::items::process_linked_item( item_self, carrier, pos, link_state::solarpack );
    }
    if( !mark ) {
        item_self.tags_state().requires_tags_processing = false;
    }
    return std::nullopt;
}

bool process_inactive_item( item &item_self, Character *carrier )
{
    if( ccb::domains::items::has_fault_flag( item_self, flag_BLACKPOWDER_FOULING_DAMAGE ) ) {
        return ccb::domains::items::process_blackpowder_fouling( item_self, carrier );
    }
    if( item_self.get_var( "gun_heat", 0 ) > 0 ) {
        return ccb::domains::items::process_gun_cooling( item_self, carrier );
    }
    if( ccb::domains::items::has_fault( item_self, fault_emp_reboot ) ) {
        if( ccb::sim::random::chance( ( carrier != nullptr ? carrier->world() : nullptr ),  60 ) ) {
            if( !ccb::sim::random::chance( ( carrier != nullptr ? carrier->world() : nullptr ),  20 ) ) {
                ccb::domains::items::remove_fault( item_self, fault_emp_reboot );
                if( carrier ) {
                    carrier->add_msg_if_player( m_good, _( "Your %s reboots successfully." ),
                                                item_self.tname() );
                }
            } else {
                ccb::domains::items::remove_fault( item_self, fault_emp_reboot );
                ccb::domains::items::set_random_fault_of_type( item_self, "shorted", true );
                if( carrier ) {
                    carrier->add_msg_if_player( m_bad, _( "Your %s fails to reboot properly." ),
                                                item_self.tname() );
                }
            }
        }
        return false;
    }
    return false;
}

} // namespace

bool ccb::domains::items::process_internal( item &item_self, map &here, Character *carrier,
        const tripoint_bub_ms &pos, float insulation, const temperature_flag flag,
        float spoil_modifier, bool watertight_container )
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

    if( item_self.wetness > 0 ) {
        item_self.wetness -= 1;
    }
    if( ccb::domains::items::has_link_data( item_self ) ) {
        ccb::domains::items::process_link( item_self, here, carrier, pos );
    }
    if( !item_self.active ) {
        return process_inactive_item( item_self, carrier );
    }

    if( item_self.wetness && item_self.has_flag( flag_WATER_BREAK ) ) {
        item_self.deactivate();
        ccb::domains::items::set_random_fault_of_type( item_self, "wet", true );
        if( item_self.has_flag( flag_ELECTRONIC ) ) {
            ccb::domains::items::set_random_fault_of_type( item_self, "shorted", true );
        }
    }
    if( !item_self.is_food() && item_self.item_counter > 0 ) {
        item_self.item_counter--;
    }
    if( calendar::now( carrier != nullptr &&
                       carrier->world() != nullptr ? carrier->world() : here.world() ) >= item_self.countdown_point &&
        process_active_countdown( item_self, here, carrier, pos ) ) {
        return true;
    }
    for( const emit_id &e : item_self.type->emits ) {
        here.emit_field( pos, e );
    }
    if( item_self.tags_state().requires_tags_processing ) {
        if( const std::optional<bool> res = process_active_item_tags( item_self, here, carrier, pos ) ) {
            return *res;
        }
    }
    if( item_self.is_tool() ) {
        return ccb::domains::items::process_tool( item_self, here, carrier, pos );
    }
    if( ccb::domains::items::has_temperature( item_self ) &&
        ccb::domains::items::process_temperature_rot( item_self, insulation, pos, here, carrier,
                flag, spoil_modifier, watertight_container ) ) {
        if( item_self.is_comestible() ) {
            ccb::domains::maps::rotten_item_spawn( here, item_self, pos );
        }
        if( item_self.is_corpse() ) {
            ccb::domains::maps::handle_decayed_corpse( here, item_self, here.get_abs( pos ) );
        }
        return true;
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

bool ccb::domains::items::on_drop( item &item_self,  const tripoint_bub_ms &pos, map &m, Character *dropper )
{
    Character *const player_character =
        dropper != nullptr ? dropper : ( m.world() != nullptr ? m.world()->primary_character() : nullptr );

    // dropping liquids, even currently frozen ones, on the ground makes them
    // dirty
    if( item_self.made_of_from_type( phase_id::LIQUID ) && !m.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, pos ) &&
        !item_self.has_own_flag( flag_DIRTY ) ) {
        item_self.set_flag( flag_DIRTY );
    }

    return item_self.type->drop_action &&
           item_self.type->drop_action.call( player_character, item_self, &m, pos );
}

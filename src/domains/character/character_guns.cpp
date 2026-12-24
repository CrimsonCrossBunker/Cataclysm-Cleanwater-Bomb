#include "domains/character/character_components.h"
#include "domains/combat/ranged.h"
#include "domains/creatures/creature_inline.h"
#include "domains/items/item_reload.h"
#include "sim/scripting/domain_content_registries.h"
#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/player_activity.h"
#include "domains/systems/coordinates.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/crafting/crafting.h"
#include "domains/items/flag.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/items/visitable.h"
#include "domains/map/map_selector.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_selector.h"
#include "item.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/value_ptr.h"

class map;

static const itype_id itype_large_repairkit( "large_repairkit" );
static const itype_id itype_small_repairkit( "small_repairkit" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

template <typename T, typename Output>
static void find_ammo_helper( T &src, const item &obj, bool empty, Output out, bool nested,
                              bool now = true )
{
    src.visit_items( [&src, &nested, &out, &obj, empty, now]( item * node, item * parent ) {

        // This stops containers and magazines counting *themselves* as ammo sources
        if( node == &obj ) {
            return VisitResponse::SKIP;
        }

        // Spills are not valid. spilled liquids have no parent.
        if( parent == nullptr && node->made_of_from_type( phase_id::LIQUID ) ) {
            return VisitResponse::SKIP;
        }

        // Frozen liquids can't be loaded
        if( ccb::domains::items::is_frozen_liquid( *node ) ) {
            return VisitResponse::SKIP;
        }

        // Do not steal ammo from magazines
        if( parent != nullptr && parent->is_magazine() ) {
            return VisitResponse::SKIP;
        }

        // Do not steal magazines from other items
        if( parent != nullptr && node == ccb::domains::items::magazine_current( *parent ) ) {
            return VisitResponse::SKIP;
        }

        // Do not consider empty mags unless specified
        if( node->is_magazine() && !node->ammo_remaining( ) && !empty ) {
            return VisitResponse::SKIP;
        }

        if( node->has_flag( flag_SPEEDLOADER ) && ccb::domains::items::magazine_integral( obj ) ) {
            // Can't reload with empty speedloaders
            if( !node->ammo_remaining( ) ) {
                return VisitResponse::SKIP;
            }
            // All speedloaders are accepted.
            // Ammo check is done somewhere else
            // Ammo check should probably happen here...
            if( ccb::domains::items::can_reload_with( obj,  *node, now ) ) {
                if( parent != nullptr ) {
                    out = item_location( item_location( src, parent ), node );
                } else {
                    out = item_location( src, node );
                }
            }
            return VisitResponse::SKIP;
        }

        if( ccb::domains::items::can_reload_with( obj,  *node, now ) ) {
            if( parent != nullptr ) {
                out = item_location( item_location( src, parent ), node );
            } else {
                out = item_location( src, node );
            }
        }

        // Not-nested checks only top level containers and their immediate contents.
        return parent == nullptr || nested ? VisitResponse::NEXT : VisitResponse::SKIP;

    } );
}

std::vector<item_location> ccb::domains::character::get_ammo( const Character &char_self,
        const ammotype &at )
{
    return ccb::domains::character::cache_get_items_with( char_self,  "is_ammo",
    &item::is_ammo, [at]( const item_location & it ) {
        return it->ammo_type() == at;
    } );
}

std::vector<item_location> ccb::domains::character::find_ammo( const Character &char_self,
        const item &obj, bool empty, int radius,
        bool now )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    std::vector<item_location> res = ccb::domains::character::cache_get_items_with( char_self,
                                     "is_ammo",
    &item::is_ammo, [&obj, now]( const item_location & it ) {
        return ccb::domains::items::can_reload_with( obj,  *it, now );
    } );

    std::vector<item_location> mag_locs = ccb::domains::character::cache_get_items_with( char_self,
                                          "is_magazine",
    &item::is_magazine, [&obj, &empty, now]( const item_location & it ) {
        if( &obj == &*it ) {
            return false;
        }
        if( it.parent_item() && &*it == ccb::domains::items::magazine_current( *( it.parent_item() ) ) ) {
            return false;
        }
        if( !it->ammo_remaining() && !empty ) {
            return false;
        }
        if( it->has_flag( flag_SPEEDLOADER ) && ( !it->ammo_remaining() ||
                !ccb::domains::items::magazine_integral( obj ) ) ) {
            return false;
        }
        return ccb::domains::items::can_reload_with( obj,  *it, now );
    } );

    res.insert( res.end(), mag_locs.begin(), mag_locs.end() );

    if( radius >= 0 ) {
        for( map_cursor &cursor : map_selector( here, char_self.pos_bub( here ), radius ) ) {
            find_ammo_helper( cursor, obj, empty, std::back_inserter( res ), false, now );
        }
        for( vehicle_cursor &cursor : vehicle_selector( here, char_self.pos_bub( here ), radius ) ) {
            find_ammo_helper( cursor, obj, empty, std::back_inserter( res ), false, now );
        }
    }

    return res;
}

std::pair<int, int> ccb::domains::character::gunmod_installation_odds( const Character &char_self,
        const item_location &gun,
        const item &mod )
{
    // Mods with INSTALL_DIFFICULT have a chance to fail, potentially damaging the gun
    if( !mod.has_flag( flag_INSTALL_DIFFICULT ) || char_self.has_trait( trait_DEBUG_HS ) ) {
        return std::make_pair( 100, 0 );
    }

    int roll = 100; // chance of success (%)
    int risk = 0;   // chance of failure (%)
    float chances = 1.0f; // start with 1 in 6 (~17% chance)

    for( const auto &e : mod.type->min_skills ) {
        // gain an additional chance for every level above the minimum requirement
        skill_id sk = e.first.str() == "weapon" ? ccb::domains::items::gun_skill( *gun ) : e.first;
        chances += std::max( ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,
                             sk )  - e.second, 0.0f );
    }
    // cap success from skill alone to 1 in 5 (~83% chance)
    roll = std::min( static_cast<double>( chances ), 5.0 ) / 6.0 * 100;
    // focus is either a penalty or bonus of at most +/-10%
    roll += ( std::clamp( char_self.get_focus(), 60, 140 ) - 100 ) / 4;
    // dexterity and intelligence give +/-2% for each point above or below 12
    roll += ( char_self.get_dex() - 12 ) * 2;
    roll += ( char_self.get_int() - 12 ) * 2;
    // each level of damage to the base gun reduces success by 10%
    roll -= gun->damage_level() * 10;
    roll = std::min( std::max( roll, 0 ), 100 );

    // risk of causing damage on failure increases with less durable guns
    risk = ( 100 - roll ) * ( ( 10.0 - std::min( gun->type->gun->durability, 9 ) ) / 10.0 );

    return std::make_pair( roll, risk );
}

static std::optional<size_t> choose_gunmod_installation_tool( Character &char_self,
        const item &gun, const item &mod, const std::optional<itype_id> &selected_tool,
        const std::vector<gunmod_ui::installation_option> &options )
{
    if( selected_tool ) {
        const auto found = std::find_if( options.begin(), options.end(),
        [&selected_tool]( const gunmod_ui::installation_option & option ) {
            return option.tool == *selected_tool;
        } );
        if( found == options.end() || !found->available ) {
            char_self.add_msg_if_player( _( "The selected installation tool is no longer available." ) );
            return std::nullopt;
        }
        return std::distance( options.begin(), found );
    }
    if( options.size() > 1 ) {
        std::vector<ccb::protocol::ChoiceOption> menu_opts;
        menu_opts.reserve( options.size() );
        for( size_t index = 0; index < options.size(); ++index ) {
            const gunmod_ui::installation_option &option = options[index];
            menu_opts.push_back( {
                std::to_string( index ),
                string_format( _( "%1$s (%2$d charges): %3$d%% success, %4$d%% damage on failure" ),
                               option.name(), option.charges, option.success, option.damage ),
                option.available
            } );
        }

        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    char_self.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "character_guns::gunmod_add_tool",
                        string_format( _( "Attach your %1$s to your %2$s?" ), mod.tname(), gun.tname() ),
                        std::move( menu_opts ), true ) );
        if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<size_t>( *ans->selected_index ) >= options.size() ||
            !options[*ans->selected_index].available ) {
            if( ans != nullptr || ccb::sim::active_choice_session( char_self.world() ) == nullptr ) {
                char_self.add_msg_if_player( _( "Never mind." ) );
            }
            return std::nullopt; // player canceled installation
        }
        return *ans->selected_index;
    }
    return 0;
}

static bool confirm_permanent_gunmod( Character &char_self, const item &gun, const item &mod )
{
    if( !ccb::domains::items::is_irremovable( mod ) ) {
        return true;
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "character_guns::gunmod_add",
                    string_format( _( "Permanently install your %1$s in your %2$s?" ),
                                   colorize( mod.tname(), ccb::domains::items::color_in_inventory( mod, &char_self ) ),
                                   colorize( gun.tname(), ccb::domains::items::color_in_inventory( gun, &char_self ) ) ),
                    false ) );
    if( ans == nullptr || !ans->confirmed ) {
        if( ans != nullptr || ccb::sim::active_choice_session( char_self.world() ) == nullptr ) {
            char_self.add_msg_if_player( _( "Never mind." ) );
        }
        return false;
    }
    return true;
}

void ccb::domains::character::gunmod_add( Character &char_self,  item &gun, item &mod,
        const std::optional<itype_id> &selected_tool )
{
    if( !ccb::domains::items::is_gunmod_compatible( gun,  mod ).success() ) {
        debugmsg( "Tried to add incompatible gunmod" );
        return;
    }

    if( !char_self.has_item( gun ) && !char_self.has_item( mod ) ) {
        debugmsg( "Tried gunmod installation but mod/gun not in player possession" );
        return;
    }

    // first check at least the minimum requirements are met
    if( !char_self.has_trait( trait_DEBUG_HS ) && !char_self.can_use( mod, gun ) ) {
        return;
    }

    item_location selected_mod( char_self, &mod );
    item_location initial_gun( char_self, &gun );
    std::string mod_name = mod.tname();

    const item_location wielded = char_self.get_wielded_item();
    const bool needs_stow = !char_self.is_wielding( gun ) && ( char_self.is_wielding( mod ) ||
                            ( wielded && wielded->has_item( mod ) ) || gun.has_item( mod ) );
    if( needs_stow ) {
        if( char_self.is_wielding( mod ) ) {
            const ret_val<void> can_stow = ccb::domains::character::can_unwield( char_self,  mod );
            if( !can_stow.success() ) {
                char_self.add_msg_if_player( m_info, "%s", can_stow.c_str() );
                return;
            }
        }
        std::pair<item_location, item_pocket *> destination;
        char_self.inventory_state().worn.best_pocket( char_self, mod, &gun, destination );
        if( !destination.second ) {
            char_self.add_msg_if_player( _( "You have no room to store the %s." ), mod_name );
            return;
        }
    }
    if( !char_self.is_wielding( gun ) ) {
        const ret_val<void> can_wield_gun = char_self.can_wield( gun );
        if( !can_wield_gun.success() ) {
            char_self.add_msg_if_player( m_info, "%s", can_wield_gun.c_str() );
            return;
        }
    }

    // any (optional) tool charges that are used during installation
    const auto options = gunmod_ui::installation_options( char_self, initial_gun, mod );

    if( !confirm_permanent_gunmod( char_self, gun, mod ) ) {
        return;
    }

    const std::optional<size_t> option_index = choose_gunmod_installation_tool( char_self, gun,
            mod, selected_tool, options );
    if( !option_index ) {
        return;
    }

    if( needs_stow ) {
        std::pair<item_location, item_pocket *> destination;
        char_self.inventory_state().worn.best_pocket( char_self, mod, &gun, destination );
        if( !destination.second ) {
            char_self.add_msg_if_player( _( "You have no room to store the %s." ), mod_name );
            return;
        }
        const ret_val<item *> stored = destination.second->insert_item( mod );
        if( !stored.success() ) {
            char_self.add_msg_if_player( m_info, "%s", stored.c_str() );
            return;
        }
        item_location stowed_mod( destination.first, stored.value() );
        char_self.mod_moves( -ccb::domains::character::item_handling_cost( char_self,  mod ) );
        char_self.i_rem( &mod );
        stowed_mod.on_contents_changed();
        ccb::domains::items::on_pickup( *stowed_mod,  char_self );
        craft_relocated( stowed_mod );
        char_self.calc_encumbrance();
        selected_mod = stowed_mod;
    }

    if( !char_self.is_wielding( gun ) && !char_self.wield( gun ) ) {
        char_self.add_msg_if_player( _( "You can't wield the %1$s." ), gun.tname() );
        return;
    }

    // Wielding will create a new gun and/or mod when the item changes location.
    item_location wielded_gun = char_self.get_wielded_item();
    if( !selected_mod ) {
        char_self.add_msg_if_player( _( "You no longer have a %s and can't continue crafting." ),
                                     mod_name );
        return;
    }

    item &moved_mod = *selected_mod;

    const gunmod_ui::installation_option &option = options[*option_index];
    const std::string tool = option.tool.is_null() ? "" : option.tool.str();

    const int moves = !char_self.has_trait( trait_DEBUG_HS ) ? to_moves<int>
                      ( moved_mod.type->gunmod->install_time ) : 0;

    char_self.assign_activity( gunmod_add_activity_actor( moves, tool ) );
    char_self.mind().activity.targets.emplace_back( wielded_gun );
    char_self.mind().activity.targets.emplace_back( char_self, &moved_mod );
    char_self.mind().activity.values.push_back( 0 ); // dummy value
    char_self.mind().activity.values.push_back( option.success ); // chance of success (%)
    char_self.mind().activity.values.push_back( option.damage ); // chance of damage (%)
    char_self.mind().activity.values.push_back( option.charges ); // tool charges
}

bool ccb::domains::character::gunmod_remove( Character &char_self,  item &gun, item &mod )
{
    return ccb::domains::character::gunmod_remove( char_self,  item_location( char_self, &gun ), mod );
}

bool ccb::domains::character::gunmod_remove( Character &char_self,  item_location gun_loc,
        item &mod )
{
    if( !gun_loc ) {
        return false;
    }
    item &gun = *gun_loc.get_item();
    const std::vector<item *> mods = ccb::domains::items::gunmods( gun );
    if( std::find( mods.begin(), mods.end(), &mod ) == mods.end() ) {
        debugmsg( "Cannot remove non-existent gunmod" );
        return false;
    }

    const std::string denial = gunmod_ui::removal_denial( gun, mod );
    if( !denial.empty() ) {
        char_self.add_msg_if_player( m_info, "%s", denial );
        return false;
    }

    // Removing gunmod takes only half as much time as installing it
    const int moves = char_self.has_trait( trait_DEBUG_HS ) ? 0 : to_moves<int>
                      ( mod.type->gunmod->install_time ) / 2;
    char_self.assign_activity( gunmod_remove_activity_actor( moves, gun_loc, mod.uid().get_value() ) );
    return true;
}

bool ccb::domains::character::has_gun_for_ammo( const Character &char_self,  const ammotype &at )
{
    return char_self.cache_has_item_with( "is_gun", &item::is_gun, [&at]( const item & it ) {
        return it.ammo_types().count( at );
    } );
}

bool ccb::domains::character::has_magazine_for_ammo( const Character &char_self,
        const ammotype &at )
{
    if( char_self.cache_has_item_with( "is_magazine", &item::is_magazine, [&at]( const item & it ) {
    return !it.has_flag( flag_NO_RELOAD ) && it.ammo_types().count( at );
    } ) ) {
        return true;
    }
    return char_self.cache_has_item_with( "is_gun", &item::is_gun, [&at]( const item & it ) {
        return !it.has_flag( flag_NO_RELOAD ) &&
               ( ( ccb::domains::items::magazine_integral( it ) && it.ammo_types().count( at ) ) ||
                 ( ccb::domains::items::magazine_current( it ) != nullptr &&
                   ccb::domains::items::magazine_current( it )->ammo_types().count( at ) ) );
    } );
}

namespace gunmod_ui
{

std::string removal_denial( const item &gun, const item &mod )
{
    if( ccb::domains::items::is_irremovable( mod ) ) {
        return _( "This modification cannot be removed." );
    }
    const std::string &location = mod.type->gunmod->location.str();
    if( ( location == "magazine" || location == "mechanism" ||
          location == "loading port" || location == "bore" ) &&
        ( gun.ammo_remaining() > 0 || ccb::domains::items::magazine_current( gun ) ) ) {
        return _( "Unload the gun and remove its magazine first." );
    }
    for( const auto &added : mod.type->gunmod->add_mod ) {
        const int freed = mod.type->gunmod->location == added.first ? 1 : 0;
        if( added.second > 0 &&
            ccb::domains::items::get_free_mod_locations( gun,  added.first ) + freed < added.second ) {
            return string_format( _( "Remove modifications using the %s slots first." ),
                                  added.first.name() );
        }
    }
    return {};
}

std::string installation_denial( const Character &who, const item_location &gun,
                                 const item &mod )
{
    const auto compatible = ccb::domains::items::is_gunmod_compatible( *gun,  mod );
    if( !compatible.success() ) {
        return compatible.str();
    }
    if( !who.has_trait( trait_DEBUG_HS ) &&
        !ccb::domains::character::meets_requirements( who,  mod, *gun ) ) {
        return string_format( _( "Requires at least %s." ),
                              ccb::domains::character::enumerate_unmet_requirements( who,  mod, *gun ) );
    }
    if( !who.is_wielding( *gun ) ) {
        const auto wieldable = who.can_wield( *gun );
        if( !wieldable.success() ) {
            return wieldable.str();
        }
    }
    if( ccb::domains::character::gunmod_installation_odds( who,  gun, mod ).first <= 0 ) {
        return _( "This modification is too difficult for you to install." );
    }
    return {};
}

std::string installation_option::name() const
{
    return tool.is_null() ? _( "Without tools" ) : tool->nname( 1 );
}

std::vector<installation_option> installation_options( const Character &who,
        const item_location &gun, const item &mod )
{
    const auto odds = ccb::domains::character::gunmod_installation_odds( who,  gun, mod );
    std::vector<installation_option> result = {
        { itype_id::NULL_ID(), 0, odds.first, odds.second, true }
    };
    if( odds.first < 100 ) {
        result.push_back( { itype_small_repairkit, 100, std::min( odds.first * 2, 100 ),
                            odds.second / 2, who.has_charges( itype_small_repairkit, 100 ) } );
        result.push_back( { itype_large_repairkit, 25, std::min( odds.first * 3, 100 ),
                            0, who.has_charges( itype_large_repairkit, 25 ) } );
    }
    return result;
}

} // namespace gunmod_ui

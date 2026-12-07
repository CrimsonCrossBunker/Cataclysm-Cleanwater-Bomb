#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"
#include "domains/items/item_pockets_ops.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const fault_id fault_bionic_salvaged( "fault_bionic_salvaged" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const itype_id itype_barrel_small( "barrel_small" );
static const itype_id itype_stock_none( "stock_none" );
static const json_character_flag json_flag_MANUAL_CBM_INSTALLATION( "MANUAL_CBM_INSTALLATION" );
static const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );


void saw_barrel_actor::load( const JsonObject &jo, const std::string & )
{
    optional( jo, false, "cost", cost );
}

std::optional<int> saw_barrel_actor::use( Character *p, item &it, map *,
        const tripoint_bub_ms & ) const
{
    if( !p ) {
        debugmsg( "%s called action saw_barrel that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && cand->is_gun() ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(),
                                  can_use_on( *p, it, *cand ).success() } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::saw_barrel", _( "Saw barrel of which weapon?" ),
                    std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() &&
                can_use_on( *p, it, *candidates[*ans->selected_index] ).success() ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }

    if( !loc ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }

    item &obj = *loc.obtain( *p );
    p->add_msg_if_player( _( "You saw down the barrel of your %s." ), obj.tname() );
    obj.put_in( item( itype_barrel_small, calendar::now( p->world() ) ), pocket_type::MOD );

    return 0;
}

ret_val<void> saw_barrel_actor::can_use_on( const Character &, const item &,
        const item &target ) const
{
    if( !target.is_gun() ) {
        return ret_val<void>::make_failure( _( "It's not a gun." ) );
    }

    if( target.type->gun->barrel_volume <= 0_ml ) {
        return ret_val<void>::make_failure( _( "The barrel is too small." ) );
    }

    if( ccb::domains::items::gunmod_find( target,  itype_barrel_small ) ) {
        return ret_val<void>::make_failure( _( "The barrel is already sawn-off." ) );
    }

    const auto gunmods = ccb::domains::items::gunmods( target );
    const bool modified_barrel = std::any_of( gunmods.begin(), gunmods.end(),
    []( const item * mod ) {
        return mod->type->gunmod->location == gunmod_location( "barrel" );
    } );

    if( modified_barrel ) {
        return ret_val<void>::make_failure( _( "Can't saw off modified barrels." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> saw_barrel_actor::clone() const
{
    return std::make_unique<saw_barrel_actor>( *this );
}

void saw_stock_actor::load( const JsonObject &jo, const std::string & )
{
    optional( jo, false, "cost", cost );
}

std::optional<int> saw_stock_actor::use( Character *p, item &it, map *,
        const tripoint_bub_ms & ) const
{
    if( !p ) {
        debugmsg( "%s called action saw_stock that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && cand->is_gun() ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(),
                                  can_use_on( *p, it, *cand ).success() } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::saw_stock", _( "Saw stock of which weapon?" ),
                    std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() &&
                can_use_on( *p, it, *candidates[*ans->selected_index] ).success() ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }

    if( !loc ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }

    item &obj = *loc.obtain( *p );
    p->add_msg_if_player( _( "You saw down the stock of your %s." ), obj.tname() );
    obj.put_in( item( itype_stock_none, calendar::now( p->world() ) ), pocket_type::MOD );

    return 0;
}

ret_val<void> saw_stock_actor::can_use_on( const Character &, const item &,
        const item &target ) const
{
    if( !target.is_gun() ) {
        return ret_val<void>::make_failure( _( "It's not a gun." ) );
    }

    if( ccb::domains::items::gunmod_find( target,  itype_stock_none ) ) {
        return ret_val<void>::make_failure( _( "The stock is already sawn-off." ) );
    }

    if( ccb::domains::items::gun_type( target ) == gun_type_type( "pistol" ) ) {
        return ret_val<void>::make_failure( _( "This gun doesn't have a stock." ) );
    }

    const auto gunmods = ccb::domains::items::gunmods( target );
    const bool modified_stock = std::any_of( gunmods.begin(), gunmods.end(),
    []( const item * mod ) {
        return mod->type->gunmod->location == gunmod_location( "stock" );
    } );

    const bool accessorized_stock = std::any_of( gunmods.begin(), gunmods.end(),
    []( const item * mod ) {
        return mod->type->gunmod->location == gunmod_location( "stock accessory" );
    } );

    if( ccb::domains::items::get_free_mod_locations( target,  gunmod_location( "stock mount" ) ) < 1 ) {
        return ret_val<void>::make_failure(
                   _( "Can't cut off modern composite stocks (must have an empty stock mount)." ) );
    }

    if( modified_stock ) {
        return ret_val<void>::make_failure( _( "Can't cut off modified stocks." ) );
    }

    if( accessorized_stock ) {
        return ret_val<void>::make_failure( _( "Can't cut off accessorized stocks." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> saw_stock_actor::clone() const
{
    return std::make_unique<saw_stock_actor>( *this );
}

void molle_attach_actor::load( const JsonObject &jo, const std::string & )
{
    mandatory( jo, false, "size", size );
    optional( jo, false, "moves", moves );
}

std::optional<int> molle_attach_actor::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( !p ) {
        debugmsg( "%s called action molle_attach that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    item_location loc;
    {
        const int avail_space = size - it.get_contents().get_additional_space_used();
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && ccb::domains::items::can_attach_as_pocket( *cand ) ) {
                const bool fits = avail_space >= ccb::domains::items::get_pocket_size( *cand );
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), fits } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::molle_attach", _( "Attach an item to the vest" ),
                    std::move( opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() &&
                avail_space >= ccb::domains::items::get_pocket_size( *candidates[*ans->selected_index] ) ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }

    if( !loc ) {
        p->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }

    item &obj = *loc.get_item();
    p->add_msg_if_player( _( "You attach %s to your MOLLE webbing." ), obj.tname() );

    it.get_contents().add_pocket( obj );

    // the item has been added to the vest it should no longer exist in the world
    loc.remove_item();

    return 0;
}

std::unique_ptr<iuse_actor> molle_attach_actor::clone() const
{
    return std::make_unique<molle_attach_actor>( *this );
}

std::optional<int> molle_detach_actor::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{

    std::vector<const item *> items_attached = it.get_contents().get_added_pockets();
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( items_attached.size() );
    for( size_t i = 0; i != items_attached.size(); ++i ) {
        options.push_back( { std::to_string( i ), items_attached[i]->tname(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const det_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse_actor::molle_detach", _( "Remove which accessory?" ), std::move( options ) ) );
    const int ret = ( det_ans && !det_ans->cancelled && det_ans->selected_index )
                    ? *det_ans->selected_index : -1;

    if( ret >= 0 && static_cast<size_t>( ret ) < items_attached.size() ) {
        p->i_add( it.get_contents().remove_pocket( ret ) );
        p->add_msg_if_player( _( "You remove the item from your %s." ), it.tname() );
        return 0;
    }

    p->add_msg_if_player( _( "Never mind." ) );
    return std::nullopt;
}

std::unique_ptr<iuse_actor> molle_detach_actor::clone() const
{
    return std::make_unique<molle_detach_actor>( *this );
}

void molle_detach_actor::load( const JsonObject &jo, const std::string & )
{
    optional( jo, false, "moves", moves );
}

std::optional<int> install_bionic_actor::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( ccb::domains::character::can_install_bionics( *(p),  *it.type, *p, false ) ) {
        if( !p->has_trait( trait_DEBUG_BIONICS ) && !p->has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
            ccb::domains::character::consume_installation_requirement( *(p),  it.type->bionic->id );
            ccb::domains::character::consume_anesth_requirement( *(p),  *it.type, *p );
        }
        if( p->install_bionics( *it.type, *p, false, -1, it ) ) {
            return 1;
        }
    }
    return std::nullopt;
}

ret_val<void> install_bionic_actor::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( !ccb::domains::items::is_bionic( it ) ) {
        return ret_val<void>::make_failure();
    }
    const bionic_id &bid = it.type->bionic->id;
    if( p.is_mounted() ) {
        return ret_val<void>::make_failure( _( "You can't install bionics while mounted." ) );
    }
    if( !p.has_trait( trait_DEBUG_BIONICS ) ) {
        if( bid->installation_requirement.is_empty() && !p.has_flag( json_flag_MANUAL_CBM_INSTALLATION ) ) {
            return ret_val<void>::make_failure( _( "You can't self-install this CBM." ) );
        } else  if( it.has_flag( flag_FILTHY ) ) {
            return ret_val<void>::make_failure( _( "You can't install a filthy CBM!" ) );
        } else if( it.has_flag( flag_NO_STERILE ) ) {
            return ret_val<void>::make_failure( _( "This CBM is not sterile, you can't install it." ) );
        } else if( ccb::domains::items::has_fault( it,  fault_bionic_salvaged ) ) {
            return ret_val<void>::make_failure(
                       _( "This CBM is already deployed.  You need to reset it to factory state." ) );
        } else if( units::energy( std::numeric_limits<int>::max(), units::energy::unit_type{} ) -
                   p.get_max_power_level() < bid->capacity ) {
            return ret_val<void>::make_failure( _( "Max power capacity already reached" ) );
        }
    }

    if( p.has_bionic( bid ) && !bid->dupes_allowed ) {
        return ret_val<void>::make_failure( _( "You have already installed this bionic." ) );
    } else if( bid->upgraded_bionic && !p.has_bionic( bid->upgraded_bionic ) ) {
        return ret_val<void>::make_failure( _( "There is nothing to upgrade." ) );
    } else {
        const bool downgrade =
            std::any_of( bid->available_upgrades.begin(), bid->available_upgrades.end(),
        [&p]( const bionic_id & b ) {
            return p.has_bionic( b );
        } );

        if( downgrade ) {
            return ret_val<void>::make_failure( _( "You have a superior version installed." ) );
        }
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> install_bionic_actor::clone() const
{
    return std::make_unique<install_bionic_actor>( *this );
}

void install_bionic_actor::finalize( const itype_id &my_item_type )
{
    if( !item::find_type( my_item_type )->bionic ) {
        debugmsg( "Item %s has install_bionic actor, but it's not a bionic.", my_item_type.c_str() );
    }
}

std::optional<int> detach_gunmods_actor::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{
    auto filter_irremovable = []( std::vector<item *> &gunmods ) {
        gunmods.erase(
            std::remove_if(
        gunmods.begin(), gunmods.end(), []( const item * i ) {
            return ccb::domains::items::is_irremovable( *(i) );
        } ),
        gunmods.end() );
    };

    item gun_copy = item( it );
    std::vector<item *> mods = ccb::domains::items::gunmods( it );
    std::vector<item *> mods_copy = ccb::domains::items::gunmods( gun_copy );

    filter_irremovable( mods );
    filter_irremovable( mods_copy );

    int mod_index = -1;
    if( !mods.empty() ) {
        std::vector<ccb::protocol::ChoiceOption> mod_opts;
        mod_opts.reserve( mods.size() );
        for( size_t i = 0; i != mods.size(); ++i ) {
            mod_opts.push_back( { std::to_string( i ), mods[i]->tname(), true } );
        }
        const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active(
            p != nullptr ? p->world() : nullptr,
            ccb::protocol::ChoiceSpec::select_one(
                "iuse_actor::detach_gunmod_pick", _( "Remove which modification?" ),
                std::move( mod_opts ) ) );
        if( mod_ans == nullptr &&
            ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr ) != nullptr &&
            ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr )->has_pending_choice() ) {
            return std::nullopt;
        }
        if( mod_ans && !mod_ans->cancelled && mod_ans->selected_index &&
            *mod_ans->selected_index >= 0 &&
            static_cast<size_t>( *mod_ans->selected_index ) < mods.size() ) {
            mod_index = *mod_ans->selected_index;
        }
    }

    if( mod_index >= 0 ) {
        gun_copy.remove_item( *mods_copy[mod_index] );

        bool confirmed = p->meets_requirements( *mods[mod_index], gun_copy );
        if( !confirmed ) {
            const std::string prompt_msg =
                _( "Are you sure?  You may be lacking the skills needed to reattach this modification." );
            const ccb::protocol::ChoiceAnswer *const skill_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::confirm( "iuse_actor::detach_gunmod_skill", prompt_msg ) );
            if( skill_ans == nullptr &&
                ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr ) != nullptr &&
                ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr )->has_pending_choice() ) {
                return std::nullopt;
            }
            confirmed = skill_ans && !skill_ans->cancelled && skill_ans->confirmed;
        }
        if( confirmed ) {
            const ccb::protocol::ChoiceAnswer *const rm_ans = ccb::sim::ChoiceSession::query_active(
                p != nullptr ? p->world() : nullptr,
                ccb::protocol::ChoiceSpec::confirm(
                    "iuse_actor::detach_gunmod_confirm", _( "Remove modification?" ) ) );
            if( rm_ans == nullptr &&
                ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr ) != nullptr &&
                ccb::sim::active_choice_session( p != nullptr ? p->world() : nullptr )->has_pending_choice() ) {
                return std::nullopt;
            }
            if( rm_ans && !rm_ans->cancelled && rm_ans->confirmed ) {
                ccb::domains::character::gunmod_remove( *(p),  it, *mods[mod_index] );
                return 0;
            }
        }
    }

    p->add_msg_if_player( _( "Never mind." ) );
    return std::nullopt;
}

ret_val<void> detach_gunmods_actor::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    const std::vector<const item *> mods = ccb::domains::items::gunmods( it );

    if( mods.empty() ) {
        return ret_val<void>::make_failure( _( "Doesn't appear to be modded." ) );
    }

    const bool no_removables =
        std::all_of( mods.begin(), mods.end(),
    []( const item * mod ) {
        return ccb::domains::items::is_irremovable( *(mod) );
    } );

    if( no_removables ) {
        return ret_val<void>::make_failure( _( "None of the mods can be removed." ) );
    }

    if( p.is_worn(
            it ) ) { // Prevent removal of shoulder straps and thereby making the gun un-wearable again.
        return ret_val<void>::make_failure( _( "Has to be taken off first." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> detach_gunmods_actor::detach_gunmods_actor::clone() const
{
    return std::make_unique<detach_gunmods_actor>( *this );
}

void detach_gunmods_actor::finalize( const itype_id &my_item_type )
{
    if( !item::find_type( my_item_type )->gun ) {
        debugmsg( "Item %s has detach_gunmods_actor actor, but it's a gun.", my_item_type.c_str() );
    }
}

std::optional<int> modify_gunmods_actor::use( Character *p, item &it,
        map */*here*/, const tripoint_bub_ms &pos ) const
{

    std::vector<item *> mods;
    for( item *mod : ccb::domains::items::gunmods( it ) ) {
        if( ccb::domains::items::is_transformable( *(mod) ) ) {
            mods.push_back( mod );
        }
    }

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( mods.size() );
    for( size_t i = 0; i != mods.size(); ++i ) {
        options.push_back( {
            std::to_string( i ),
            string_format( "%s: %s", mods[i]->tname(), mods[i]->get_use( "transform" )->get_name() ),
            true
        } );
    }
    const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active(
        p != nullptr ? p->world() : nullptr,
        ccb::protocol::ChoiceSpec::select_one(
            "iuse_actor::modify_gunmods", _( "Modify which part" ), std::move( options ) ) );
    const int ret = ( mod_ans && !mod_ans->cancelled && mod_ans->selected_index )
                    ? *mod_ans->selected_index : -1;

    if( ret >= 0 && static_cast<size_t>( ret ) < mods.size() ) {
        // set gun to default in case this changes anything
        ccb::domains::items::gun_set_mode( it,  gun_mode_DEFAULT );
        // TODO: make 'invoke_item' map aware.
        p->invoke_item( mods[ret], "transform", pos );
        it.on_contents_changed();
        return 0;
    }

    p->add_msg_if_player( _( "Never mind." ) );
    return std::nullopt;
}

ret_val<void> modify_gunmods_actor::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( !p.is_wielding( it ) ) {
        return ret_val<void>::make_failure( _( "Need to be wielding." ) );
    }
    const std::vector<const item *> mods = ccb::domains::items::gunmods( it );

    if( mods.empty() ) {
        return ret_val<void>::make_failure( _( "Doesn't appear to be modded." ) );
    }

    const bool modifiables = std::any_of( mods.begin(), mods.end(),
    []( const item * mod ) {
        return ccb::domains::items::is_transformable( *(mod) );
    } );

    if( !modifiables ) {
        return ret_val<void>::make_failure( _( "None of the mods can be modified." ) );
    }

    if( p.is_worn(
            it ) ) { // I don't know if modifying really needs this but its for future proofing.
        return ret_val<void>::make_failure( _( "Has to be taken off first." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> modify_gunmods_actor::modify_gunmods_actor::clone() const
{
    return std::make_unique<modify_gunmods_actor>( *this );
}

void modify_gunmods_actor::finalize( const itype_id &my_item_type )
{
    if( !item::find_type( my_item_type )->gun ) {
        debugmsg( "Item %s has modify_gunmods_actor actor, but it's a gun.", my_item_type.c_str() );
    }
}


#include "iuse_actor.h"
#include "sim/world/choice_session.h"
#include "domains/items/item_pockets_ops.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"

#include <color.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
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

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "game.h"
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
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
    const ccb::protocol::ChoiceAnswer *const det_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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
        const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active( (
                p != nullptr &&
                p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
            ccb::protocol::ChoiceSpec::select_one(
                "iuse_actor::detach_gunmod_pick", _( "Remove which modification?" ),
                std::move( mod_opts ) ) );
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
            const ccb::protocol::ChoiceAnswer *const skill_ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
                ccb::protocol::ChoiceSpec::confirm( "iuse_actor::detach_gunmod_skill", prompt_msg ) );
            confirmed = skill_ans && !skill_ans->cancelled && skill_ans->confirmed;
        }
        if( confirmed ) {
            const ccb::protocol::ChoiceAnswer *const rm_ans = ccb::sim::ChoiceSession::query_active( (
                    p != nullptr &&
                    p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
                ccb::protocol::ChoiceSpec::confirm(
                    "iuse_actor::detach_gunmod_confirm", _( "Remove modification?" ) ) );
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
    const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active( (
            p != nullptr &&
            p->world() != nullptr ? p->world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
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


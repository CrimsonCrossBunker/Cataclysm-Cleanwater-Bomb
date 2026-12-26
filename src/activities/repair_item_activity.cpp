#include "activities/repair_item_activity.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <stdexcept>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "sim/map/map_world_access.h"
#include "domains/map/map_query_ops.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const activity_id ACT_REPAIR_ITEM( "ACT_REPAIR_ITEM" );

static const ammotype ammo_battery( "battery" );

static const flag_id json_flag_IRREMOVABLE( "IRREMOVABLE" );
static const flag_id json_flag_PSEUDO( "PSEUDO" );

static const itype_id itype_battery( "battery" );
static const itype_id itype_pseudo_magazine( "pseudo_magazine" );
static const itype_id itype_pseudo_magazine_mod( "pseudo_magazine_mod" );

namespace
{
// HACK: Provide pseudo items for long repair activity using vehicle-mounted tools.
struct weldrig_hack {
    map &here;
    std::optional<vpart_reference> part;
    item pseudo;

    explicit weldrig_hack( map &here ) : here( here ), part( std::nullopt ) { }

    bool init( const std::optional<tripoint_abs_ms> &rig_pos, const std::string &rig_tool_id ) {
        if( !rig_pos || rig_tool_id.empty() ) {
            return false;
        }

        const optional_vpart_position vp = ccb::domains::maps::veh_at( here,
                                           ccb::domains::maps::get_bub( here, *rig_pos ) );
        if( !vp ) {
            return false;
        }

        itype_id tool_id( rig_tool_id );
        pseudo = item( tool_id, calendar::now( ccb::sim::map_world( here ) ) );
        part = vp->part_with_tool( here, tool_id );
        return part.has_value();
    }

    item &get_item() {
        if( !part ) {
            return null_item_reference();
        }
        pseudo.set_flag( json_flag_PSEUDO );
        item mag_mod( itype_pseudo_magazine_mod );
        mag_mod.set_flag( json_flag_IRREMOVABLE );
        if( !pseudo.put_in( mag_mod, pocket_type::MOD ).success() ) {
            debugmsg( "tool %s has no space for a %s, this is likely a bug",
                      pseudo.typeId().str(), mag_mod.type->nname( 1 ) );
        }
        itype_id mag_type;
        if( pseudo.can_link_up() ) {
            mag_type = itype_pseudo_magazine;
        } else {
            mag_type = ccb::domains::items::magazine_default( pseudo );
        }
        item mag( mag_type );
        ccb::domains::items::clear_items( mag );
        if( !pseudo.put_in( mag, pocket_type::MAGAZINE_WELL ).success() ) {
            debugmsg( "inserting %s into %s's MAGAZINE_WELL pocket failed",
                      mag.typeId().str(), pseudo.typeId().str() );
            return null_item_reference();
        }
        pseudo.ammo_set( itype_battery, ccb::domains::vehicles::fuel::drain( part->vehicle(),  here,
                         itype_battery,
                         ccb::domains::items::ammo_capacity( pseudo, ammo_battery, false, ccb::sim::map_world( here ) ),
                         return_true<vehicle_part &>, false ) );
        return pseudo;
    }

    void clean_up() {
        if( !part ) {
            return;
        }

        ccb::domains::vehicles::power_grid::charge_battery( part->vehicle(),  here, pseudo.ammo_remaining(),
                false );
    }

    ~weldrig_hack() {
        clean_up();
    }
};
} // namespace

void advance_repair_item_moves( player_activity &act, Character &who )
{
    // Moves are decremented based on a combination of speed and good vision (not in the dark, farsighted, etc)
    const float exertion_mult = ccb::domains::character::exertion_adjusted_move_multiplier( who,
                                act.exertion_level() );
    const int effective_moves = who.get_moves() / ( who.fine_detail_vision_mod() * exertion_mult );
    if( effective_moves <= act.moves_left ) {
        act.moves_left -= effective_moves;
        who.set_moves( 0 );
    } else {
        who.mod_moves( -act.moves_left * who.fine_detail_vision_mod() );
        act.moves_left = 0;
    }
}

repair_item_activity_actor::repair_item_activity_actor( std::string iuse_name_in,
        repair_repeat repeat_in, item_location tool_in, item_location fix_in, bool no_menu_in ) :
    iuse_name( std::move( iuse_name_in ) ),
    repeat( repeat_in ),
    has_tool_loc( true ),
    tool_loc( std::move( tool_in ) ),
    fix_loc( std::move( fix_in ) ),
    no_menu( no_menu_in )
{
}

const activity_id &repair_item_activity_actor::get_type() const
{
    return ACT_REPAIR_ITEM;
}

void repair_item_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = 0;
    act.moves_left = 0;
}

void repair_item_activity_actor::do_turn( player_activity &act, Character &who )
{
    advance_repair_item_moves( act, who );
}

void repair_item_activity_actor::finish( player_activity &act, Character &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    map &here = who.world()->current_map();
    weldrig_hack w_hack( here );
    item_location *ploc = has_tool_loc ? &tool_loc : nullptr;

    item *main_tool = &( !w_hack.init( rig_pos, rig_tool_id ) ?
                         ploc ?
                         **ploc : ccb::domains::character::i_at( who,  legacy_tool_index ) : w_hack.get_item() );
    if( main_tool == nullptr ) {
        debugmsg( "Empty main tool for repair" );
        act.set_to_null();
        return;
    }
    item *used_tool = ccb::domains::items::get_usable_item( *( main_tool ),  iuse_name );
    if( used_tool == nullptr ) {
        debugmsg( "Lost tool used for long repair" );
        act.set_to_null();
        return;
    }

    const use_function *use_fun = used_tool->get_use( iuse_name );
    const iuse_actor *actor_ptr = use_fun != nullptr ? use_fun->get_actor_ptr() : nullptr;
    const repair_item_actor *actor = actor_ptr != nullptr ? actor_ptr->get_repair_item_actor() :
                                     nullptr;
    if( actor == nullptr ) {
        debugmsg( "iuse_actor type descriptor and actual type mismatch" );
        act.set_to_null();
        return;
    }

    // Valid Repeat choice and target, attempt repair.
    if( repeat != repair_repeat::INIT && fix_loc != item_location::nowhere ) {
        item_location &fix_location = fix_loc;
        if( !fix_location ) {
            who.add_msg_if_player( m_warning, _( "You can no longer find the item to repair." ) );
            act.set_to_null();
            return;
        }

        const int old_level = who.get_skill_level( actor->used_skill );
        const repair_item_actor::attempt_hint attempt = actor->repair( who, *used_tool,
                fix_location, repeat == repair_repeat::REFIT_ONCE || repeat == repair_repeat::REFIT_FULL );

        if( attempt == repair_item_actor::AS_DESTROYED ) {
            act.set_to_null();
            return;
        }

        if( attempt != repair_item_actor::AS_CANT ) {
            const tripoint_bub_ms tool_pos = ( ploc && ploc->where() == item_location::type::map )
                                             ? ploc->pos_bub( here )
                                             : who.pos_bub( here );
            ccb::domains::items::consume_tool_uses( *( used_tool ),  1, here, tool_pos, &who );
        }

        if( !ccb::domains::items::ammo_sufficient( *( used_tool ),  &who ) ) {
            who.add_msg_if_player( _( "Your %1$s ran out of charges." ), used_tool->tname() );
            act.set_to_null();
            return;
        }

        const bool destroyed = attempt == repair_item_actor::AS_DESTROYED;
        const bool cannot_continue_repair = attempt == repair_item_actor::AS_CANT || destroyed ||
                                            !fix_location ||
                                            !actor->can_repair_target( who, *fix_location, !destroyed, true );
        if( cannot_continue_repair ) {
            fix_loc = item_location::nowhere;
        }

        const bool event_happened = attempt == repair_item_actor::AS_FAILURE ||
                                    attempt == repair_item_actor::AS_SUCCESS ||
                                    old_level != static_cast<int>( who.get_skill_level( actor->used_skill ) );
        const bool can_refit = !destroyed && !cannot_continue_repair &&
                               fix_location->has_flag( flag_VARSIZE ) &&
                               !fix_location->has_flag( flag_FIT );

        const bool need_input =
            ( repeat == repair_repeat::ONCE ) ||
            ( repeat == repair_repeat::EVENT && event_happened ) ||
            ( repeat == repair_repeat::FULL && cannot_continue_repair ) ||
            ( repeat == repair_repeat::REFIT_ONCE ) ||
            ( repeat == repair_repeat::REFIT_FULL && !can_refit );
        if( need_input ) {
            repeat = repair_repeat::INIT;
            if( no_menu ) {
                act.set_to_null();
                return;
            }
        }
    }

    // Check tool is valid before we query target and Repeat choice.
    if( !actor->can_use_tool( who, *used_tool, true ) ) {
        act.set_to_null();
        return;
    }

    // target selection and validation.
    while( fix_loc == item_location::nowhere ) {
        item_location item_loc;
        ccb::sim::prompts::inv_repair_into( who, actor, main_tool, item_loc );

        if( item_loc == item_location::nowhere ) {
            who.add_msg_if_player( m_info, _( "Never mind." ) );
            act.set_to_null();
            return;
        }
        if( actor->can_repair_target( who, *item_loc, true, true ) ) {
            fix_loc = item_loc;
            repeat = repair_repeat::INIT;
        }
    }

    const item &fix = *fix_loc;
    const bool can_refit = fix.has_flag( flag_VARSIZE ) && !fix.has_flag( flag_FIT );
    if( repeat == repair_repeat::INIT ) {
        do {
            repeat = query_repair_repeat( who, *used_tool, fix, *actor, repeat );

            if( repeat == repair_repeat::CANCEL ) {
                act.set_to_null();
                return;
            }
            // BACK selected, redo target selection next.
            if( repeat == repair_repeat::INIT ) {
                fix_loc = item_location::nowhere;
                sfx::end_activity_sounds( who.world() );
                return;
            }
            if( repeat == repair_repeat::FULL && fix.damage() <= fix.degradation() && !can_refit ) {
                const char *msg = fix.damage_level() > 0 ?
                                  _( "Your %s is repaired as much as possible, considering the degradation." ) :
                                  _( "Your %s is already fully repaired." );
                who.add_msg_if_player( m_info, msg, fix.tname() );
                repeat = repair_repeat::INIT;
            }
        } while( repeat == repair_repeat::INIT );
    }

    // Otherwise keep retrying
    act.moves_left = actor->move_cost;
    sfx::end_activity_sounds( who.world() );
}

std::unique_ptr<activity_actor> repair_item_activity_actor::clone() const
{
    return std::make_unique<repair_item_activity_actor>( *this );
}

void repair_item_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "iuse_name", iuse_name );
    jsout.member( "repeat", static_cast<int>( repeat ) );
    jsout.member( "legacy_tool_index", legacy_tool_index );
    if( rig_pos ) {
        jsout.member( "rig_pos", *rig_pos );
    }
    if( !rig_tool_id.empty() ) {
        jsout.member( "rig_tool_id", rig_tool_id );
    }
    jsout.member( "has_tool_loc", has_tool_loc );
    if( has_tool_loc ) {
        jsout.member( "tool_loc", tool_loc );
    }
    if( fix_loc != item_location::nowhere ) {
        jsout.member( "fix_loc", fix_loc );
    }
    if( no_menu ) {
        jsout.member( "no_menu", no_menu );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> repair_item_activity_actor::deserialize( JsonValue &jsin )
{
    const JsonObject data = jsin.get_object();
    if( data.has_member( "source" ) ) {
        data.allow_omitted_members();
        return repair_activity_actor::deserialize( jsin );
    }
    auto actor = std::make_unique<repair_item_activity_actor>();
    data.read( "iuse_name", actor->iuse_name, true );
    int rep = static_cast<int>( repair_repeat::INIT );
    data.read( "repeat", rep, true );
    actor->repeat = static_cast<repair_repeat>( rep );
    data.read( "legacy_tool_index", actor->legacy_tool_index, true );
    data.read( "rig_pos", actor->rig_pos );
    data.read( "rig_tool_id", actor->rig_tool_id );
    actor->has_tool_loc = data.get_bool( "has_tool_loc", false );
    if( actor->has_tool_loc ) {
        data.read( "tool_loc", actor->tool_loc, true );
    }
    if( data.has_member( "fix_loc" ) ) {
        data.read( "fix_loc", actor->fix_loc, true );
    }
    actor->no_menu = data.get_bool( "no_menu", false );
    return actor;
}

std::unique_ptr<repair_item_activity_actor> repair_item_activity_actor::from_legacy_activity(
    const player_activity &act )
{
    auto actor = std::make_unique<repair_item_activity_actor>();
    actor->iuse_name = act.get_str_value( 0, "repair_item" );
    actor->repeat = static_cast<repair_repeat>( act.get_value( 0,
                    static_cast<int>( repair_repeat::INIT ) ) );
    actor->legacy_tool_index = act.index;
    if( !act.coords.empty() && act.str_values.size() >= 2 ) {
        actor->rig_pos = act.coords[0];
        actor->rig_tool_id = act.get_str_value( 1, "" );
    }
    if( !act.targets.empty() ) {
        actor->has_tool_loc = true;
        actor->tool_loc = act.targets[0];
    }
    if( act.targets.size() >= 2 ) {
        actor->fix_loc = act.targets[1];
    }
    return actor;
}

#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"

static const itype_id itype_cash_card( "cash_card" );

namespace
{
//--------------------------------------------------------------------------------------------------
//! Implements iexamine::atm(...)
//--------------------------------------------------------------------------------------------------
class atm_menu
{
    public:
        // menu choices

        atm_menu()                           = delete;
        atm_menu( atm_menu const & )            = delete;
        atm_menu( atm_menu && )                 = delete;
        atm_menu &operator=( atm_menu const & ) = delete;
        atm_menu &operator=( atm_menu && )      = delete;

        explicit atm_menu( Character &you ) : you( you ) {
            reset( false );
        }

        void start() {
            switch( choose_option() ) {
                case purchase_card:
                    do_purchase_card();
                    break;
                case deposit_money:
                    do_deposit_money();
                    break;
                case withdraw_money:
                    do_withdraw_money();
                    break;
                case exchange_cash:
                    do_exchange_cash();
                    break;
                case transfer_all_money:
                    do_transfer_all_money();
                    break;
                default:
                    return;
            }
            const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session(
                        you.world() );
            if( chosen_menu_idx_ >= 0 && you.world() != nullptr &&
                ( session == nullptr || !session->has_pending_choice() ) ) {
                you.world()->activity_ui().iexamine_atm_selected = chosen_menu_idx_;
            }
        }
    private:
        struct menu_entry {
            int retval = 0;
            bool enabled = true;
            std::string label;
        };

        void add_choice( const int i, const char *const title ) {
            entries.push_back( { i, true, title } );
        }
        void add_info( const int i, const char *const title ) {
            entries.push_back( { i, false, title } );
        }

        atm_options choose_option() {
            std::vector<ccb::protocol::ChoiceOption> options;
            options.reserve( entries.size() );
            for( const menu_entry &entry : entries ) {
                options.push_back( { std::to_string( entry.retval ), entry.label, entry.enabled } );
            }
            const int chosen = ccb::internal::iexamine_split::query_menu_index(
                                   you.world(), "iexamine::atm", menu_text, std::move( options ), true );
            chosen_menu_idx_ = chosen;
            if( chosen < 0 || static_cast<size_t>( chosen ) >= entries.size() ) {
                return cancel;
            }
            return static_cast<atm_options>( entries[chosen].retval );
        }

        //! Reset and repopulate the menu; with a fair bit of work this could be more efficient.
        void reset( const bool clear = true ) {
            const int card_count   = you.amount_of( itype_cash_card );
            const int charge_count = card_count ? you.charges_of( itype_cash_card ) : 0;

            if( clear ) {
                entries.clear();
            }

            menu_text = string_format( _( "Welcome to the C.C.B.o.t.T. ATM.  What would you like to do?\n"
                                          "Your current balance is: %s" ),
                                       format_money( you.identity().cash ) );

            if( you.identity().cash >= 1000 ) {
                add_choice( purchase_card, _( "Purchase cash card?" ) );
            } else {
                add_info( purchase_card, _( "You need $10.00 in your account to purchase a card." ) );
            }

            if( card_count && you.identity().cash > 0 ) {
                add_choice( withdraw_money, _( "Withdraw Money" ) );
            } else if( you.identity().cash > 0 ) {
                add_info( withdraw_money, _( "You need a cash card before you can withdraw money!" ) );
            } else if( you.identity().cash < 0 ) {
                add_info( withdraw_money,
                          _( "You need to pay down your debt first!" ) );
            } else {
                add_info( withdraw_money,
                          _( "You need money in your account before you can withdraw money!" ) );
            }

            if( charge_count ) {
                add_choice( deposit_money, _( "Deposit Money" ) );
            } else {
                add_info( deposit_money,
                          _( "You need a charged cash card before you can deposit money!" ) );
            }

            if( card_count >= 1 && you.cache_has_item_with( flag_OLD_CURRENCY ) ) {
                add_choice( exchange_cash, _( "Exchange Cash for eCash (1%% fee)" ) );
            }

            if( card_count >= 2 && charge_count ) {
                add_choice( transfer_all_money, _( "Transfer All Money" ) );
            }
        }

        //! Prompt for an integral value clamped to [0, max].
        int prompt_for_amount( const char *const msg, const int max ) const {
            const std::string prompt_msg = string_format( msg, max );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    you.world(), ccb::protocol::ChoiceSpec::integer_input(
                        "iexamine::atm_amount", prompt_msg, true, max ) );
            if( ans == nullptr || ans->cancelled || !ans->int_value ) {
                return 0;
            }
            return clamp( *ans->int_value, 0, max );
        }

        //!Get a new cash card. $10.00 fine.
        bool do_purchase_card() {
            const char *prompt =
                _( "This will automatically deduct $10.00 from your bank account.  Continue?" );

            const std::optional<bool> ans = ccb::internal::iexamine_split::query_confirm(
                                                you.world(), "iexamine::atm_purchase_card", prompt );
            if( !ans || !*ans ) {
                return false;
            }

            you.assign_activity( atm_activity_actor( purchase_card ) );
            return true;
        }

        //!Deposit money from cash card into bank account.
        bool do_deposit_money() {
            int money = you.charges_of( itype_cash_card );

            if( !money ) {
                const std::string msg = _( "You can only deposit money from charged cash cards!" );
                ccb::sim::messages::push( you.world(), m_info, "%s", msg );
                return false;
            }

            const int amount = prompt_for_amount( n_gettext(
                    "Deposit how much?  Max: %d cent.  (0 to cancel) ",
                    "Deposit how much?  Max: %d cents.  (0 to cancel) ", money ), money );

            if( !amount ) {
                return false;
            }

            you.assign_activity( atm_activity_actor( deposit_money, amount ) );
            return true;
        }

        //!Move money from bank account onto cash card.
        bool do_withdraw_money() {
            const int amount = prompt_for_amount( n_gettext(
                    "Withdraw how much?  Max: %d cent.  (0 to cancel) ",
                    "Withdraw how much?  Max: %d cents.  (0 to cancel) ", you.identity().cash ), you.identity().cash );

            if( !amount ) {
                return false;
            }

            you.assign_activity( atm_activity_actor( withdraw_money, amount ) );
            return true;
        }

        //!Deposit pre-Cataclysm currency and receive equivalent amount minus fees on a card.
        bool do_exchange_cash() {
            const std::string prompt_msg = _( "Exchange all paper bills and coins in inventory?" );
            const std::optional<bool> ans = ccb::internal::iexamine_split::query_confirm(
                                                you.world(), "iexamine::atm_exchange_cash", prompt_msg );
            if( !ans || !*ans ) {
                return false;
            }
            you.assign_activity( atm_activity_actor( exchange_cash ) );
            return true;
        }

        //!Move the money from all the cash cards in inventory to a single card.
        bool do_transfer_all_money() {
            you.assign_activity( atm_activity_actor( transfer_all_money ) );
            return true;
        }

        Character &you;
        std::vector<menu_entry> entries;
        std::string menu_text;
        int chosen_menu_idx_ = -1;
};
} //namespace

/**
 * launches the atm menu class which then handles all the atm interactions.
 */
void iexamine::atm( Character &you, const tripoint_bub_ms & )
{
    atm_menu {you}.start();
}

namespace
{
int _get_rot_delta( overmapbuffer &omb, tripoint_abs_omt const &this_omt,
                    tripoint_abs_omt const &that_omt )
{
    om_direction::type const this_dir = omb.ter( that_omt )->get_dir();
    om_direction::type const that_dir = omb.ter( this_omt )->get_dir();
    int const diff = static_cast<int>( this_dir ) - static_cast<int>( that_dir );
    return diff >= 0 ? diff : 4 + diff;
}

tripoint_bub_ms _rotate_point_sm( tripoint_bub_ms const &p, int erot, tripoint_bub_ms const &orig )
{
    tripoint_rel_ms const p_sm( p - orig.xy() );
    tripoint_rel_ms const rd = p_sm.rotate( erot, {SEEX * 2, SEEY * 2} );
    return rd + orig.xy();
}

constexpr int floor_retval_offset = 10000; // workaround for menu retval autoassign when retval == -1

int _choose_elevator_destz( map &here, tripoint_bub_ms const &examp,
                            tripoint_abs_omt const &this_omt,
                            tripoint_bub_ms const &sm_orig )
{
    if( here.world() == nullptr || here.world()->overmaps() == nullptr ) {
        return 0;
    }
    overmapbuffer &omb = *here.world()->overmaps();
    struct floor_entry {
        int retval = 0;
        bool enabled = true;
        std::string name;
    };
    std::vector<floor_entry> entries;
    for( int z = OVERMAP_HEIGHT; z >= -OVERMAP_DEPTH; z-- ) {
        tripoint_abs_omt const that_omt( this_omt.xy(), z );
        tripoint_bub_ms const zp =
            _rotate_point_sm( { examp.xy(), z}, _get_rot_delta( omb, this_omt, that_omt ),
                              sm_orig );

        if( here.ter( zp )->has_examine( iexamine::elevator ) ) {
            std::string const omt_name = omb.ter_existing( that_omt )->get_name(
                                             om_vision_level::full );
            std::string const name = string_format(
                                         "%i %s%s", z, omt_name, z == examp.z() ? _( " (this floor)" ) : std::string() );
            entries.push_back( { z + floor_retval_offset, z != examp.z(), name } );
        }
    }
    const std::string title = _( "Select destination floor" );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( entries.size() );
    for( const floor_entry &entry : entries ) {
        options.push_back( {
            std::to_string( entry.retval - floor_retval_offset ), entry.name, entry.enabled
        } );
    }
    const int chosen = ccb::internal::iexamine_split::query_menu_index(
                           here.world(), "iexamine::elevator_floor", title, std::move( options ), true );
    if( chosen < 0 || static_cast<size_t>( chosen ) >= entries.size() ) {
        return -1;
    }
    return entries[chosen].retval;
}

struct elevator_vehicles {
    bool blocking = false;
    std::vector<vehicle *> v;
};

elevator_vehicles _get_vehicles_on_elevator( map &here,
        std::vector<tripoint_bub_ms> const &elevator )
{
    std::vector<vehicle *> ret;
    VehicleList const vehs = here.get_vehicles();
    for( wrapped_vehicle const &v : vehs ) {
        bool inbounds = true;
        bool can_block = false;
        for( const vpart_reference &vp : v.v->get_all_parts() ) {
            tripoint_bub_ms const p = tripoint_bub_ms( v.pos ) + vp.part().precalc[0];
            auto const eit = std::find( elevator.cbegin(), elevator.cend(), p );
            inbounds &= eit != elevator.cend();
            if( !inbounds ) {
                break;
            }
            can_block = true;
        }
        if( inbounds ) {
            ret.emplace_back( v.v );
        } else if( can_block ) {
            return { true, { v.v } };
        }
    }

    return { false, ret };
}
} // namespace

void iexamine::elevator( Character &you, const tripoint_bub_ms &examp )
{
    if( you.world() == nullptr || you.world()->active_map_context() == nullptr ||
        you.world()->overmaps() == nullptr || you.world()->creatures() == nullptr ) {
        return;
    }
    map &here = you.world()->current_map();
    tripoint_abs_ms const old_abs_pos = you.pos_abs();
    tripoint_abs_omt const this_omt = project_to<coords::omt>( here.get_abs( examp ) );
    tripoint_bub_ms const sm_orig = here.get_bub( project_to<coords::ms>( this_omt ) );
    std::vector<tripoint_bub_ms> this_elevator;

    for( tripoint_bub_ms const &pos : closest_points_first( examp, SEEX - 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_ELEVATOR, pos ) ) {
            this_elevator.emplace_back( pos );
        }
    }

    auto const uit = std::find( this_elevator.cbegin(), this_elevator.cend(), you.pos_bub() );
    if( uit == this_elevator.cend() ) {
        const std::string msg = _( "You must stand inside the elevator to use it." );
        ccb::sim::messages::push( you.world(), m_info, "%s", msg );
        return;
    }

    elevator_vehicles const vehs = _get_vehicles_on_elevator( here, this_elevator );
    if( vehs.blocking ) {
        const std::string msg = string_format( _( "The %s is blocking the elevator" ),
                                               vehs.v.front()->name );
        ccb::sim::messages::push( you.world(), m_info, "%s", msg );
        return;
    }

    int const movez = _choose_elevator_destz( here, examp, this_omt, sm_orig ) - floor_retval_offset;
    if( movez < -OVERMAP_DEPTH ) {
        return;
    }

    tripoint_abs_omt const that_omt( this_omt.xy(), movez );
    const ccb::sim::scripting::DomainCallbackPoint elevator_position = {
        "bub_ms", tripoint_rel_ms( examp.x(), examp.y(), examp.z() )
    };
    const ccb::sim::scripting::DomainCallbackPoint elevator_destination = {
        "abs_omt", tripoint_rel_ms( that_omt.x(), that_omt.y(), that_omt.z() )
    };
    if( !ccb::sim::scripting::domain_script_port( you.world() ).allow_native_elevator_use(
            you, elevator_position, elevator_destination ) ) {
        return;
    }
    overmapbuffer &omb = ( here.world() && here.world()->overmaps() )
                         ? *here.world()->overmaps()
                         : *you.world()->overmaps();
    int const erot = _get_rot_delta( omb, this_omt, that_omt );
    std::vector<tripoint_bub_ms> that_elevator;
    std::transform( this_elevator.begin(), this_elevator.end(), std::back_inserter( that_elevator ),
    [&erot, &sm_orig, &movez]( tripoint_bub_ms const & p ) {
        return _rotate_point_sm( { p.xy(), movez}, erot, sm_orig );
    } );

    creature_tracker &creatures = *you.world()->creatures();
    // first find critters in the destination elevator and move them out of the way
    for( Creature &critter : creatures.all_creatures() ) {
        tripoint_bub_ms const cr_pos = critter.pos_bub();
        auto const eit = std::find( that_elevator.cbegin(), that_elevator.cend(), cr_pos );
        if( eit != that_elevator.cend() ) {
            for( const tripoint_bub_ms &candidate : closest_points_first( *eit, 10 ) ) {
                if( !here.has_flag( ter_furn_flag::TFLAG_ELEVATOR, candidate ) &&
                    here.passable_through( candidate ) &&
                    creatures.creature_at( candidate ) == nullptr ) {
                    critter.setpos( here, candidate );
                    break;
                }
            }
        }
    }

    const auto move_item = [&]( map_stack & items, const tripoint_bub_ms & src,
    const tripoint_bub_ms & dest ) {
        for( auto it = items.begin(); it != items.end(); ) {
            here.add_item_or_charges( dest, *it );
            it = here.i_rem( src, it );
        }
    };

    // move along every item in the elevator
    for( decltype( this_elevator )::size_type i = 0; i < this_elevator.size(); i++ ) {
        tripoint_bub_ms const &src = tripoint_bub_ms( this_elevator[i] );
        map_stack items = here.i_at( src );
        move_item( items, src, tripoint_bub_ms( that_elevator[i] ) );
    }

    // move along all creatures on the elevator
    for( Creature &critter : creatures.all_creatures() ) {
        auto const eit = std::find( this_elevator.cbegin(), this_elevator.cend(), critter.pos_bub() );
        if( eit != this_elevator.cend() ) {
            critter.setpos( here, that_elevator[ std::distance( this_elevator.cbegin(), eit ) ] );
        }
    }

    for( vehicle *v : vehs.v ) {
        tripoint_bub_ms const p = _rotate_point_sm( { v->pos_bub( here ).xy(), movez},
            erot,
            sm_orig );
        ccb::domains::maps::displace_vehicle( here,  *v, p - v->pos_bub( here ) );
        ccb::domains::vehicles::kinematics::turn( *(v),  erot * 90_degrees );
        v->face = tileray( v->turn_dir );
        ccb::domains::vehicles::topology::precalc_mounts( *(v),  0, v->turn_dir, v->pivot_anchor[0] );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    if( &you == &you.world()->player() ) {
        ccb::domains::game::vertical_shift( *you.world(), movez );
        ccb::domains::game::update_map( *you.world(), you, true );
        cata_event_dispatch::avatar_moves( old_abs_pos, you, here );
    }
}

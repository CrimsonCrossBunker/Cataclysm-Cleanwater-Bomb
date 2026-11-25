#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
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
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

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
            int ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                std::vector<ccb::core::ui_prompt_option> options;
                options.reserve( entries.size() );
                for( const menu_entry &entry : entries ) {
                    options.push_back( {
                        entry.retval,
                        std::to_string( entry.retval ),
                        entry.label,
                        entry.enabled
                    } );
                }
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::atm", menu_text, options, true ) ) {
                    for( const menu_entry &entry : entries ) {
                        if( entry.enabled && entry.retval == *chosen ) {
                            ret = *chosen;
                            break;
                        }
                    }
                }
            } else {
                uilist amenu;
                amenu.selected = menu_selected;
                amenu.text = menu_text;
                for( const menu_entry &entry : entries ) {
                    amenu.addentry( entry.retval, entry.enabled, -1, entry.label );
                }
                amenu.query();
                uistate.iexamine_atm_selected = amenu.selected;
                ret = amenu.ret;
            }
            return ret < 0 ? cancel : static_cast<atm_options>( ret );
        }

        //! Reset and repopulate the menu; with a fair bit of work this could be more efficient.
        void reset( const bool clear = true ) {
            const int card_count   = you.amount_of( itype_cash_card );
            const int charge_count = card_count ? you.charges_of( itype_cash_card ) : 0;

            if( clear ) {
                entries.clear();
            }

            menu_selected = uistate.iexamine_atm_selected;
            menu_text = string_format( _( "Welcome to the C.C.B.o.t.T. ATM.  What would you like to do?\n"
                                          "Your current balance is: %s" ),
                                       format_money( you.cash ) );

            if( you.cash >= 1000 ) {
                add_choice( purchase_card, _( "Purchase cash card?" ) );
            } else {
                add_info( purchase_card, _( "You need $10.00 in your account to purchase a card." ) );
            }

            if( card_count && you.cash > 0 ) {
                add_choice( withdraw_money, _( "Withdraw Money" ) );
            } else if( you.cash > 0 ) {
                add_info( withdraw_money, _( "You need a cash card before you can withdraw money!" ) );
            } else if( you.cash < 0 ) {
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
        static int prompt_for_amount( const char *const msg, const int max ) {
            int amount = max;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                const std::string prompt_msg = string_format( msg, max );
                const std::optional<double> val = ccb::core::try_headless_number_input(
                                                      "iexamine::atm_amount", prompt_msg, static_cast<double>( amount ) );
                if( !val || !std::isfinite( *val ) || *val < 0.0 ||
                    *val > static_cast<double>( INT_MAX ) ) {
                    return 0;
                }
                amount = static_cast<int>( *val );
            } else {
                query_int( amount, true, msg, max );
            }
            return clamp( amount, 0, max );
        }

        //!Get a new cash card. $10.00 fine.
        bool do_purchase_card() {
            const char *prompt =
                _( "This will automatically deduct $10.00 from your bank account.  Continue?" );

            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "iexamine::atm_purchase_card", prompt );
            if( ans ? !*ans : !query_yn( prompt ) ) {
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
                if( !ccb::core::try_headless_notify_popup( "iexamine::atm_deposit_no_card", msg ) ) {
                    popup( msg );
                } else {
                    add_msg( m_info, msg );
                }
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
                    "Withdraw how much?  Max: %d cents.  (0 to cancel) ", you.cash ), you.cash );

            if( !amount ) {
                return false;
            }

            you.assign_activity( atm_activity_actor( withdraw_money, amount ) );
            return true;
        }

        //!Deposit pre-Cataclysm currency and receive equivalent amount minus fees on a card.
        bool do_exchange_cash() {
            const std::string prompt_msg = _( "Exchange all paper bills and coins in inventory?" );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "iexamine::atm_exchange_cash", prompt_msg );
            if( ans ? !*ans : !query_yn( prompt_msg ) ) {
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
        int menu_selected = 0;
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
int _get_rot_delta( tripoint_abs_omt const &this_omt, tripoint_abs_omt const &that_omt )
{
    om_direction::type const this_dir = overmap_buffer.ter( that_omt )->get_dir();
    om_direction::type const that_dir = overmap_buffer.ter( this_omt )->get_dir();
    int const diff = static_cast<int>( this_dir ) - static_cast<int>( that_dir );
    return diff >= 0 ? diff : 4 + diff;
}

tripoint_bub_ms _rotate_point_sm( tripoint_bub_ms const &p, int erot, tripoint_bub_ms const &orig )
{
    tripoint_rel_ms const p_sm( p - orig.xy() );
    tripoint_rel_ms const rd = p_sm.rotate( erot, {SEEX * 2, SEEY * 2} );
    return rd + orig.xy();
}

constexpr int uilist_positive = 10000; // workaround for uilist retval autoassign when retval == -1

int _choose_elevator_destz( tripoint_bub_ms const &examp, tripoint_abs_omt const &this_omt,
                            tripoint_bub_ms const &sm_orig )
{
    map &here = get_map();
    struct floor_entry {
        int retval = 0;
        bool enabled = true;
        std::string name;
    };
    std::vector<floor_entry> entries;
    for( int z = OVERMAP_HEIGHT; z >= -OVERMAP_DEPTH; z-- ) {
        tripoint_abs_omt const that_omt( this_omt.xy(), z );
        tripoint_bub_ms const zp =
            _rotate_point_sm( { examp.xy(), z}, _get_rot_delta( this_omt, that_omt ),
                              sm_orig );

        if( here.ter( zp )->has_examine( iexamine::elevator ) ) {
            std::string const omt_name = overmap_buffer.ter_existing( that_omt )->get_name(
                                             om_vision_level::full );
            std::string const name = string_format(
                                         "%i %s%s", z, omt_name, z == examp.z() ? _( " (this floor)" ) : std::string() );
            entries.push_back( { z + uilist_positive, z != examp.z(), name } );
        }
    }
    const std::string title = _( "Select destination floor" );
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const floor_entry &entry : entries ) {
            options.push_back( {
                entry.retval,
                std::to_string( entry.retval - uilist_positive ),
                entry.name,
                entry.enabled
            } );
        }
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::elevator_floor", title, options, true ) ) {
            for( const floor_entry &entry : entries ) {
                if( entry.enabled && entry.retval == *chosen ) {
                    return *chosen;
                }
            }
        }
        return UILIST_CANCEL;
    }
    uilist choice;
    choice.title = title;
    for( const floor_entry &entry : entries ) {
        choice.addentry( entry.retval, entry.enabled, MENU_AUTOASSIGN, entry.name );
    }
    choice.query();
    return choice.ret;
}

struct elevator_vehicles {
    bool blocking = false;
    std::vector<vehicle *> v;
};

elevator_vehicles _get_vehicles_on_elevator( std::vector<tripoint_bub_ms> const &elevator )
{
    std::vector<vehicle *> ret;
    VehicleList const vehs = get_map().get_vehicles();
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
    map &here = get_map();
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
        if( !ccb::core::try_headless_notify_popup( "iexamine::elevator_stand_inside", msg ) ) {
            popup( msg );
        } else {
            add_msg( m_info, msg );
        }
        return;
    }

    elevator_vehicles const vehs = _get_vehicles_on_elevator( this_elevator );
    if( vehs.blocking ) {
        const std::string msg = string_format( _( "The %s is blocking the elevator" ),
                                               vehs.v.front()->name );
        if( !ccb::core::try_headless_notify_popup( "iexamine::elevator_blocked", msg ) ) {
            popup( "%s", msg );
        } else {
            add_msg( m_info, "%s", msg );
        }
        return;
    }

    int const movez = _choose_elevator_destz( examp, this_omt, sm_orig ) - uilist_positive;
    if( movez < -OVERMAP_DEPTH ) {
        return;
    }

    tripoint_abs_omt const that_omt( this_omt.xy(), movez );
    const cata::lua_platform::native_callback_point elevator_position = {
        "bub_ms", tripoint_rel_ms( examp.x(), examp.y(), examp.z() )
    };
    const cata::lua_platform::native_callback_point elevator_destination = {
        "abs_omt", tripoint_rel_ms( that_omt.x(), that_omt.y(), that_omt.z() )
    };
    if( !cata::lua_platform::allow_native_elevator_use(
            you, elevator_position, elevator_destination ) ) {
        return;
    }
    int const erot = _get_rot_delta( this_omt, that_omt );
    std::vector<tripoint_bub_ms> that_elevator;
    std::transform( this_elevator.begin(), this_elevator.end(), std::back_inserter( that_elevator ),
    [&erot, &sm_orig, &movez]( tripoint_bub_ms const & p ) {
        return _rotate_point_sm( { p.xy(), movez}, erot, sm_orig );
    } );

    creature_tracker &creatures = get_creature_tracker();
    // first find critters in the destination elevator and move them out of the way
    for( Creature &critter : g->all_creatures() ) {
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
    for( Creature &critter : g->all_creatures() ) {
        auto const eit = std::find( this_elevator.cbegin(), this_elevator.cend(), critter.pos_bub() );
        if( eit != this_elevator.cend() ) {
            critter.setpos( here, that_elevator[ std::distance( this_elevator.cbegin(), eit ) ] );
        }
    }

    for( vehicle *v : vehs.v ) {
        tripoint_bub_ms const p = _rotate_point_sm( { v->pos_bub( here ).xy(), movez},
            erot,
            sm_orig );
        here.displace_vehicle( *v, p - v->pos_bub( here ) );
        v->turn( erot * 90_degrees );
        v->face = tileray( v->turn_dir );
        v->precalc_mounts( 0, v->turn_dir, v->pivot_anchor[0] );
    }
    here.rebuild_vehicle_level_caches();
    if( you.is_avatar() ) {
        g->vertical_shift( movez );
        g->update_map( you, true );
        cata_event_dispatch::avatar_moves( old_abs_pos, *you.as_avatar(), here );
    }
}

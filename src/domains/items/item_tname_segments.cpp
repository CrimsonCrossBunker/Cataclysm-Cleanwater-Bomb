#include "domains/items/item_tname_internal.h"

#include "domains/systems/enum_bitset.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const flag_id json_flag_HINT_THE_LOCATION( "HINT_THE_LOCATION" );
static const flag_id json_flag_LOCATION_PRECISE_CLOSEST_CITY( "LOCATION_PRECISE_CLOSEST_CITY" );

static const itype_id itype_disassembly( "disassembly" );

static const skill_id skill_survival( "survival" );

using segment_bitset = tname::segment_bitset;

namespace ccb::internal::item_tname_split
{

std::string faults( item const &it, unsigned int /* quantity */,
                    segment_bitset const &/* segments */ )
{
    std::string damtext;
    // add first prefix if item has a fault that defines a prefix (prioritize?)
    for( const fault_id &f : it.faults ) {
        const std::string prefix = f->item_prefix();
        if( !prefix.empty() ) {
            damtext = prefix + " ";
            break;
        }
    }

    return damtext;
}

std::string faults_suffix( item const &it, unsigned int /* quantity */,
                           segment_bitset const &/* segments */ )
{
    std::string text;
    for( const fault_id &f : it.faults ) {
        const std::string suffix = f->item_suffix();
        if( !suffix.empty() ) {
            text = "(" + suffix + ") ";
            break;
        }
    }
    // remove excess space, add one space before the string
    if( !text.empty() ) {
        text.pop_back();
        const std::string ret = " " + text;
        return ret;
    } else {
        return "";
    }
}

std::string dirt_symbol( item const &it, unsigned int /* quantity */,
                         segment_bitset const &/* segments */ )
{
    return ccb::domains::items::dirt_symbol( it );
}

std::string overheat_symbol( item const &it, unsigned int /* quantity */,
                             segment_bitset const &/* segments */ )
{
    return ccb::domains::items::overheat_symbol( it );
}

std::string pre_asterisk( item const &it, unsigned int /* quantity */,
                          segment_bitset const &/* segments */ )
{
    if( it.is_favorite &&
        options_manager::get_option<std::string>( DynamicDataLoader::get_instance().options(),
                "ASTERISK_POSITION" ) == "prefix" ) {
        return _( "* " ); // Display asterisk for favorite items, before item's name
    }
    return {};
}

std::string durability( item const &it, unsigned int /* quantity */,
                        segment_bitset const &/* segments */ )
{
    const std::string item_health_option = options_manager::get_option<std::string>(
            DynamicDataLoader::get_instance().options(), "ITEM_HEALTH" );
    const bool show_bars = item_health_option == "both" || item_health_option == "bars";
    if( !it.is_null() &&
        ( it.damage() != 0 || ( it.degradation() > 0 && it.degradation() >= it.max_damage() / 5 ) ||
          ( show_bars && it.is_armor() ) ) ) {
        return ccb::domains::items::durability_indicator( it );
    }
    return {};
}

std::string wheel_diameter( item const &it, unsigned int /* quantity */,
                            segment_bitset const &/* segments */ )
{
    if( ccb::domains::items::is_wheel( it ) && it.type->wheel->diameter > 0 ) {
        return string_format( pgettext( "vehicle adjective", "%d\" " ), it.type->wheel->diameter );
    }
    return {};
}

std::string burn( item const &it, unsigned int /* quantity */,
                  segment_bitset const &/* segments */ )
{
    if( !it.made_of_from_type( phase_id::LIQUID ) ) {
        if( it.volume() >= 1_liter && it.burnt * 125_ml >= it.volume() ) {
            return pgettext( "burnt adjective", "badly burnt " );
        }
        if( it.burnt > 0 ) {
            return pgettext( "burnt adjective", "burnt " );
        }
    }
    return {};
}

std::string custom_item_prefix( item const &it, unsigned int /* quantity */,
                                segment_bitset const &/* segments */ )
{
    std::string prefix;
    for( const flag_id &f : ccb::domains::items::get_prefix_flags( it ) ) {
        prefix += f->item_prefix().translated();
    }
    return prefix;
}

std::string custom_item_suffix( item const &it, unsigned int /* quantity */,
                                segment_bitset const &/* segments */ )
{
    std::string suffix;
    for( const flag_id &f : ccb::domains::items::get_suffix_flags( it ) ) {
        suffix.insert( 0, f->item_suffix().translated() );
    }
    return suffix;
}

std::string label( item const &it, unsigned int quantity, segment_bitset const &segments )
{
    if( !it.is_craft() ) {
        return ccb::domains::items::label( it,  quantity, segments[tname::segments::VARIANT],
                                           ( segments & tname::tname_conditional ) == tname::tname_conditional,
                                           segments[tname::segments::CORPSE] );
    }
    return {};
}

std::string mods( item const &it, unsigned int /* quantity */,
                  segment_bitset const &/* segments */ )
{
    int amt = 0;
    if( it.is_armor() && ccb::domains::items::has_clothing_mod( it ) ) {
        amt++;
    }
    if( ( ( it.is_gun() || it.is_tool() || it.is_magazine() ) &&
          !ccb::domains::items::is_power_armor( it ) ) ||
        it.get_contents().has_additional_pockets() ) {

        for( const item *mod : it.is_gun() ? ccb::domains::items::gunmods( it ) :
             ccb::domains::items::toolmods( it ) ) {
            if( !it.type->gun || !it.type->gun->built_in_mods.count( mod->typeId() ) ||
                !it.type->gun->default_mods.count( mod->typeId() ) ) {
                amt++;
            }
        }
        amt += it.get_contents().get_added_pockets().size();
    }
    if( amt > 0 ) {
        return string_format( "+%d", amt );
    }
    return {};
}

std::string craft( item const &it, unsigned int /* quantity */,
                   segment_bitset const &/* segments */ )
{
    if( it.is_craft() ) {
        std::string maintext;
        if( it.typeId() == itype_disassembly ) {
            maintext = string_format( _( "in progress disassembly of %s" ),
                                      ccb::domains::items::get_making( it ).result_name() );
        } else {
            maintext = string_format( _( "in progress %s" ),
                                      ccb::domains::items::get_making( it ).result_name() );
        }
        if( it.charges > 1 ) {
            maintext += string_format( " (%d)", it.charges );
        }
        int effective_counter = it.item_counter;
        const time_point pstart = ccb::domains::items::get_passive_started_at( it );
        const time_point saved_ready = ccb::domains::items::get_saved_ready_at( it );
        const time_point ready = saved_ready != calendar::before_time_starts
                                 ? saved_ready : ccb::domains::items::get_ready_at( it );
        const int start_counter = ccb::domains::items::get_passive_start_counter( it );
        const int end_counter = ccb::domains::items::get_passive_end_counter( it );
        if( pstart != calendar::before_time_starts && ready > pstart && end_counter > start_counter ) {
            // Freeze projection at pause time so a stalled craft does not
            // keep ticking up.
            const time_point pause_start = ccb::domains::items::get_pause_started_at( it );
            const ccb::sim::WorldRuntime *const rt =
                pause_start == calendar::before_time_starts ? tname_world_or_legacy( it ) : nullptr;
            const time_point eff_now = pause_start != calendar::before_time_starts
                                       ? pause_start
                                       : ( rt != nullptr ? calendar::now( *rt ) : calendar::turn_zero );
            const time_duration step_dur = ready - pstart;
            time_duration elapsed = eff_now - pstart;
            if( elapsed < 0_seconds ) {
                elapsed = 0_seconds;
            }
            if( elapsed > step_dur ) {
                elapsed = step_dur;
            }
            const int64_t step_dur_moves = std::max( static_cast<int64_t>( 1 ),
                                           to_moves<int64_t>( step_dur ) );
            const double fraction = static_cast<double>( to_moves<int64_t>( elapsed ) ) / step_dur_moves;
            const int projected = static_cast<int>( std::round( start_counter +
                                                    fraction * ( end_counter - start_counter ) ) );
            effective_counter = std::max( effective_counter, projected );
        }
        const int percent_progress = effective_counter / 100000;
        return string_format( "%s (%d%%)", maintext, percent_progress );
    }
    return {};
}

std::string wbl_mark( item const &it, unsigned int /* quantity */,
                      segment_bitset const &/* segments */ )
{
    std::vector<const item_pocket *> pkts = ccb::domains::items::get_container_pockets( it );
    bool wl = false;
    bool bl = false;
    bool player_wbl = false;
    for( item_pocket const *pkt : pkts ) {
        bool const wl_ = !pkt->settings.get_item_whitelist().empty() ||
                         !pkt->settings.get_category_whitelist().empty();
        bool const bl_ = !pkt->settings.get_item_blacklist().empty() ||
                         !pkt->settings.get_category_blacklist().empty();
        player_wbl |= ( wl_ || bl_ ) && pkt->settings.was_edited();
        wl |= wl_;
        bl |= bl_;
    }
    return
        wl || bl ? colorize( "⁺", player_wbl ? c_light_gray : c_dark_gray ) : std::string();
}

std::string contents( item const &it, unsigned int /* quantity */,
                      segment_bitset const &segments )
{
    item_contents const &contents = it.get_contents();
    if( item::aggregate_t aggi = ccb::domains::items::aggregated_contents( it );
        segments[tname::segments::CONTENTS_FULL] && aggi ) {

        const item &contents_item = *aggi.header;
        const unsigned aggi_count = contents_item.count_by_charges() && contents_item.charges > 1
                                    ? contents_item.charges
                                    : aggi.count;
        const unsigned total_count = contents_item.count_by_charges() && contents_item.charges > 1
                                     ? contents_item.charges
                                     : contents.num_item_stacks();

        // without full contents for nested items to prevent excessively long names
        segment_bitset abrev( aggi.info.bits );
        abrev.set( tname::segments::CONTENTS_FULL, false );
        abrev.set( tname::segments::CONTENTS_ABREV, aggi_count == 1 );
        abrev.set( tname::segments::CATEGORY,
                   abrev[tname::segments::CATEGORY] && !abrev[tname::segments::TYPE] );
        std::string const contents_tname = contents_item.tname( aggi_count, abrev );
        const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( contents_item );
        const Character *const viewer = ( rt != nullptr && rt->primary_avatar() != nullptr )
                                        ? &rt->player() : nullptr;
        std::string const ctnc = abrev[tname::segments::CATEGORY]
                                 ? contents_tname
                                 : colorize( contents_tname,
                                             ccb::domains::items::color_in_inventory( contents_item, viewer ) );

        // Don't append an item count for single items, or items that are ammo-exclusive
        // (eg: quivers), as they format their own counts.
        if( total_count > 1 && it.ammo_types().empty() ) {
            if( total_count == aggi_count ) {
                return string_format(
                           segments[tname::segments::CONTENTS_COUNT]
                           //~ [container item name] " > [count or volume or weight or length (depending on type)] [type]"
                           ? npgettext( "item name", " > %1$s %2$s", " > %1$s %2$s", total_count )
                           : " > %2$s",
                           contents_item.type->item_measure_prefix( total_count ),
                           ctnc );
            }
            return string_format(
                       segments[tname::segments::CONTENTS_COUNT]
                       //~ [container item name] " > [count] [type] / [total] items"
                       ? npgettext( "item name", " > %1$zd %2$s / %3$zd item", " > %1$zd %2$s / %3$zd items", total_count )
                       : " > %2$s",
                       aggi_count, ctnc, total_count );
        }
        return string_format( " > %1$s", ctnc );

    } else if( segments[tname::segments::CONTENTS_ABREV] && !contents.empty_container() &&
               contents.num_item_stacks() != 0 ) {
        std::string const suffix =
            segments[tname::segments::CONTENTS_COUNT]
            ? npgettext( "item name",
                         //~ [container item name] " > [count] item"
                         " > %1$zd item", " > %1$zd items", contents.num_item_stacks() )
            : _( " > items" );
        return string_format( suffix, contents.num_item_stacks() );
    }
    return {};
}

std::string food_traits( item const &it, unsigned int /* quantity */,
                         segment_bitset const &/* segments */ )
{
    if( it.is_food() ) {
        const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it );
        if( rt == nullptr || rt->primary_avatar() == nullptr ) {
            return {};
        }
        const Character &u = rt->u();
        if( it.has_flag( flag_HIDDEN_POISON ) &&
            ccb::domains::character::get_greater_skill_or_knowledge_level( u,
                    skill_survival ) >= 3 ) {
            return _( " (poisonous)" );
        } else if( it.has_flag( flag_HIDDEN_HALLU ) &&
                   ccb::domains::character::get_greater_skill_or_knowledge_level( u,
                           skill_survival ) >= 5 ) {
            return _( " (hallucinogenic)" );
        }
    }
    return {};
}

std::string location_hint( item const &it, unsigned int /* quantity */,
                           segment_bitset const &/* segments */ )
{
    if( it.has_flag( json_flag_HINT_THE_LOCATION ) && it.has_var( "spawn_location" ) ) {
        tripoint_abs_omt loc( coords::project_to<coords::omt>(
                                  it.get_var( "spawn_location", tripoint_abs_ms::zero ) ) );
        const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it );
        if( rt == nullptr || rt->primary_avatar() == nullptr ) {
            return {};
        }
        tripoint_abs_omt player_loc( coords::project_to<coords::omt>(
                                         rt->u().pos_abs() ) );
        int dist = rl_dist( player_loc, loc );
        if( dist < 1 ) {
            return _( " (from here)" );
        } else if( dist < 6 ) {
            return _( " (from nearby)" );
        } else if( dist < 30 ) {
            return _( " (from this area)" );
        }
        return _( " (from far away)" );
    }
    return {};
}

std::string location_closest_city( item const &it, unsigned int /* quantity */,
                                   segment_bitset const &/* segments */ )
{
    if( it.has_flag( json_flag_LOCATION_PRECISE_CLOSEST_CITY ) ) {
        const tripoint_abs_ms map_pos_ms = it.get_var( "spawn_location", tripoint_abs_ms::invalid );
        city_reference closest_city = city_reference::invalid;
        if( !map_pos_ms.is_invalid() ) {
            const tripoint_abs_omt map_pos_omt = project_to<coords::omt>( map_pos_ms );
            const tripoint_abs_sm map_pos = project_to<coords::sm>( map_pos_omt );
            if( const ccb::sim::WorldRuntime *const rt = tname_world_or_legacy( it ) ) {
                if( rt->overmaps() != nullptr ) {
                    closest_city = rt->overmaps()->closest_city( map_pos );
                }
            }
        }
        if( closest_city.city != nullptr ) {
            return string_format( ", %s", closest_city.city->name );
        }
    }
    return {};
}

std::string ethereal( item const &it, unsigned int /* quantity */,
                      segment_bitset const &/* segments */ )
{
    if( it.ethereal ) {
        const time_duration turns = time_duration::from_turns(
                                        std::lround( it.get_var( "ethereal", 0.0 ) ) );
        return string_format( _( " (%s)" ), to_string( tname_world_or_legacy( it ), turns, true ) );
    }
    return {};
}

std::string food_status( item const &it, unsigned int /* quantity */,
                         segment_bitset const &/* segments */ )
{
    std::string tagtext;
    if( ccb::domains::items::goes_bad( it ) || it.is_food() ) {
        if( it.has_own_flag( flag_DIRTY ) ) {
            tagtext += _( " (dirty)" );
        } else if( ccb::domains::items::rotten( it ) ) {
            tagtext += _( " (rotten)" );
        } else if( it.has_flag( flag_MUSHY ) ) {
            tagtext += _( " (mushy)" );
        } else if( ccb::domains::items::is_going_bad( it ) ) {
            tagtext += _( " (old)" );
        } else if( ccb::domains::items::is_fresh( it ) ) {
            tagtext += _( " (fresh)" );
        }
    }
    return tagtext;
}

std::string food_irradiated( item const &it, unsigned int /* quantity */,
                             segment_bitset const &/* segments */ )
{
    if( ccb::domains::items::goes_bad( it ) ) {
        if( it.has_own_flag( flag_IRRADIATED ) ) {
            return _( " (irradiated)" );
        }
    }
    return {};
}

std::string temperature( item const &it, unsigned int /* quantity */,
                         segment_bitset const &/* segments */ )
{
    std::string ret;
    if( ccb::domains::items::has_temperature( it ) ) {
        if( it.has_flag( flag_HOT ) ) {
            ret = _( " (hot)" );
        }
        if( it.has_flag( flag_COLD ) ) {
            ret = _( " (cold)" );
        }
        if( it.has_flag( flag_FROZEN ) ) {
            ret += _( " (frozen)" );
        } else if( it.has_flag( flag_MELTS ) ) {
            ret += _( " (melted)" ); // he melted
        }
    }
    return ret;
}

} // namespace ccb::internal::item_tname_split

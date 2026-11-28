#include "crafting.h"

#include <item_wakeup.h>

#define MP_ENABLED
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "activity_liquid_handling.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "mp_client_conn.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "craft_reservation_search.h"
#include "crafting_enums.h"
#include "creature.h"
#include "debug.h"
#include "disassembly.h"
#include "dialogue.h"
#include "enum_traits.h"
#include "enums.h"
#include "faction.h"
#include "finite_water.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_pocket.h"
#include "item_location.h"
#include "item_uid.h"
#include "itype.h"
#include "iuse.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "mapdata.h"
#include "messages.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "safe_reference.h"
#include "item_unload.h"
#include "mp_inventory_activity.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
#endif

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"

namespace ccb::internal::crafting_split
{

// Per-binding checks ask only whether one source exists, so two slots would both pass
// against a single remaining one.  Only an aggregate over the multiset compares counts.
static bool provider_type_is_liquid( const itype_id &type )
{
    return !type.is_null() && type.is_valid() &&
           item::find_type( type )->phase == phase_id::LIQUID;
}

// Merge classes are re-derived rather than frozen: two providers distinct when they were
// bound can converge later, at which point the gate offers one entry where the craft
// holds two bindings.
static bool liquid_classes_hold( const item &craft,
                                 const std::vector < provider_candidate > &admitted )
{
    // One provider may back several bindings, so occupancy is counted per uid.
    std::set < int64_t > bound_uids;
    // Bindings sharing a slot are one demand; distinct slots need distinct classes.
    std::set < std::pair < itype_id, int>> slots;
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        if( b.kind == craft_reservation::provider_kind::item ) {
            bound_uids.insert( b.provider_uid );
        } else if( b.kind == craft_reservation::provider_kind::environment &&
                   provider_type_is_liquid( b.pseudo_type ) ) {
            slots.emplace( b.pseudo_type, b.occurrence_slot );
        }
    }
    // Classing a shoreline costs a stacks_with call per pair of water tiles, which no
    // craft should pay for holding no liquid at all.
    if( bound_uids.empty() && slots.empty() ) {
        return true;
    }

    std::vector < std::vector < const provider_candidate *>> classes;
    for( const provider_candidate &cand : admitted ) {
        const item *as_item = candidate_item( cand );
        if( as_item == nullptr || !as_item->made_of( phase_id::LIQUID ) ) {
            continue;
        }
        const auto same = std::find_if( classes.begin(), classes.end(),
        [&cand]( const std::vector < const provider_candidate * > &cls ) {
            return candidate_merges_with( cand, *cls.front() );
        } );
        if( same == classes.end() ) {
            classes.push_back( { &cand } );
        } else {
            same->push_back( &cand );
        }
    }
    std::vector < bool > occupied( classes.size(), false );

    for( const int64_t uid : bound_uids ) {
        for( size_t c = 0; c < classes.size(); ++c ) {
            const bool mine = std::any_of( classes[c].begin(), classes[c].end(),
            [uid]( const provider_candidate * member ) {
                return member->provider_uid == uid;
            } );
            if( !mine ) {
                continue;
            }
            if( occupied[c] ) {
                return false;
            }
            occupied[c] = true;
            break;
        }
    }

    for( const std::pair < itype_id, int > &slot : slots ) {
        bool placed = false;
        for( size_t c = 0; c < classes.size() && !placed; ++c ) {
            if( occupied[c] ) {
                continue;
            }
            placed = std::any_of( classes[c].begin(), classes[c].end(),
            [&slot]( const provider_candidate * member ) {
                return member->pseudo_type == slot.first;
            } );
            occupied[c] = occupied[c] || placed;
        }
        if( !placed ) {
            return false;
        }
    }
    return true;
}

static bool abstract_capacity_holds( const item &craft, const step_source_context &src,
                                     const std::vector < provider_candidate > &admitted )
{
    // Slots are distinct per multiset, so counting them counts the demand.
    std::map < std::tuple < quality_id, int>, std::set<int >> intrinsic_quality_slots;
    std::map < itype_id, std::set < int>> intrinsic_tool_slots;
    std::map < itype_id, std::set < int>> environment_slots;

    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        if( b.kind == craft_reservation::provider_kind::intrinsic ) {
            if( b.req == craft_reservation::requirement_kind::quality ) {
                intrinsic_quality_slots[ { b.qual, b.level } ].insert( b.occurrence_slot );
            } else {
                intrinsic_tool_slots[b.tool_type].insert( b.occurrence_slot );
            }
        } else if( b.kind == craft_reservation::provider_kind::environment &&
                   !provider_type_is_liquid( b.pseudo_type ) ) {
            // Liquid rows stack in the inventory, so their capacity is counted by class.
            environment_slots[b.pseudo_type].insert( b.occurrence_slot );
        }
    }

    for( const auto &[key, slots] : intrinsic_quality_slots ) {
        const auto &[qual, level] = key;
        if( src.present_char == nullptr ||
            !ccb::domains::character::has_intrinsic_quality( *(src.present_char),  qual, level,
                    static_cast < int >( slots.size() ) ) ) {
            return false;
        }
    }

    for( const auto &[type, slots] : intrinsic_tool_slots ) {
        if( src.present_char == nullptr ) {
            return false;
        }
        if( intrinsic_exposure( *src.present_char, type ) < static_cast < int >( slots.size() ) ) {
            return false;
        }
    }

    for( const auto &[type, slots] : environment_slots ) {
        int available = 0;
        for( const provider_candidate &cand : admitted ) {
            if( cand.kind == craft_reservation::provider_kind::environment &&
                cand.pseudo_type == type ) {
                ++available;
            }
        }
        if( available < static_cast < int >( slots.size() ) ) {
            return false;
        }
    }

    return liquid_classes_hold( craft, admitted );
}

// Validate every established binding, then bind any group not yet covered.  Idempotent.
acquire_outcome reserve_step_resources( item &craft, const item_location &loc,
                                        time_point now )
{
    if( !craft.is_craft() ) {
        return acquire_outcome::ok;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    const int idx = ccb::domains::items::get_current_step( craft );
    if( !rec.has_steps() || idx < 0 || idx >= static_cast < int >( rec.steps().size() ) ) {
        return acquire_outcome::ok;
    }
    const std::vector < craft_reservation::binding > requests =
        step_binding_requests( craft, rec, idx );
    if( requests.empty() ) {
        // No providers to bind, but a grounded step still claims the tile it sits on.
        // Only the initial lease is written here.  A lapsed one is left lapsed and
        // refreshed by a tick that reaches its end, or a step paused for charges would
        // mint itself another hour on every check and never expire.
        const bool no_lease = ccb::domains::items::get_reservation_expiry( craft ) == calendar::before_time_starts;
        ccb::domains::items::set_reserved_tile( craft,  craft_site_tile( loc ) );
        if( ccb::domains::items::get_reserved_tile( craft ) ) {
            ccb::domains::items::reservation_owner_token( craft );
            if( no_lease ) {
                ccb::domains::items::set_reservation_expiry( craft,  now + 1_hours );
            }
            get_craft_reservations().rebuild_for_craft( loc );
        }
        return acquire_outcome::ok;
    }

    const step_source_context src = resolve_step_source( craft, loc );
    const std::vector < provider_candidate > admitted = enumerate_admitted_providers( src );

    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        if( !b.established() ) {
            continue;
        }
        switch( b.kind ) {
            case craft_reservation::provider_kind::item: {
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == craft_reservation::provider_kind::item &&
                           c.provider_uid == b.provider_uid;
                } );
                if( found == admitted.end() ) {
                    return acquire_outcome::provider_lost;
                }
                const bool still_qualifies =
                    !found->it->has_flag( flag_ITEM_BROKEN ) &&
                    ( b.req == craft_reservation::requirement_kind::quality
                      ? provider_quality_level( *found->it, b.qual,
                                                src.present_char, true ) >= b.level
                      : found->it->typeId() == b.tool_type );
                if( !still_qualifies ||
                    get_craft_reservations().item_claimed_by_other( b.provider_uid,
                            ccb::domains::items::peek_reservation_owner_token( craft ) ) ) {
                    return acquire_outcome::provider_lost;
                }
                break;
            }
            case craft_reservation::provider_kind::furniture:
            case craft_reservation::provider_kind::terrain: {
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    // Type as well as tile: a furniture definition can keep its id and
                    // change the pseudo tool it supplies.
                    return c.kind == b.kind && c.tile == b.tile && c.furn == b.furn &&
                           c.ter == b.ter && c.pseudo_type == b.pseudo_type;
                } );
                if( found == admitted.end() || !b.tile ||
                    get_craft_reservations().provider_tile_claimed_by_other( *b.tile,
                            ccb::domains::items::peek_reservation_owner_token( craft ) ) ) {
                    return acquire_outcome::provider_lost;
                }
                if( b.req == craft_reservation::requirement_kind::quality &&
                    provider_pseudo_quality( *found, b.qual, src.present_char ) < b.level ) {
                    return acquire_outcome::provider_lost;
                }
                break;
            }
            case craft_reservation::provider_kind::vehicle_part: {
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == craft_reservation::provider_kind::vehicle_part &&
                           c.provider_uid == b.provider_uid &&
                           c.pseudo_type == b.pseudo_type;
                } );
                if( found == admitted.end() ||
                    get_craft_reservations().part_claimed_by_other( b.provider_uid,
                            ccb::domains::items::peek_reservation_owner_token( craft ) ) ) {
                    return acquire_outcome::provider_lost;
                }
                if( b.req == craft_reservation::requirement_kind::quality &&
                    provider_pseudo_quality( *found, b.qual, src.present_char ) < b.level ) {
                    return acquire_outcome::provider_lost;
                }
                break;
            }
            case craft_reservation::provider_kind::environment: {
                // Any source supplying the type will do; the count belongs to the
                // capacity aggregate.
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == craft_reservation::provider_kind::environment &&
                           c.pseudo_type == b.pseudo_type;
                } );
                if( found == admitted.end() ) {
                    return acquire_outcome::provider_lost;
                }
                break;
            }
            case craft_reservation::provider_kind::intrinsic: {
                if( src.present_char == nullptr ||
                    src.present_char->getID() != b.intrinsic_owner ) {
                    return acquire_outcome::provider_lost;
                }
                const bool still_supplies =
                    b.req == craft_reservation::requirement_kind::quality
                    ? ccb::domains::character::has_intrinsic_quality( *(src.present_char),  b.qual, b.level, 1 )
                    : intrinsic_exposure( *src.present_char, b.pseudo_type ) >= 1;
                if( !still_supplies ) {
                    return acquire_outcome::provider_lost;
                }
                break;
            }
            default:
                break;
        }
    }

    if( !abstract_capacity_holds( craft, src, admitted ) ) {
        return acquire_outcome::provider_lost;
    }

    // Distinct within a group, reusable across groups.
    std::map < int, int > covered;
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        ++covered[b.group_index];
    }
    // A group is an OR whose alternatives may demand different counts: the target is the
    // bound alternative's where one exists and the cheapest otherwise, and take_one
    // raises it once the search commits to one.
    std::map < int, int > needed;
    for( const craft_reservation::binding &r : requests ) {
        const int target = std::max( 1, r.group_count );
        const auto seen = needed.find( r.group_index );
        needed[r.group_index] = seen == needed.end() ? target : std::min( seen->second, target );
    }
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        needed[b.group_index] = std::max( 1, b.group_count );
    }

    bool all_covered = true;
    for( const auto &[group, count] : needed ) {
        const auto have = covered.find( group );
        if( have == covered.end() || have->second < count ) {
            all_covered = false;
            break;
        }
    }
    if( all_covered ) {
        // A craft may hold a site lock without holding any binding.
        ccb::domains::items::set_reserved_tile( craft,  craft_site_tile( loc ) );
        if( ccb::domains::items::peek_reservation_owner_token( craft ) != 0 ) {
            get_craft_reservations().rebuild_for_craft( loc );
        }
        return acquire_outcome::ok;
    }

    const std::vector < provider_candidate > available =
        filter_available_for_binding( admitted, craft );
    const std::vector < provider_candidate > bindable =
        collapse_merge_classes( available, ccb::domains::items::get_reservations( craft ), requests, src.present_char );

    const std::vector < candidate_class > classes =
        build_candidate_classes( bindable, available, requests, ccb::domains::items::get_reservations( craft ),
                                 src.present_char );

    selection_context ctx;
    ctx.craft = &craft;
    ctx.src = &src;
    ctx.available = &available;
    ctx.bindable = &bindable;
    ctx.classes = &classes;
    ctx.requests = &requests;
    ctx.pool_feasible = [&craft, &src, &available]( const std::vector < craft_reservation::binding >
    &selected ) {
        return charged_pool_feasible_without( craft, src, available, selected );
    };
    for( const auto &[group, count] : needed ) {
        const int have = covered.count( group ) > 0 ? covered.at( group ) : 0;
        if( have < count ) {
            ctx.groups.emplace_back( group, count - have );
        }
    }
    // Most constrained first, so a group with one option decides before a wide one.
    std::stable_sort( ctx.groups.begin(), ctx.groups.end(),
    [&]( const std::pair < int, int > &a, const std::pair < int, int > &b ) {
        const auto width = [&]( int group ) {
            size_t n = 0;
            for( size_t r = 0; r < requests.size(); ++r ) {
                if( requests[r].group_index == group ) {
                    n += classes_for_request( classes, r ).size();
                }
            }
            return n;
        };
        return width( a.first ) < width( b.first );
    } );

    search_state state;
    state.usage.assign( classes.size(), 0 );
    // Seeded from what the craft holds, so a surviving binding reads as a member already
    // taken rather than as one more the search has to open and pay for.
    for( size_t c = 0; c < classes.size(); ++c ) {
        state.usage[c] = classes[c].held;
    }
    state.selected = ccb::domains::items::get_reservations( craft );
    for( const craft_reservation::binding &b : state.selected ) {
        state.next_abstract_slot = std::max( state.next_abstract_slot, b.occurrence_slot + 1 );
    }
    const uint64_t fingerprint = pool_fingerprint( classes, available, src.present_char );
    if( ccb::domains::items::get_reservation_search_attempts( craft ) >= craft_reservation::search_escalation_cap ) {
        if( ccb::domains::items::get_reservation_pool_fingerprint( craft ) == fingerprint ) {
            // Capped against a world that has not moved: repeating the same traversal
            // every minute would be a permanent stall rather than a permanent pause.
            return acquire_outcome::deferred;
        }
        // The world moved, so the escalation starts over rather than pinning every
        // later search at the largest budget.
        ccb::domains::items::set_reservation_search_attempts( craft,  0 );
    }

    ctx.expansions_left = craft_reservation::search_budget_for_attempt(
                              ccb::domains::items::get_reservation_search_attempts( craft ) );
    const selection_result found = assign_from( ctx, 0, ctx.groups[0].second, state );
    if( found == selection_result::undetermined ) {
        ccb::domains::items::set_reservation_search_attempts( craft, 
            std::min < uint8_t > ( craft_reservation::search_escalation_cap,
                                   ccb::domains::items::get_reservation_search_attempts( craft ) + 1 ) );
        ccb::domains::items::set_reservation_pool_fingerprint( craft,  fingerprint );
        return acquire_outcome::undetermined;
    }
    ccb::domains::items::set_reservation_search_attempts( craft,  0 );
    ccb::domains::items::set_reservation_pool_fingerprint( craft,  0 );
    if( found != selection_result::feasible ) {
        return acquire_outcome::infeasible;
    }
    std::vector < craft_reservation::binding > selected = std::move( state.selected );

    ccb::domains::items::set_reservations( craft,  std::move( selected ) );
    ccb::domains::items::set_reserved_tile( craft,  craft_site_tile( loc ) );
    ccb::domains::items::set_reservation_expiry( craft,  now + 1_hours );
    ccb::domains::items::reservation_owner_token( craft );
    get_craft_reservations().rebuild_for_craft( loc );
    return acquire_outcome::ok;
}

void craft_actualize_alarm( item &craft, time_point now, const item_location &loc )
{
    if( ccb::domains::items::get_alarm_at( craft ) == calendar::before_time_starts ) {
        return;
    }
    // Same-turn collision: ready_check fires next in (kind, when, uid) order
    // and will produce its own distraction.  Suppress redundant alarm.
    if( ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts
        && now >= ccb::domains::items::get_ready_at( craft ) ) {
        ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );
        get_item_wakeups().rebuild_for_item( loc );
        return;
    }
    ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );

    const recipe &rec = ccb::domains::items::get_making( craft );
    const int step_idx = ccb::domains::items::get_current_step( craft );
    const std::string ready_msg = step_idx >= 0 && step_idx < static_cast < int >( rec.steps().size() )
                                  ? compose_unattend_message( craft, rec.steps()[step_idx] )
                                  : string_format( _( "%s is ready." ), rec.result_name() );
    const std::string alarm_msg = string_format( _( "Your timer goes off: %s" ), ready_msg );

    avatar &u = get_avatar();
    if( ccb::domains::items::get_craft_results( craft ).owner_selects_destination && ccb::domains::items::get_crafter_id( craft ) != u.getID() ) {
        Character *owner = resolve_crafter( ccb::domains::items::get_crafter_id( craft ) );
        sounds::sound( owner ? owner->pos_bub() : loc.pos_bub( get_map() ), 16, sounds::sound_t::alarm,
                       _( "beep-beep-beep!" ), false, "tool", "alarm_clock" );
        cata_mp::notify_craft_owner( ccb::domains::items::get_crafter_id( craft ), alarm_msg, true );
        get_item_wakeups().rebuild_for_item( loc );
        return;
    }
    sounds::sound( u.pos_bub(), 16, sounds::sound_t::alarm,
                   _( "beep-beep-beep!" ), false, "tool", "alarm_clock" );
    if( !u.mind().activity.id().is_null() ) {
        g->cancel_activity_or_ignore_query( distraction_type::noise, alarm_msg );
    } else if( !u.has_destination() ) {
        add_msg( m_info, alarm_msg );
    }
    get_item_wakeups().rebuild_for_item( loc );
}

} // namespace ccb::internal::crafting_split

void craft_relocated( const item_location &landed )
{
    if( !landed ) {
        return;
    }
    // Ascend first: a copy re-uids the whole tree, and one caller hands back a location
    // beneath the copied root rather than the root itself.
    item_location root = landed;
    while( root.parent_item() != item_location::nowhere ) {
        root = root.parent_item();
    }

    std::vector < item * > crafts;
    root->visit_items( [&crafts]( item * node, item * ) {
        if( node->is_craft() &&
            ccb::domains::items::get_passive_started_at( *(node) ) != calendar::before_time_starts ) {
            crafts.push_back( node );
        }
        return VisitResponse::NEXT;
    } );
    if( crafts.empty() ) {
        return;
    }

    for( item *craft : crafts ) {
        const item_location craft_loc = craft == root.get_item()
                                        ? root
                                        : item_location( root, craft );
        ccb::domains::items::set_reserved_tile( *(craft),  ccb::internal::crafting_split::craft_site_tile( craft_loc ) );
        // A craft that had nothing to poll for gains a site lock when dropped, and the
        // lease needs a poll to refresh it.
        if( ccb::domains::items::get_reserved_tile( *(craft) ) &&
            ccb::domains::items::get_env_check_at( *(craft) ) == calendar::before_time_starts ) {
            ccb::domains::items::set_env_check_at( *(craft),  calendar::turn + 1_minutes );
        }
        get_item_wakeups().rebuild_for_item( craft_loc );
        if( ccb::domains::items::peek_reservation_owner_token( *(craft) ) != 0 ) {
            get_craft_reservations().rebuild_for_craft( craft_loc );
        }
    }
}

bool craft_available_to( const Character &who, const item_location &workpiece )
{
    const auto occupied = [&]( const Character & other ) {
        return other.getID() != who.getID() &&
               ccb::internal::crafting_split::activity_targets_loc( other, workpiece );
    };
    if( occupied( get_avatar() ) ) {
        return false;
    }
    for( const npc &other : g->all_npcs() ) {
        if( occupied( other ) ) {
            return false;
        }
    }
    return true;
}

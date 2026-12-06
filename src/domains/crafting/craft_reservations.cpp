#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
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

#include "activities/activity_actor_definitions.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/items/inventory_transaction.h"
#include "domains/items/item_wakeup.h"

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

static bool validate_established_bindings(
    const ccb::sim::WorldRuntime *const rt, const item &craft, const step_source_context &src,
    const std::vector<provider_candidate> &admitted )
{
    const craft_reservation_index *const idx = try_get_craft_reservations( rt );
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
                    return false;
                }
                const bool still_qualifies =
                    !found->it->has_flag( flag_ITEM_BROKEN ) &&
                    ( b.req == craft_reservation::requirement_kind::quality
                      ? provider_quality_level( *found->it, b.qual, src.present_char, true ) >= b.level
                      : found->it->typeId() == b.tool_type );
                if( !still_qualifies ||
                    ( idx != nullptr && idx->item_claimed_by_other(
                          b.provider_uid, ccb::domains::items::peek_reservation_owner_token( craft ) ) ) ) {
                    return false;
                }
                break;
            }
            case craft_reservation::provider_kind::furniture:
            case craft_reservation::provider_kind::terrain: {
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == b.kind && c.tile == b.tile && c.furn == b.furn &&
                           c.ter == b.ter && c.pseudo_type == b.pseudo_type;
                } );
                if( found == admitted.end() || !b.tile ||
                    ( idx != nullptr && idx->provider_tile_claimed_by_other(
                          *b.tile, ccb::domains::items::peek_reservation_owner_token( craft ) ) ) ) {
                    return false;
                }
                if( b.req == craft_reservation::requirement_kind::quality &&
                    provider_pseudo_quality( *found, b.qual, src.present_char ) < b.level ) {
                    return false;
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
                    ( idx != nullptr && idx->part_claimed_by_other(
                          b.provider_uid, ccb::domains::items::peek_reservation_owner_token( craft ) ) ) ) {
                    return false;
                }
                if( b.req == craft_reservation::requirement_kind::quality &&
                    provider_pseudo_quality( *found, b.qual, src.present_char ) < b.level ) {
                    return false;
                }
                break;
            }
            case craft_reservation::provider_kind::environment: {
                const auto found = std::find_if( admitted.begin(), admitted.end(),
                [&b]( const provider_candidate & c ) {
                    return c.kind == craft_reservation::provider_kind::environment &&
                           c.pseudo_type == b.pseudo_type;
                } );
                if( found == admitted.end() ) {
                    return false;
                }
                break;
            }
            case craft_reservation::provider_kind::intrinsic: {
                if( src.present_char == nullptr ||
                    src.present_char->getID() != b.intrinsic_owner ) {
                    return false;
                }
                const bool still_supplies =
                    b.req == craft_reservation::requirement_kind::quality
                    ? ccb::domains::character::has_intrinsic_quality( *src.present_char, b.qual, b.level, 1 )
                    : intrinsic_exposure( *src.present_char, b.pseudo_type ) >= 1;
                if( !still_supplies ) {
                    return false;
                }
                break;
            }
            default:
                break;
        }
    }
    return true;
}

static bool compute_binding_coverage(
    const item &craft,
    const std::vector<craft_reservation::binding> &requests,
    std::map<int, int> &covered,
    std::map<int, int> &needed )
{
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        ++covered[b.group_index];
    }
    for( const craft_reservation::binding &r : requests ) {
        const int target = std::max( 1, r.group_count );
        const auto seen = needed.find( r.group_index );
        needed[r.group_index] = seen == needed.end() ? target : std::min( seen->second, target );
    }
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        needed[b.group_index] = std::max( 1, b.group_count );
    }
    for( const auto &[group, count] : needed ) {
        const auto have = covered.find( group );
        if( have == covered.end() || have->second < count ) {
            return false;
        }
    }
    return true;
}

// Validate every established binding, then bind any group not yet covered.  Idempotent.
acquire_outcome reserve_step_resources( ccb::sim::WorldRuntime *rt, item &craft,
                                        const item_location &loc, time_point now )
{
    if( !craft.is_craft() ) {
        return acquire_outcome::ok;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    const int idx = ccb::domains::items::get_current_step( craft );
    if( !rec.has_steps() || idx < 0 || idx >= static_cast<int>( rec.steps().size() ) ) {
        return acquire_outcome::ok;
    }
    if( rt == nullptr ) {
        rt = loc.world();
    }
    const std::vector<craft_reservation::binding> requests =
        step_binding_requests( craft, rec, idx );
    if( requests.empty() ) {
        const bool no_lease = ccb::domains::items::get_reservation_expiry( craft ) == calendar::before_time_starts;
        ccb::domains::items::set_reserved_tile( craft, craft_site_tile( loc ) );
        if( ccb::domains::items::get_reserved_tile( craft ) ) {
            ccb::domains::items::reservation_owner_token( craft );
            if( no_lease ) {
                ccb::domains::items::set_reservation_expiry( craft, now + 1_hours );
            }
            if( rt != nullptr ) {
                get_craft_reservations( *rt ).rebuild_for_craft( loc );
            }
        }
        return acquire_outcome::ok;
    }

    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return acquire_outcome::provider_lost;
    }
    map &here = rt->current_map();
    const step_source_context src = resolve_step_source( rt, craft, loc );
    const std::vector<provider_candidate> admitted = enumerate_admitted_providers( here, src );

    ccb::sim::items::InventoryTransaction tx;
    tx.add_precheck( "established_bindings", [&]() {
        return validate_established_bindings( rt, craft, src, admitted );
    } );
    tx.add_precheck( "abstract_capacity", [&]() {
        return abstract_capacity_holds( craft, src, admitted );
    } );
    if( !tx.precheck().ok ) {
        return acquire_outcome::provider_lost;
    }

    std::map<int, int> covered;
    std::map<int, int> needed;
    if( compute_binding_coverage( craft, requests, covered, needed ) ) {
        ccb::domains::items::set_reserved_tile( craft, craft_site_tile( loc ) );
        if( ccb::domains::items::peek_reservation_owner_token( craft ) != 0 ) {
            get_craft_reservations( *rt ).rebuild_for_craft( loc );
        }
        return acquire_outcome::ok;
    }

    const std::vector<provider_candidate> available =
        filter_available_for_binding( rt, admitted, craft );
    const std::vector<provider_candidate> bindable =
        collapse_merge_classes( available, ccb::domains::items::get_reservations( craft ), requests, src.present_char );
    const std::vector<candidate_class> classes =
        build_candidate_classes( bindable, available, requests, ccb::domains::items::get_reservations( craft ),
                                 src.present_char );

    selection_context ctx;
    ctx.craft = &craft;
    ctx.src = &src;
    ctx.available = &available;
    ctx.bindable = &bindable;
    ctx.classes = &classes;
    ctx.requests = &requests;
    ctx.pool_feasible = [&here, &craft, &src, &available](
    const std::vector<craft_reservation::binding> &selected ) {
        return charged_pool_feasible_without( here, craft, src, available, selected );
    };
    for( const auto &[group, count] : needed ) {
        const int have = covered.count( group ) > 0 ? covered.at( group ) : 0;
        if( have < count ) {
            ctx.groups.emplace_back( group, count - have );
        }
    }
    std::stable_sort( ctx.groups.begin(), ctx.groups.end(),
    [&]( const std::pair<int, int> &a, const std::pair<int, int> &b ) {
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
    for( size_t c = 0; c < classes.size(); ++c ) {
        state.usage[c] = classes[c].held;
    }
    state.selected = ccb::domains::items::get_reservations( craft );
    for( const craft_reservation::binding &b : state.selected ) {
        state.next_abstract_slot = std::max( state.next_abstract_slot, b.occurrence_slot + 1 );
    }
    const uint64_t fingerprint = pool_fingerprint( classes, available, src.present_char, here );
    if( ccb::domains::items::get_reservation_search_attempts( craft ) >= craft_reservation::search_escalation_cap ) {
        if( ccb::domains::items::get_reservation_pool_fingerprint( craft ) == fingerprint ) {
            return acquire_outcome::deferred;
        }
        ccb::domains::items::set_reservation_search_attempts( craft, 0 );
    }

    ctx.expansions_left = craft_reservation::search_budget_for_attempt(
                              ccb::domains::items::get_reservation_search_attempts( craft ) );
    const selection_result found = assign_from( ctx, 0, ctx.groups[0].second, state );
    if( found == selection_result::undetermined ) {
        ccb::domains::items::set_reservation_search_attempts(
            craft,
            std::min<uint8_t>( craft_reservation::search_escalation_cap,
                               ccb::domains::items::get_reservation_search_attempts( craft ) + 1 ) );
        ccb::domains::items::set_reservation_pool_fingerprint( craft, fingerprint );
        return acquire_outcome::undetermined;
    }
    ccb::domains::items::set_reservation_search_attempts( craft, 0 );
    ccb::domains::items::set_reservation_pool_fingerprint( craft, 0 );
    if( found != selection_result::feasible ) {
        return acquire_outcome::infeasible;
    }

    tx.add_commit_step( "commit_step_reservations", [&]() {
        ccb::domains::items::set_reservations( craft, std::move( state.selected ) );
        ccb::domains::items::set_reserved_tile( craft, craft_site_tile( loc ) );
        ccb::domains::items::set_reservation_expiry( craft, now + 1_hours );
        ccb::domains::items::reservation_owner_token( craft );
        get_craft_reservations( *rt ).rebuild_for_craft( loc );
        return true;
    }, nullptr );
    tx.commit();
    return acquire_outcome::ok;
}

void craft_actualize_alarm( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc )
{
    if( ccb::domains::items::get_alarm_at( craft ) == calendar::before_time_starts ) {
        return;
    }
    if( rt == nullptr ) {
        rt = loc.world();
    }
    if( rt == nullptr ) {
        return;
    }
    // Same-turn collision: ready_check fires next in (kind, when, uid) order
    // and will produce its own distraction.  Suppress redundant alarm.
    if( ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts
        && now >= ccb::domains::items::get_ready_at( craft ) ) {
        ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );
        rt->item_wakeups()->rebuild_for_item( loc );
        return;
    }
    ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );

    const recipe &rec = ccb::domains::items::get_making( craft );
    const int step_idx = ccb::domains::items::get_current_step( craft );
    const std::string ready_msg = step_idx >= 0 && step_idx < static_cast < int >( rec.steps().size() )
                                  ? compose_unattend_message( craft, rec.steps()[step_idx] )
                                  : string_format( _( "%s is ready." ), rec.result_name() );
    const std::string alarm_msg = string_format( _( "Your timer goes off: %s" ), ready_msg );

    Character &u = rt->u();
    if( ccb::domains::items::get_craft_results( craft ).owner_selects_destination && ccb::domains::items::get_crafter_id( craft ) != u.getID() ) {
        Character *owner = resolve_crafter( rt, ccb::domains::items::get_crafter_id( craft ) );
        const tripoint_bub_ms sound_pos = owner ? owner->pos_bub() :
                                          ( rt->active_map_context() != nullptr ? loc.pos_bub( rt->current_map() ) : u.pos_bub() );
        sounds::sound( rt, sound_pos, 16, sounds::sound_t::alarm,
                       _( "beep-beep-beep!" ), false, "tool", "alarm_clock" );
        if( rt->mp_hooks() != nullptr ) {
            rt->mp_hooks()->notify_craft_owner(
                *rt, ccb::domains::items::get_crafter_id( craft ).get_value(), alarm_msg, true );
        }
        rt->item_wakeups()->rebuild_for_item( loc );
        return;
    }
    sounds::sound( u.world(), u.pos_bub(), 16, sounds::sound_t::alarm,
                   _( "beep-beep-beep!" ), false, "tool", "alarm_clock" );
    if( !u.mind().activity.id().is_null() ) {
        ccb::domains::game::cancel_activity_or_ignore_query( *rt, distraction_type::noise, alarm_msg );
    } else if( !u.has_destination() ) {
        ccb::sim::messages::push( u.world(),  m_info, alarm_msg );
    }
    rt->item_wakeups()->rebuild_for_item( loc );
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

    ccb::sim::WorldRuntime *const rt_ptr = landed.world();
    if( rt_ptr == nullptr ) {
        return;
    }
    ccb::sim::WorldRuntime &rt = *rt_ptr;
    for( item *craft : crafts ) {
        const item_location craft_loc = craft == root.get_item()
                                        ? root
                                        : item_location( root, craft );
        ccb::domains::items::set_reserved_tile( *( craft ),
                                                ccb::internal::crafting_split::craft_site_tile( craft_loc ) );
        // A craft that had nothing to poll for gains a site lock when dropped, and the
        // lease needs a poll to refresh it.
        if( ccb::domains::items::get_reserved_tile( *( craft ) ) &&
            ccb::domains::items::get_env_check_at( *( craft ) ) == calendar::before_time_starts ) {
            ccb::domains::items::set_env_check_at( *( craft ),  calendar::now( rt ) + 1_minutes );
        }
        rt.item_wakeups()->rebuild_for_item( craft_loc );
        if( ccb::domains::items::peek_reservation_owner_token( *( craft ) ) != 0 ) {
            get_craft_reservations( rt ).rebuild_for_craft( craft_loc );
        }
    }
}

bool craft_available_to( const Character &who, const item_location &workpiece )
{
    if( who.world() == nullptr ) {
        return true;
    }
    const ccb::sim::WorldRuntime &rt = *who.world();
    const auto occupied = [&]( const Character & other ) {
        return other.getID() != who.getID() &&
               ccb::internal::crafting_split::activity_targets_loc( other, workpiece );
    };
    if( occupied( rt.u() ) ) {
        return false;
    }
    if( rt.creatures() != nullptr ) {
        for( const npc &other : rt.creatures()->all_npcs() ) {
            if( occupied( other ) ) {
                return false;
            }
        }
    }
    return true;
}

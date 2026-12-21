#include "domains/items/ammo.h"  // IWYU pragma: associated

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const character_modifier_id character_modifier_reloading_move_mod( "reloading_move_mod" );
static const skill_id skill_gun( "gun" );

int ccb::domains::character::ammo_count_for( const Character &char_self,  const item_location &gun )
{
    int ret = item::INFINITE_CHARGES;
    if( !gun || !gun->is_gun() ) {
        return ret;
    }

    int required = ccb::domains::items::ammo_required( *(gun) );

    if( required > 0 ) {
        int total_ammo = 0;
        total_ammo += gun->ammo_remaining( );

        bool has_mag = ccb::domains::items::magazine_integral( *(gun) );

        const auto found_ammo = ccb::domains::character::find_ammo( char_self,  *gun, true, -1 );
        int loose_ammo = 0;
        for( const item_location &ammo : found_ammo ) {
            if( ammo->is_magazine() ) {
                has_mag = true;
                total_ammo += ammo->ammo_remaining( );
            } else if( ammo->is_ammo() ) {
                loose_ammo += ammo->charges;
            }
        }

        if( has_mag ) {
            total_ammo += loose_ammo;
        }

        ret = std::min( ret, total_ammo / required );
    }

    units::energy energy_drain = ccb::domains::items::get_gun_energy_drain( *(gun) );
    if( energy_drain > 0_kJ ) {
        ret = std::min( ret, static_cast<int>( ccb::domains::items::energy_remaining( *(gun),  (&char_self) ) / energy_drain ) );
    }

    return ret;
}

bool ccb::domains::character::can_reload( const Character &char_self,  const item &it, const item *ammo )
{
    if( ammo && !ccb::domains::items::can_reload_with( it,  *ammo, false ) ) {
        return false;
    }

    if( ccb::domains::items::is_ammo_belt( it ) ) {
        const std::optional<itype_id> &linkage = it.type->magazine->linkage;
        if( linkage && !char_self.has_charges( *linkage, 1 ) ) {
            return false;
        }
    }

    return true;
}

bool Character::list_ammo( const item_location &base, std::vector<item::reload_option> &ammo_list,
                           bool empty, bool per_well_targets ) const
{
    // pocket_index < 0 -> first-compatible-well fallback in item::reload.
    struct opt_entry {
        item_location loc;
        int pocket_index;
    };
    std::vector<opt_entry> opts;

    auto append_owner_options = [&opts, per_well_targets]( const item_location & owner ) {
        opts.push_back( { owner, -1 } );
        if( per_well_targets ) {
            int idx = 0;
            for( const item_pocket *p : ccb::domains::items::get_pockets( *(owner), 
            []( const item_pocket & ) {
            return true;
        } ) ) {
                if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                    opts.push_back( { owner, idx } );
                    if( const item *mag = p->magazine_current() ) {
                        opts.push_back( { item_location( owner, const_cast<item *>( mag ) ), -1 } );
                    }
                }
                ++idx;
            }
        } else if( ccb::domains::items::magazine_current( *(owner) ) ) {
            opts.push_back( { item_location( owner, const_cast<item *>( ccb::domains::items::magazine_current( *(owner) ) ) ), -1 } );
        }
    };

    append_owner_options( base );
    for( const item *mod : ccb::domains::items::gunmods( *(base) ) ) {
        item_location mod_loc( base, const_cast<item *>( mod ) );
        append_owner_options( mod_loc );
    }

    bool ammo_match_found = false;
    int ammo_search_range = is_mounted() ? -1 : 1;
    for( opt_entry &entry : opts ) {
        item_location &p = entry.loc;
        // For per-well entries, filter compatibility against that specific
        // pocket so magazines that fit a sibling well do not leak through.
        const item_pocket *targeted_well = nullptr;
        bool chamber_well_seen = false;
        if( entry.pocket_index >= 0 ) {
            int idx = 0;
            for( const item_pocket *pp : ccb::domains::items::get_pockets( *( p ),  []( const item_pocket & ) {
            return true;
        } ) ) {
                if( idx == entry.pocket_index ) {
                    if( pp->is_type( pocket_type::MAGAZINE_WELL ) ) {
                        targeted_well = pp;
                    }
                    break;
                }
                if( pp->is_type( pocket_type::MAGAZINE_WELL ) ) {
                    chamber_well_seen = true;
                }
                ++idx;
            }
        }
        for( item_location &ammo : ccb::domains::character::find_ammo( *this,  *p, empty,
                ammo_search_range ) ) {
            const bool chamber_loose = targeted_well != nullptr && !chamber_well_seen &&
                                       p->is_gun() && ammo->is_ammo() &&
                                       ccb::domains::items::chamber_reload_space( *p ) > 0 &&
                                       p->ammo_types().count( ammo->ammo_type() ) != 0;
            const bool well_accepts = targeted_well != nullptr
                                      ? ( targeted_well->can_reload_with( *ammo, false ) || chamber_loose )
                                      : p.can_reload_with( ammo, false );
            if( well_accepts ) {
                // Record that there's a matching ammo type,
                // even if something is preventing reloading at the moment.
                ammo_match_found = true;
            } else if( ( ammo->has_flag( flag_SPEEDLOADER ) || ammo->has_flag( flag_SPEEDLOADER_CLIP ) ) &&
                       ccb::domains::items::allows_speedloader( *(p),  ammo->typeId() ) && ammo->ammo_remaining( ) > 1 &&
                       p->ammo_remaining( ) < 1 ) {
                // Again, this is "are they compatible", later check handles "can we do it now".
                ammo_match_found = p.can_reload_with( ammo, false );
            }
            const bool emit = targeted_well != nullptr
                              ? ( targeted_well->can_reload_with( *ammo, true ) || chamber_loose )
                              : ccb::domains::character::can_reload( *this,  *p, ammo.get_item() );
            if( emit ) {
                ammo_list.emplace_back( this, p, std::move( ammo ), entry.pocket_index );
            }
        }
    }
    return ammo_match_found;
}

int ccb::domains::character::item_reload_cost( const Character &char_self,  const item &it, const item &ammo, int qty )
{
    if( ammo.is_ammo() || ccb::domains::items::is_frozen_liquid( ammo ) || ammo.made_of_from_type( phase_id::LIQUID ) ) {
        qty = std::max( std::min( ammo.charges, qty ), 1 );
    } else if( ccb::domains::items::is_ammo_container( ammo ) ) {
        int min_clamp = 0;
        // find the first ammo in the container to get its charges
        ammo.visit_items( [&min_clamp]( const item * it, item * ) {
            if( it->is_ammo() ) {
                min_clamp = it->charges;
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );

        qty = clamp( qty, min_clamp, 1 );
    } else {
        // Handle everything else as magazines
        qty = 1;
    }

    // No base cost for handling ammo - that's already included in obtain cost
    // We have the ammo in our hands right now
    int mv = ccb::domains::character::item_handling_cost( char_self,  ammo, true, 0, qty );

    if( ammo.has_flag( flag_MAG_BULKY ) ) {
        mv *= 1.5; // bulky magazines take longer to insert
    }

    if( !it.is_gun() && !it.is_magazine() ) {
        return mv + 100; // reload a tool or sealable container
    }

    /** @EFFECT_GUN decreases the time taken to reload a magazine */
    /** @EFFECT_PISTOL decreases time taken to reload a pistol */
    /** @EFFECT_SMG decreases time taken to reload an SMG */
    /** @EFFECT_RIFLE decreases time taken to reload a rifle */
    /** @EFFECT_SHOTGUN decreases time taken to reload a shotgun */
    /** @EFFECT_LAUNCHER decreases time taken to reload a launcher */

    int cost = 0;
    if( it.is_gun() ) {
        cost = ccb::domains::items::get_reload_time( it ) * qty;
    } else if( it.type->magazine ) {
        cost = it.type->magazine->reload_time * qty;
    } else {
        cost = ccb::domains::items::obtain_cost( it,  ammo );
    }

    skill_id sk = it.is_gun() ? it.type->gun->skill_used : skill_gun;
    mv += cost / ( 1.0f + std::min( char_self.get_skill_level( sk ) * 0.1f, 1.0f ) );

    if( it.has_flag( flag_STR_RELOAD ) ) {
        /** @EFFECT_STR reduces reload time of some weapons */
        mv -= char_self.get_str() * 20;
    }

    mv = std::max( static_cast<int>( std::round( mv * ccb::domains::character::get_modifier( char_self, 
                                         character_modifier_reloading_move_mod ) ) ), 25 );

    return char_self.calculate_by_enchantment( mv, enchant_vals::mod::RELOADING_SPEED );
}

std::vector<item_location> ccb::domains::character::find_reloadables( Character &char_self )
{
    std::vector<item_location> reloadables;

    char_self.visit_items( [&char_self, &reloadables]( item * node, item * ) {
        if( ccb::domains::items::is_reloadable( *(node) ) ) {
            reloadables.emplace_back( char_self, node );
        }
        return VisitResponse::NEXT;
    } );
    return reloadables;
}

hint_rating ccb::domains::character::rate_action_reload( const Character &char_self,  const item &it )
{
    if( !ccb::domains::items::is_reloadable( it ) ) {
        return hint_rating::cant;
    }

    return ccb::domains::character::can_reload( char_self,  it ) ? hint_rating::good : hint_rating::iffy;
}

hint_rating ccb::domains::character::rate_action_unload( const Character & /*char_self*/, const item &it )
{
    if( it.is_container() && !it.empty() &&
        ccb::domains::items::can_unload( it ) ) {
        return hint_rating::good;
    }

    if( it.has_flag( flag_NO_UNLOAD ) ) {
        return hint_rating::cant;
    }

    if( !ccb::domains::items::magazines_current( it ).empty() ) {
        return hint_rating::good;
    }

    for( const item *e : ccb::domains::items::gunmods( it ) ) {
        if( ( e->is_gun() && !e->has_flag( flag_NO_UNLOAD ) &&
              ( !ccb::domains::items::magazines_current( *( e ) ).empty() || e->ammo_remaining( ) > 0 ||
                ccb::domains::items::casings_count( *( e ) ) > 0 ||
                ccb::domains::items::has_chamber_round( *( e ) ) ||
                ccb::domains::items::has_spent_chamber_casing( *( e ) ) ) ) ||
            ( e->has_flag( flag_BRASS_CATCHER ) && !ccb::domains::items::is_container_empty( *( e ) ) ) ) {
            return hint_rating::good;
        }
    }

    if( it.ammo_types().empty() ) {
        return hint_rating::cant;
    }

    if( it.ammo_remaining( ) > 0 || ccb::domains::items::casings_count( it ) > 0 ||
        ccb::domains::items::has_chamber_round( it ) ||
        ccb::domains::items::has_spent_chamber_casing( it ) ) {
        return hint_rating::good;
    }

    return hint_rating::iffy;
}

hint_rating ccb::domains::character::rate_action_insert( const Character &char_self,  const item_location &loc )
{
    if( ccb::domains::items::will_spill_if_unsealed( *(loc) ) && loc.where() != item_location::type::map  &&
        !char_self.is_wielding( *loc ) ) {
        return hint_rating::cant;
    }
    return hint_rating::good;
}

namespace
{

struct sim_reload_target {
    enum class kind_t { well, loaded_mag, integral_magazine };
    item_location target;
    item_location owner;
    int pocket_index = -1;
    kind_t kind = kind_t::loaded_mag;
};

void append_sim_reload_targets( std::vector<sim_reload_target> &opts, const item_location &owner )
{
    static const auto pocket_filter = []( const item_pocket & ) {
        return true;
    };
    const bool multimag = ccb::domains::items::uses_firing_requirements( *owner );
    const size_t before = opts.size();
    int idx = 0;
    for( const item_pocket *p : ccb::domains::items::get_pockets( *owner, pocket_filter ) ) {
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            opts.push_back( { owner, owner, idx, sim_reload_target::kind_t::well } );
            if( const item *mag = p->magazine_current() ) {
                opts.push_back( { item_location( owner, const_cast<item *>( mag ) ), owner, -1,
                                  sim_reload_target::kind_t::loaded_mag } );
            }
        } else if( multimag && p->is_type( pocket_type::MAGAZINE ) &&
                   p->get_pocket_data() != nullptr &&
                   !p->get_pocket_data()->ammo_restriction.empty() ) {
            opts.push_back( { owner, owner, idx, sim_reload_target::kind_t::integral_magazine } );
        }
        ++idx;
    }
    if( opts.size() == before ) {
        opts.push_back( { owner, owner, -1, sim_reload_target::kind_t::loaded_mag } );
    }
}

bool sim_reload_target_accepts( const sim_reload_target &rt, const item_location &ammo )
{
    if( rt.kind == sim_reload_target::kind_t::well ||
        rt.kind == sim_reload_target::kind_t::integral_magazine ) {
        if( !rt.owner.can_reload_with( ammo, true ) ) {
            return false;
        }
        int idx = 0;
        for( const item_pocket *p : ccb::domains::items::get_pockets( *rt.owner,
        []( const item_pocket & ) {
            return true;
        } ) ) {
            if( idx == rt.pocket_index ) {
                if( rt.kind == sim_reload_target::kind_t::well ) {
                    if( !p->is_type( pocket_type::MAGAZINE_WELL ) ) {
                        return false;
                    }
                    if( p->can_reload_with( *ammo, true ) ) {
                        return true;
                    }
                    return rt.owner->is_gun() && ammo->is_ammo() &&
                           ccb::domains::items::chamber_reload_space( *rt.owner ) > 0 &&
                           rt.owner->ammo_types().count( ammo->ammo_type() ) != 0;
                }
                return p->is_type( pocket_type::MAGAZINE ) &&
                       ccb::domains::items::can_reload_integral_with_chamber(
                           *rt.owner, *p, *ammo, true );
            }
            ++idx;
        }
        return false;
    }
    return rt.target.can_reload_with( ammo, true );
}

bool sim_target_matches_candidate( const sim_reload_target &rt, const item_location &cand )
{
    if( cand->has_flag( flag_SPEEDLOADER ) &&
        ccb::domains::items::allows_speedloader( *rt.target, cand->typeId() ) &&
        cand->ammo_remaining() > 1 && rt.target->ammo_remaining() < 1 &&
        rt.target.can_reload_with( cand, true ) ) {
        return true;
    }
    return sim_reload_target_accepts( rt, cand );
}

bool sim_is_reload_candidate( const map &here, const item_location &target,
                              const std::vector<sim_reload_target> &targets,
                              const item_location &loc, const bool empty )
{
    if( !loc || loc.get_item() == target.get_item() || loc.parent_item() == target ) {
        return false;
    }
    if( loc->made_of( phase_id::LIQUID ) && loc.where() == item_location::type::map &&
        !ccb::domains::maps::has_flag_ter_or_furn( here, ter_furn_flag::TFLAG_LIQUIDCONT, loc.pos_bub( here ) ) ) {
        return false;
    }
    if( ccb::domains::items::is_frozen_liquid( *loc ) ) {
        return false;
    }
    if( !empty && loc->is_magazine() && !loc->ammo_remaining() ) {
        return false;
    }
    for( const sim_reload_target &rt : targets ) {
        if( sim_target_matches_candidate( rt, loc ) ) {
            return true;
        }
    }
    return false;
}

void collect_sim_reload_candidates( const map &here, const item_location &target,
                                    const std::vector<sim_reload_target> &targets,
                                    item_location loc, const bool empty,
                                    std::vector<item_location> &out )
{
    if( !loc ) {
        return;
    }
    if( sim_is_reload_candidate( here, target, targets, loc, empty ) ) {
        out.push_back( loc );
    }
    if( !loc->has_flag( flag_NO_UNLOAD ) ) {
        for( item *child : loc->all_items_top( pocket_type::CONTAINER ) ) {
            collect_sim_reload_candidates( here, target, targets, item_location( loc, child ),
                                           empty, out );
        }
    }
}

void collect_sim_reload_context( Character &you, const item_location &loc, const bool empty,
                                 std::vector<sim_reload_target> &targets,
                                 std::vector<item_location> &candidates )
{
    append_sim_reload_targets( targets, loc );
    for( const item *mod : ccb::domains::items::gunmods( *loc ) ) {
        append_sim_reload_targets( targets, item_location( loc, const_cast<item *>( mod ) ) );
    }

    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( item_location weapon = you.get_wielded_item() ) {
        collect_sim_reload_candidates( here, loc, targets, weapon, empty, candidates );
    }
    for( item_location &worn_item : ccb::domains::character::top_items_loc( you ) ) {
        collect_sim_reload_candidates( here, loc, targets, worn_item, empty, candidates );
    }
    for( const tripoint_bub_ms &pos : closest_points_first( you.pos_bub(), 1 ) ) {
        if( you.pos_bub() != pos &&
            !ccb::domains::maps::clear_path( here, you.pos_bub(), pos, rl_dist( you.pos_bub(), pos ), 1, 100 ) ) {
            continue;
        }
        if( ccb::domains::maps::accessible_items( here, pos ) ) {
            for( item *it : ccb::domains::maps::items_at( here, pos ) ) {
                collect_sim_reload_candidates( here, loc, targets,
                                               item_location( map_cursor( here, pos ), it ), empty,
                                               candidates );
            }
        }
    }
    for( vehicle_cursor &cursor : vehicle_selector( here, you.pos_bub( here ), 1 ) ) {
        cursor.visit_items( [&]( item * node, item * parent ) {
            if( parent == nullptr ) {
                collect_sim_reload_candidates( here, loc, targets, item_location( cursor, node ),
                                               empty, candidates );
            }
            return VisitResponse::SKIP;
        } );
    }
}

item::reload_option make_sim_reload_option( Character &you, const sim_reload_target &rt,
        const item_location &selected )
{
    item::reload_option opt( &you, rt.target, selected, rt.pocket_index );
    int count = selected->count_by_charges() ? selected->charges : 1;
    if( selected->has_flag( flag_SPEEDLOADER ) || selected->has_flag( flag_SPEEDLOADER_CLIP ) ) {
        count = selected->ammo_remaining();
    }
    opt.qty( count );
    return opt;
}

std::string reload_target_label( const sim_reload_target &rt )
{
    if( rt.kind == sim_reload_target::kind_t::well ) {
        return string_format( _( "Magazine well (%s)" ), rt.owner->tname() );
    }
    if( rt.kind == sim_reload_target::kind_t::integral_magazine ) {
        return string_format( _( "Integral magazine (%s)" ), rt.owner->tname() );
    }
    return rt.target->tname();
}

} // namespace

namespace ccb::domains::character
{

std::optional<item::reload_option> select_unambiguous_ammo( Character &you,
        const item_location &loc, bool empty );
item::reload_option select_ammo_via_choice_session( Character &you,
        const item_location &loc, bool prompt, bool empty );

std::optional<item::reload_option> select_unambiguous_ammo( Character &you,
        const item_location &loc, const bool empty )
{
    if( !loc ) {
        return std::nullopt;
    }
    std::vector<sim_reload_target> targets;
    std::vector<item_location> candidates;
    collect_sim_reload_context( you, loc, empty, targets, candidates );
    if( candidates.empty() ) {
        return std::nullopt;
    }
    const item_location &selected = candidates.front();
    for( size_t i = 1; i < candidates.size(); ++i ) {
        if( candidates[i].where() != selected.where() ||
            candidates[i].parent_item() != selected.parent_item() ||
            !candidates[i]->stacks_with( *selected ) ) {
            return std::nullopt;
        }
    }
    std::vector<const sim_reload_target *> matches;
    for( const sim_reload_target &rt : targets ) {
        if( sim_reload_target_accepts( rt, selected ) ) {
            matches.push_back( &rt );
        }
    }
    if( matches.size() != 1 ) {
        return std::nullopt;
    }
    return make_sim_reload_option( you, *matches.front(), selected );
}

item::reload_option select_ammo_via_choice_session( Character &you,
        const item_location &loc, const bool prompt, const bool empty )
{
    if( !loc ) {
        return item::reload_option();
    }
    std::vector<sim_reload_target> targets;
    std::vector<item_location> candidates;
    collect_sim_reload_context( you, loc, empty, targets, candidates );
    if( candidates.empty() ) {
        you.add_msg_if_player( m_info, _( "You have nothing to reload." ) );
        return item::reload_option();
    }

    const item_location &first = candidates.front();
    const bool single_source_stack = !prompt && std::all_of( candidates.begin() + 1, candidates.end(),
    [&first]( const item_location & cand ) {
        return cand.where() == first.where() &&
               cand.parent_item() == first.parent_item() &&
               cand->stacks_with( *first );
    } );

    item_location selected = first;
    if( !single_source_stack ) {
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.reserve( candidates.size() );
        for( size_t i = 0; i < candidates.size(); ++i ) {
            opts.push_back( { std::to_string( i ), candidates[i]->display_name(), true } );
        }
        const std::string title = string_format(
                                      ccb::domains::items::is_watertight_container( *loc ) ? _( "Refill %s" ) :
                                      loc->has_flag( flag_RELOAD_AND_SHOOT ) ? _( "Select ammo for %s" ) : _( "Reload %s" ),
                                      loc->display_name() );
        ActiveSelectAmmoContext ammo_ctx{ &you, &loc, prompt, empty, false, {} };
        const ccb::protocol::ChoiceAnswer *ans = nullptr;
        {
            const ccb::sim::ScopedChoiceContext bind_ctx( you.world(), &ammo_ctx );
            ans = ccb::sim::ChoiceSession::query_active(
                      you.world(),
                      ccb::protocol::ChoiceSpec::select_one(
                          "character::select_ammo", title, std::move( opts ), true ) );
        }
        if( ammo_ctx.has_result ) {
            return std::move( ammo_ctx.result );
        }
        if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
            return item::reload_option();
        }
        selected = candidates[*ans->selected_index];
    }

    std::vector<const sim_reload_target *> matches;
    for( const sim_reload_target &rt : targets ) {
        if( sim_target_matches_candidate( rt, selected ) ) {
            matches.push_back( &rt );
        }
    }
    if( matches.empty() ) {
        return item::reload_option();
    }
    const sim_reload_target *chosen_target = matches.front();
    if( matches.size() > 1 ) {
        std::vector<ccb::protocol::ChoiceOption> target_opts;
        target_opts.reserve( matches.size() );
        for( size_t i = 0; i < matches.size(); ++i ) {
            target_opts.push_back( { std::to_string( i ), reload_target_label( *matches[i] ), true } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    you.world(),
                    ccb::protocol::ChoiceSpec::select_one(
                        "character::select_ammo_target",
                        string_format( _( "Reload which destination on %s?" ), loc->display_name() ),
                        std::move( target_opts ), true ) );
        if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
            static_cast<size_t>( *ans->selected_index ) >= matches.size() ) {
            return item::reload_option();
        }
        chosen_target = matches[*ans->selected_index];
    }
    return make_sim_reload_option( you, *chosen_target, selected );
}

} // namespace ccb::domains::character


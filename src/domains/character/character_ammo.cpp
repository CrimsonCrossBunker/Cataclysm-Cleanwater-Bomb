#include "domains/items/ammo.h"  // IWYU pragma: associated

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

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
        if( entry.pocket_index >= 0 ) {
            int idx = 0;
            for( const item_pocket *pp : ccb::domains::items::get_pockets( *(p),  []( const item_pocket & ) {
            return true;
        } ) ) {
                if( idx == entry.pocket_index ) {
                    if( pp->is_type( pocket_type::MAGAZINE_WELL ) ) {
                        targeted_well = pp;
                    }
                    break;
                }
                ++idx;
            }
        }
        for( item_location &ammo : ccb::domains::character::find_ammo( *this,  *p, empty, ammo_search_range ) ) {
            const bool well_accepts = targeted_well != nullptr
                                      ? targeted_well->can_reload_with( *ammo, false )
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
                              ? targeted_well->can_reload_with( *ammo, true )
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
              ( !ccb::domains::items::magazines_current( *(e) ).empty() || e->ammo_remaining( ) > 0 ||
                ccb::domains::items::casings_count( *(e) ) > 0 ) ) ||
            ( e->has_flag( flag_BRASS_CATCHER ) && !ccb::domains::items::is_container_empty( *(e) ) ) ) {
            return hint_rating::good;
        }
    }

    if( it.ammo_types().empty() ) {
        return hint_rating::cant;
    }

    if( it.ammo_remaining( ) > 0 || ccb::domains::items::casings_count( it ) > 0 ) {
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


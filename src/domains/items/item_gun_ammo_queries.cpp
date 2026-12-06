#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/items/ammo.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

static const ammotype ammo_battery( "battery" );

bool ccb::domains::items::has_ammo( const item &item_self )
{
    const item *mag = ccb::domains::items::ammo_identity_mag( item_self );
    if( mag ) {
        return ccb::domains::items::has_ammo( *(mag) );
    }
    // Multimag gun identity is anchored to the projectile pocket; never
    // borrow sibling-pocket ammo (e.g. battery wells) when it is empty.
    if( ccb::domains::items::uses_firing_requirements( item_self ) && item_self.is_gun() ) {
        return false;
    }

    if( item_self.is_ammo() ) {
        return true;
    }

    if( item_self.is_magazine() ) {
        return !item_self.get_contents().empty() && ccb::domains::items::has_ammo( item_self.get_contents().first_ammo() );
    }

    auto mods = item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self );
    for( const item *e : mods ) {
        if( !e->type->mod->ammo_modifier.empty() && ccb::domains::items::has_ammo( *(e) ) ) {
            return true;
        }
    }

    return false;
}

bool ccb::domains::items::has_ammo_data( const item &item_self )
{
    const item *mag = ccb::domains::items::ammo_identity_mag( item_self );
    if( mag ) {
        return ccb::domains::items::has_ammo_data( *(mag) );
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) && item_self.is_gun() ) {
        return false;
    }

    if( item_self.is_ammo() ) {
        return true;
    }

    if( item_self.is_magazine() ) {
        return !item_self.get_contents().empty() && ccb::domains::items::has_ammo_data( item_self.get_contents().first_ammo() );
    }

    auto mods = item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self );
    for( const item *e : mods ) {
        if( !e->type->mod->ammo_modifier.empty() && ccb::domains::items::has_ammo_data( *(e) ) ) {
            return true;
        }
    }

    return false;
}

const itype *ccb::domains::items::ammo_data( const item &item_self )
{
    const item *mag = ccb::domains::items::ammo_identity_mag( item_self );
    if( mag ) {
        return ccb::domains::items::ammo_data( *(mag) );
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) && item_self.is_gun() ) {
        return nullptr;
    }

    if( item_self.is_ammo() ) {
        return item_self.type;
    }

    if( item_self.is_magazine() ) {
        return !item_self.get_contents().empty() ? ccb::domains::items::ammo_data( item_self.get_contents().first_ammo() ) : nullptr;
    }

    auto mods = item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self );
    for( const item *e : mods ) {
        if( !e->type->mod->ammo_modifier.empty() && !e->ammo_current().is_null() &&
            item_controller->has_template( e->ammo_current() ) ) {
            return item_controller->find_template( e->ammo_current() );
        }
    }

    return nullptr;
}

itype_id item::ammo_current() const
{
    const itype *ammo = ccb::domains::items::ammo_data( *this );
    if( ammo ) {
        return ammo->get_id();
    }
    if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        return ammo_default();
    }

    return itype_id::NULL_ID();
}

const item &ccb::domains::items::loaded_ammo( const item &item_self )
{
    const item *mag = ccb::domains::items::ammo_identity_mag( item_self );
    if( mag ) {
        // Integral MAGAZINE primary returns the bare ammo item itself, not
        // a containing magazine; recursing on bare ammo lands at null.
        if( mag->is_ammo() ) {
            return *mag;
        }
        return ccb::domains::items::loaded_ammo( *(mag) );
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) && item_self.is_gun() ) {
        return null_item_reference();
    }

    if( item_self.is_magazine() ) {
        return !item_self.get_contents().empty() ? item_self.get_contents().first_ammo() : null_item_reference();
    }

    auto mods = item_self.is_gun() ? ccb::domains::items::gunmods( item_self ) : ccb::domains::items::toolmods( item_self );
    for( const item *e : mods ) {
        const item &mod_ammo = ccb::domains::items::loaded_ammo( *(e) );
        if( !mod_ammo.is_null() ) {
            return mod_ammo;
        }
    }

    if( item_self.is_gun() && item_self.ammo_remaining( ) != 0 ) {
        return item_self.get_contents().first_ammo();
    }
    return null_item_reference();
}

std::set<ammotype> item::ammo_types( bool conversion ) const
{
    if( conversion ) {
        const std::vector<const item *> &mods = is_gun() ? ccb::domains::items::gunmods( *this ) : ccb::domains::items::toolmods( *this );
        for( const item *e : mods ) {
            if( !e->type->mod->ammo_modifier.empty() ) {
                return e->type->mod->ammo_modifier;
            }
        }
    }

    if( is_gun() ) {
        return type->gun->ammo;
    }

    if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        return type->tool->ammo_id;
    }

    return contents.ammo_types();
}

ammotype item::ammo_type() const
{
    if( is_ammo() ) {
        return type->ammo->type;
    }

    if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        const std::set<ammotype> ammo_type_choices = ammo_types();
        if( !ammo_type_choices.empty() ) {
            return *ammo_type_choices.begin();
        }
    }

    return ammotype::NULL_ID();
}

itype_id item::ammo_default( bool conversion ) const
{
    if( !ammo_types( conversion ).empty() ) {
        itype_id res = ammotype( *ammo_types( conversion ).begin() )->default_ammotype();
        if( !res.is_empty() ) {
            return res;
        }
    }

    return itype_id::NULL_ID();
}

std::string ccb::domains::items::print_ammo( const item &item_self,  ammotype at, const item *gun )
{
    const item *mag = ccb::domains::items::magazine_current( item_self );
    if( mag ) {
        return ccb::domains::items::print_ammo( *(mag),  at, (&item_self) );
    } else if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        return _( "energy" );
    }

    // for magazines if we have a gun in mind display damage as well
    if( item_self.type->magazine ) {
        if( gun ) {
            return enumerate_as_string( item_self.type->magazine->cached_ammos[at],
            [gun]( const itype_id & id ) {
                return string_format( "<info>%s</info>(%d)", id->nname( 1 ),
                                      static_cast<int>( ccb::domains::items::gun_damage( *(gun),  id ).total_damage() ) );
            } );
        } else {
            return enumerate_as_string( item_self.type->magazine->cached_ammos[at],
            []( const itype_id & id ) {
                return string_format( "<info>%s</info>", id->nname( 1 ) );
            } );
        }
    }

    if( item_self.type->gun ) {
        return enumerate_as_string( item_self.type->gun->cached_ammos[at],
        [&item_self]( const itype_id & id ) {
            return string_format( "<info>%s(%d)</info>", id->nname( 1 ),
                                  static_cast<int>( ccb::domains::items::gun_damage( item_self,  id ).total_damage() ) );
        } );
    }

    return "";
}

itype_id ccb::domains::items::common_ammo_default( const item &item_self,  bool conversion )
{
    for( const ammotype &at : item_self.ammo_types( conversion ) ) {
        const item *mag = ccb::domains::items::magazine_current( item_self );
        if( mag && mag->type->magazine->type.count( at ) ) {
            itype_id res = at->default_ammotype();
            if( !res.is_empty() ) {
                return res;
            }
        }
    }
    return itype_id::NULL_ID();
}

std::set<ammo_effect_str_id> ccb::domains::items::ammo_effects( const item &item_self,  bool with_ammo )
{
    if( !item_self.is_gun() ) {
        return std::set<ammo_effect_str_id>();
    }

    std::set<ammo_effect_str_id> res = item_self.type->gun->ammo_effects;
    if( with_ammo && ccb::domains::items::has_ammo( item_self ) ) {
        res.insert( ccb::domains::items::ammo_data( item_self )->ammo->ammo_effects.begin(), ccb::domains::items::ammo_data( item_self )->ammo->ammo_effects.end() );
    }

    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        res.insert( mod->type->gunmod->ammo_effects.begin(), mod->type->gunmod->ammo_effects.end() );
    }

    return res;
}

std::string ccb::domains::items::ammo_sort_name( const item &item_self )
{
    if( item_self.is_magazine() || item_self.is_gun() || item_self.is_tool() ) {
        const std::set<ammotype> &types = item_self.ammo_types();
        if( !types.empty() ) {
            return ammotype( *types.begin() )->name();
        }
    }
    if( item_self.is_ammo() ) {
        return item_self.ammo_type()->name();
    }
    return "";
}

bool ccb::domains::items::magazine_integral( const item &item_self )
{
    return item_self.get_contents().has_pocket_type( pocket_type::MAGAZINE );
}

bool ccb::domains::items::uses_magazine( const item &item_self )
{
    return item_self.get_contents().has_pocket_type( pocket_type::MAGAZINE_WELL );
}

itype_id ccb::domains::items::magazine_default( const item &item_self,  bool conversion )
{
    // consider modded ammo types
    itype_id ammo;
    if( conversion && ( ammo = item_self.ammo_default(), !ammo.is_null() ) ) {
        for( const itype_id &mag : item_self.get_contents().magazine_compatible() ) {
            auto mag_types = mag->magazine->type;
            if( mag_types.find( ammo->ammo->type ) != mag_types.end() ) {
                return mag;
            }
        }
    }

    // otherwise return the default
    return item_self.get_contents().magazine_default();
}

std::set<itype_id> ccb::domains::items::magazine_compatible( const item &item_self )
{
    return item_self.get_contents().magazine_compatible();
}

std::vector<itype_id> ccb::domains::items::magazines_default( const item &item_self )
{
    return item_self.get_contents().magazines_default();
}

std::vector<item_pocket *> ccb::domains::items::all_magazine_well_pockets( item &item_self )
{
    return ccb::domains::items::get_pockets( item_self, 
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL );
    } );
}

std::vector<const item_pocket *> ccb::domains::items::all_magazine_well_pockets( const item &item_self )
{
    return ccb::domains::items::get_pockets( item_self, 
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL );
    } );
}

void ccb::domains::items::dress_magazine_wells( item &item_self,  bool insert_default_mag, bool fill_with_default_ammo )
{
    for( item_pocket *well : ccb::domains::items::all_magazine_well_pockets( item_self ) ) {
        item *current_mag = well->magazine_current();
        if( current_mag != nullptr ) {
            if( fill_with_default_ammo && current_mag->ammo_remaining() == 0 &&
                !current_mag->ammo_default().is_null() ) {
                current_mag->ammo_set( current_mag->ammo_default() );
            }
            continue;
        }
        if( !insert_default_mag ) {
            continue;
        }
        const itype_id mag_id = well->magazine_default();
        if( mag_id.is_null() ) {
            continue;
        }
        item mag( mag_id, ccb::domains::items::birthday( item_self ) );
        if( fill_with_default_ammo && !mag.ammo_default().is_null() ) {
            mag.ammo_set( mag.ammo_default() );
        }
        well->insert_item( mag );
    }
}

item *ccb::domains::items::magazine_current( item &item_self )
{
    return item_self.get_contents().magazine_current();
}

const item *ccb::domains::items::magazine_current( const item &item_self )
{
    return item_self.get_contents().magazine_current();
}

std::vector<item *> ccb::domains::items::magazines_current( item &item_self )
{
    return item_self.get_contents().magazines_current();
}

std::vector<const item *> ccb::domains::items::magazines_current( const item &item_self )
{
    return item_self.get_contents().magazines_current();
}

item_pocket *ccb::domains::items::pocket_by_id( item &item_self,  const std::string &id )
{
    if( id.empty() ) {
        return nullptr;
    }
    std::vector<item_pocket *> hits = ccb::domains::items::get_pockets( item_self, 
    [&id]( const item_pocket & p ) {
        return p.get_pocket_data() && p.get_pocket_data()->pocket_id == id;
    } );
    return hits.empty() ? nullptr : hits.front();
}

const item_pocket *ccb::domains::items::pocket_by_id( const item &item_self,  const std::string &id )
{
    if( id.empty() ) {
        return nullptr;
    }
    std::vector<const item_pocket *> hits = ccb::domains::items::get_pockets( item_self, 
    [&id]( const item_pocket & p ) {
        return p.get_pocket_data() && p.get_pocket_data()->pocket_id == id;
    } );
    return hits.empty() ? nullptr : hits.front();
}

int ccb::domains::items::ammo_remaining_in_pocket( const item &item_self,  const std::string &id )
{
    const item_pocket *p = ccb::domains::items::pocket_by_id( item_self,  id );
    if( p == nullptr ) {
        return 0;
    }
    if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
        const item *mag = p->magazine_current();
        return mag ? mag->ammo_remaining( ) : 0;
    }
    if( p->is_type( pocket_type::MAGAZINE ) ) {
        // Exclude spent casings - cycle_action force-inserts them into
        // the integral pocket after a shot, and they shouldn't count as
        // loaded ammo for feasibility / display.
        int total = 0;
        for( const item *e : p->all_items_top() ) {
            if( e->has_flag( flag_CASING ) ) {
                continue;
            }
            total += e->charges;
        }
        return total;
    }
    return 0;
}

int ccb::domains::items::ammo_consume_in_pocket( item &item_self,  const std::string &id, int qty, map &here,
                                  const tripoint_bub_ms &pos )
{
    return item_self.get_contents().ammo_consume_in_pocket( id, qty, &here, pos );
}

bool ccb::domains::items::uses_firing_requirements( const item &item_self )
{
    // itype-level firing_requirements is the item's own consumption, empty for a bare gunmod.
    return item_self.type && !item_self.type->firing_requirements.empty();
}

bool ccb::domains::items::needs_charges_to_use( const item &item_self )
{
    return ccb::domains::items::ammo_required( item_self ) > 0 || ccb::domains::items::get_gun_energy_drain( item_self ) > 0_kJ ||
           ccb::domains::items::uses_firing_requirements( item_self );
}

const item_pocket *ccb::domains::items::primary_ammo_pocket( const item &item_self )
{
    // MAGAZINE pockets count too: the schema accepts integral-mag items as
    // multimag primaries (e.g. integral cartridge well + battery well).
    const std::vector<const item_pocket *> wells = ccb::domains::items::get_pockets( item_self, 
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL ) ||
               p.is_type( pocket_type::MAGAZINE );
    } );
    if( wells.empty() ) {
        return nullptr;
    }
    const std::set<ammotype> *gun_ammo = nullptr;
    if( item_self.type && item_self.type->gun ) {
        gun_ammo = &item_self.type->gun->ammo;
    }
    auto matches_gun_ammo = [&gun_ammo]( const item_pocket * p ) {
        if( gun_ammo == nullptr || gun_ammo->empty() ) {
            return false;
        }
        for( const ammotype &at : p->ammo_types() ) {
            if( gun_ammo->count( at ) ) {
                return true;
            }
        }
        for( const itype_id &allowed : p->item_type_restrictions() ) {
            if( !allowed->magazine ) {
                continue;
            }
            for( const ammotype &slot : allowed->magazine->type ) {
                if( gun_ammo->count( slot ) ) {
                    return true;
                }
            }
        }
        return false;
    };
    auto loaded = []( const item_pocket * p ) {
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            return p->magazine_current() != nullptr;
        }
        return !p->empty();
    };
    for( const item_pocket *p : wells ) {
        if( matches_gun_ammo( p ) && loaded( p ) ) {
            return p;
        }
    }
    for( const item_pocket *p : wells ) {
        if( matches_gun_ammo( p ) ) {
            return p;
        }
    }
    for( const item_pocket *p : wells ) {
        if( loaded( p ) ) {
            return p;
        }
    }
    return wells.front();
}

const item_pocket *ccb::domains::items::pocket_for_ammo( const item &item_self,  const ammotype &at )
{
    if( at.is_null() ) {
        return nullptr;
    }
    const std::vector<const item_pocket *> wells = ccb::domains::items::get_pockets( item_self, 
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL ) ||
               p.is_type( pocket_type::MAGAZINE );
    } );
    auto matches = [&at]( const item_pocket * p ) {
        for( const ammotype &pt : p->ammo_types() ) {
            if( pt == at ) {
                return true;
            }
        }
        for( const itype_id &allowed : p->item_type_restrictions() ) {
            if( !allowed->magazine ) {
                continue;
            }
            for( const ammotype &slot : allowed->magazine->type ) {
                if( slot == at ) {
                    return true;
                }
            }
        }
        return false;
    };
    for( const item_pocket *p : wells ) {
        if( !matches( p ) ) {
            continue;
        }
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( p->magazine_current() != nullptr ) {
                return p;
            }
        } else if( !p->empty() ) {
            return p;
        }
    }
    for( const item_pocket *p : wells ) {
        if( matches( p ) ) {
            return p;
        }
    }
    return nullptr;
}

const item *ccb::domains::items::ammo_identity_mag( const item &item_self )
{
    if( ccb::domains::items::uses_firing_requirements( item_self ) && item_self.type && item_self.type->gun ) {
        const item_pocket *p = ccb::domains::items::primary_ammo_pocket( item_self );
        if( p == nullptr ) {
            return nullptr;
        }
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            return p->magazine_current();
        }
        // Integral MAGAZINE pocket: the ammo itself drives identity.
        // cycle_action leaves spent casings in the pocket; skip them.
        for( const item *e : p->all_items_top() ) {
            if( e->has_flag( flag_CASING ) ) {
                continue;
            }
            return e;
        }
        return nullptr;
    }
    return ccb::domains::items::magazine_current( item_self );
}

bool ccb::domains::items::pocket_accepts_battery( const item & /*item_self*/,  const item_pocket *p )
{
    if( p == nullptr ) {
        return false;
    }
    const itype_id default_magazine = p->magazine_default();
    if( !default_magazine.is_null() && !default_magazine.is_empty() &&
        default_magazine->magazine && default_magazine->magazine->type.count( ammo_battery ) ) {
        return true;
    }
    for( const ammotype &at : p->ammo_types() ) {
        if( at == ammo_battery ) {
            return true;
        }
    }
    for( const itype_id &allowed : p->item_type_restrictions() ) {
        if( !allowed->magazine ) {
            continue;
        }
        for( const ammotype &slot : allowed->magazine->type ) {
            if( slot == ammo_battery ) {
                return true;
            }
        }
    }
    return false;
}

bool ccb::domains::items::pocket_is_primary_ammo( const item &item_self,  const item_pocket *p )
{
    if( p == nullptr || !item_self.type || !item_self.type->gun || item_self.type->gun->ammo.empty() ) {
        return false;
    }
    for( const ammotype &at : p->ammo_types() ) {
        if( item_self.type->gun->ammo.count( at ) ) {
            return true;
        }
    }
    for( const itype_id &allowed : p->item_type_restrictions() ) {
        if( !allowed->magazine ) {
            continue;
        }
        for( const ammotype &slot : allowed->magazine->type ) {
            if( item_self.type->gun->ammo.count( slot ) ) {
                return true;
            }
        }
    }
    return false;
}

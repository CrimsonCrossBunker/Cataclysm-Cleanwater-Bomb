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

#include "ammo.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enums.h"
#include "explosion.h"
#include "faction.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "gun_mode.h"
#include "item.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_uid.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_scale_constants.h"
#include "material.h"
#include "math_defines.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"

static const ammotype ammo_battery( "battery" );

bool item::has_ammo() const
{
    const item *mag = ammo_identity_mag();
    if( mag ) {
        return mag->has_ammo();
    }
    // Multimag gun identity is anchored to the projectile pocket; never
    // borrow sibling-pocket ammo (e.g. battery wells) when it is empty.
    if( uses_firing_requirements() && is_gun() ) {
        return false;
    }

    if( is_ammo() ) {
        return true;
    }

    if( is_magazine() ) {
        return !contents.empty() && contents.first_ammo().has_ammo();
    }

    auto mods = is_gun() ? gunmods() : toolmods();
    for( const item *e : mods ) {
        if( !e->type->mod->ammo_modifier.empty() && e->has_ammo() ) {
            return true;
        }
    }

    return false;
}

bool item::has_ammo_data() const
{
    const item *mag = ammo_identity_mag();
    if( mag ) {
        return mag->has_ammo_data();
    }
    if( uses_firing_requirements() && is_gun() ) {
        return false;
    }

    if( is_ammo() ) {
        return true;
    }

    if( is_magazine() ) {
        return !contents.empty() && contents.first_ammo().has_ammo_data();
    }

    auto mods = is_gun() ? gunmods() : toolmods();
    for( const item *e : mods ) {
        if( !e->type->mod->ammo_modifier.empty() && e->has_ammo_data() ) {
            return true;
        }
    }

    return false;
}

const itype *item::ammo_data() const
{
    const item *mag = ammo_identity_mag();
    if( mag ) {
        return mag->ammo_data();
    }
    if( uses_firing_requirements() && is_gun() ) {
        return nullptr;
    }

    if( is_ammo() ) {
        return type;
    }

    if( is_magazine() ) {
        return !contents.empty() ? contents.first_ammo().ammo_data() : nullptr;
    }

    auto mods = is_gun() ? gunmods() : toolmods();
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
    const itype *ammo = ammo_data();
    if( ammo ) {
        return ammo->get_id();
    }
    if( is_tool() && has_flag( flag_USES_NEARBY_AMMO ) ) {
        return ammo_default();
    }

    return itype_id::NULL_ID();
}

const item &item::loaded_ammo() const
{
    const item *mag = ammo_identity_mag();
    if( mag ) {
        // Integral MAGAZINE primary returns the bare ammo item itself, not
        // a containing magazine; recursing on bare ammo lands at null.
        if( mag->is_ammo() ) {
            return *mag;
        }
        return mag->loaded_ammo();
    }
    if( uses_firing_requirements() && is_gun() ) {
        return null_item_reference();
    }

    if( is_magazine() ) {
        return !contents.empty() ? contents.first_ammo() : null_item_reference();
    }

    auto mods = is_gun() ? gunmods() : toolmods();
    for( const item *e : mods ) {
        const item &mod_ammo = e->loaded_ammo();
        if( !mod_ammo.is_null() ) {
            return mod_ammo;
        }
    }

    if( is_gun() && ammo_remaining( ) != 0 ) {
        return contents.first_ammo();
    }
    return null_item_reference();
}

std::set<ammotype> item::ammo_types( bool conversion ) const
{
    if( conversion ) {
        const std::vector<const item *> &mods = is_gun() ? gunmods() : toolmods();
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

std::string item::print_ammo( ammotype at, const item *gun ) const
{
    const item *mag = magazine_current();
    if( mag ) {
        return mag->print_ammo( at, this );
    } else if( has_flag( flag_USES_BIONIC_POWER ) ) {
        return _( "energy" );
    }

    // for magazines if we have a gun in mind display damage as well
    if( type->magazine ) {
        if( gun ) {
            return enumerate_as_string( type->magazine->cached_ammos[at],
            [gun]( const itype_id & id ) {
                return string_format( "<info>%s</info>(%d)", id->nname( 1 ),
                                      static_cast<int>( gun->gun_damage( id ).total_damage() ) );
            } );
        } else {
            return enumerate_as_string( type->magazine->cached_ammos[at],
            []( const itype_id & id ) {
                return string_format( "<info>%s</info>", id->nname( 1 ) );
            } );
        }
    }

    if( type->gun ) {
        return enumerate_as_string( type->gun->cached_ammos[at],
        [this]( const itype_id & id ) {
            return string_format( "<info>%s(%d)</info>", id->nname( 1 ),
                                  static_cast<int>( gun_damage( id ).total_damage() ) );
        } );
    }

    return "";
}

itype_id item::common_ammo_default( bool conversion ) const
{
    for( const ammotype &at : ammo_types( conversion ) ) {
        const item *mag = magazine_current();
        if( mag && mag->type->magazine->type.count( at ) ) {
            itype_id res = at->default_ammotype();
            if( !res.is_empty() ) {
                return res;
            }
        }
    }
    return itype_id::NULL_ID();
}

std::set<ammo_effect_str_id> item::ammo_effects( bool with_ammo ) const
{
    if( !is_gun() ) {
        return std::set<ammo_effect_str_id>();
    }

    std::set<ammo_effect_str_id> res = type->gun->ammo_effects;
    if( with_ammo && has_ammo() ) {
        res.insert( ammo_data()->ammo->ammo_effects.begin(), ammo_data()->ammo->ammo_effects.end() );
    }

    for( const item *mod : gunmods() ) {
        res.insert( mod->type->gunmod->ammo_effects.begin(), mod->type->gunmod->ammo_effects.end() );
    }

    return res;
}

std::string item::ammo_sort_name() const
{
    if( is_magazine() || is_gun() || is_tool() ) {
        const std::set<ammotype> &types = ammo_types();
        if( !types.empty() ) {
            return ammotype( *types.begin() )->name();
        }
    }
    if( is_ammo() ) {
        return ammo_type()->name();
    }
    return "";
}

bool item::magazine_integral() const
{
    return contents.has_pocket_type( pocket_type::MAGAZINE );
}

bool item::uses_magazine() const
{
    return contents.has_pocket_type( pocket_type::MAGAZINE_WELL );
}

itype_id item::magazine_default( bool conversion ) const
{
    // consider modded ammo types
    itype_id ammo;
    if( conversion && ( ammo = ammo_default(), !ammo.is_null() ) ) {
        for( const itype_id &mag : contents.magazine_compatible() ) {
            auto mag_types = mag->magazine->type;
            if( mag_types.find( ammo->ammo->type ) != mag_types.end() ) {
                return mag;
            }
        }
    }

    // otherwise return the default
    return contents.magazine_default();
}

std::set<itype_id> item::magazine_compatible() const
{
    return contents.magazine_compatible();
}

std::vector<itype_id> item::magazines_default() const
{
    return contents.magazines_default();
}

std::vector<item_pocket *> item::all_magazine_well_pockets()
{
    return get_pockets(
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL );
    } );
}

std::vector<const item_pocket *> item::all_magazine_well_pockets() const
{
    return get_pockets(
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL );
    } );
}

void item::dress_magazine_wells( bool insert_default_mag, bool fill_with_default_ammo )
{
    for( item_pocket *well : all_magazine_well_pockets() ) {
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
        item mag( mag_id, birthday() );
        if( fill_with_default_ammo && !mag.ammo_default().is_null() ) {
            mag.ammo_set( mag.ammo_default() );
        }
        well->insert_item( mag );
    }
}

item *item::magazine_current()
{
    return contents.magazine_current();
}

const item *item::magazine_current() const
{
    return contents.magazine_current();
}

std::vector<item *> item::magazines_current()
{
    return contents.magazines_current();
}

std::vector<const item *> item::magazines_current() const
{
    return contents.magazines_current();
}

item_pocket *item::pocket_by_id( const std::string &id )
{
    if( id.empty() ) {
        return nullptr;
    }
    std::vector<item_pocket *> hits = get_pockets(
    [&id]( const item_pocket & p ) {
        return p.get_pocket_data() && p.get_pocket_data()->pocket_id == id;
    } );
    return hits.empty() ? nullptr : hits.front();
}

const item_pocket *item::pocket_by_id( const std::string &id ) const
{
    if( id.empty() ) {
        return nullptr;
    }
    std::vector<const item_pocket *> hits = get_pockets(
    [&id]( const item_pocket & p ) {
        return p.get_pocket_data() && p.get_pocket_data()->pocket_id == id;
    } );
    return hits.empty() ? nullptr : hits.front();
}

int item::ammo_remaining_in_pocket( const std::string &id ) const
{
    const item_pocket *p = pocket_by_id( id );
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

int item::ammo_consume_in_pocket( const std::string &id, int qty, map &here,
                                  const tripoint_bub_ms &pos )
{
    return contents.ammo_consume_in_pocket( id, qty, &here, pos );
}

bool item::uses_firing_requirements() const
{
    // itype-level firing_requirements is the item's own consumption, empty for a bare gunmod.
    return type && !type->firing_requirements.empty();
}

bool item::needs_charges_to_use() const
{
    return ammo_required() > 0 || get_gun_energy_drain() > 0_kJ ||
           uses_firing_requirements();
}

const item_pocket *item::primary_ammo_pocket() const
{
    // MAGAZINE pockets count too: the schema accepts integral-mag items as
    // multimag primaries (e.g. integral cartridge well + battery well).
    const std::vector<const item_pocket *> wells = get_pockets(
    []( const item_pocket & p ) {
        return p.is_type( pocket_type::MAGAZINE_WELL ) ||
               p.is_type( pocket_type::MAGAZINE );
    } );
    if( wells.empty() ) {
        return nullptr;
    }
    const std::set<ammotype> *gun_ammo = nullptr;
    if( type && type->gun ) {
        gun_ammo = &type->gun->ammo;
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

const item_pocket *item::pocket_for_ammo( const ammotype &at ) const
{
    if( at.is_null() ) {
        return nullptr;
    }
    const std::vector<const item_pocket *> wells = get_pockets(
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

const item *item::ammo_identity_mag() const
{
    if( uses_firing_requirements() && type && type->gun ) {
        const item_pocket *p = primary_ammo_pocket();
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
    return magazine_current();
}

bool item::pocket_accepts_battery( const item_pocket *p ) const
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

bool item::pocket_is_primary_ammo( const item_pocket *p ) const
{
    if( p == nullptr || !type || !type->gun || type->gun->ammo.empty() ) {
        return false;
    }
    for( const ammotype &at : p->ammo_types() ) {
        if( type->gun->ammo.count( at ) ) {
            return true;
        }
    }
    for( const itype_id &allowed : p->item_type_restrictions() ) {
        if( !allowed->magazine ) {
            continue;
        }
        for( const ammotype &slot : allowed->magazine->type ) {
            if( type->gun->ammo.count( slot ) ) {
                return true;
            }
        }
    }
    return false;
}

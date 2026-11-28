#include <item_source.h>
#include <iuse.h>
#include <mounted_charge.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <variant>

#include "ammo.h"
#include "body_part_set.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "chopping_activity.h"
#include "color.h"
#include "coords_fwd.h"
#include "damage.h"
#include "debug.h"
#include "dialogue_helpers.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "fault.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "legacy_frontends/input/input.h"
#include "item_activation.h"
#include "item_contents.h"
#include "init.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse_actor.h"
#include "lua_platform_content.h"
#include "mapdata.h"
#include "material.h"
#include "math_parser_diag_value.h"
#include "options.h"
#include "output.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "remote_vehicle_activity.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vitamin.h"
#include "weighted_list.h"
#include "item_core_internal.h"
#include "domains/items/item_pockets_ops.h"

namespace ccb::internal::item_core_split
{

void check_itype_basic_and_armor( const Item_factory &factory, const itype *type, std::string &msg )
{
    auto is_container = []( const itype * t ) {
        bool am_container = false;
        for( const pocket_data &pocket : t->pockets ) {
            if( pocket.type == pocket_type::CONTAINER ) {
                am_container = true;
                break;
            }
        }
        return am_container;
    };

    if( !type->has_flag( flag_TARDIS ) ) {
        if( is_container( type ) ) {
            units::volume volume = type->volume;
            if( type->count_by_charges() ) {
                volume /= type->charges_default();
            }
            if( item_contents( type->pockets ).bigger_on_the_inside( volume ) ) {
                msg += "is bigger on the inside.  consider using TARDIS flag.\n";
            }
        }
    }

    if( !type->picture_id.is_empty() && !type->picture_id.is_valid() ) {
        msg +=  "item has unknown ascii_picture.";
    }

    for( const pocket_data &data : type->pockets ) {
        std::string pocket_error = data.check_definition();
        if( !pocket_error.empty() ) {
            msg += "problem with pocket: " + pocket_error;
        }
    }

    // Pocket id uniqueness applies to every item so future mods or
    // follow-ups can reference an id added on a not-yet-multimag pocket.
    std::set<std::string> seen_pocket_ids;
    for( const pocket_data &p : type->pockets ) {
        if( p.pocket_id.empty() ) {
            continue;
        }
        if( !seen_pocket_ids.insert( p.pocket_id ).second ) {
            msg += string_format( "duplicate pocket id \"%s\" on item\n", p.pocket_id );
        }
    }

    if( !type->firing_requirements.empty() ) {
        if( type->gun ) {
            if( type->gun->energy_drain > 0_kJ ) {
                if( !type->has_flag( flag_FIRING_EXT_POWER ) ) {
                    msg += "firing_requirements and non-zero energy_drain are mutually exclusive "
                           "unless FIRING_EXT_POWER is set\n";
                } else if( !type->has_flag( flag_USE_UPS ) &&
                           !type->has_flag( flag_USES_BIONIC_POWER ) ) {
                    msg += "FIRING_EXT_POWER requires USE_UPS or USES_BIONIC_POWER\n";
                }
            }
            if( type->gun->ammo_to_fire != 1 ) {
                msg += "firing_requirements and non-default ammo_to_fire are mutually exclusive\n";
            }
            if( type->has_flag( flag_FIRING_EXT_POWER ) &&
                type->gun->energy_drain <= 0_kJ ) {
                msg += "FIRING_EXT_POWER requires non-zero energy_drain\n";
            }
        }
        if( type->tool ) {
            if( type->tool->charges_per_use != 0 ) {
                msg += "consumption_per_use and charges_per_use are mutually exclusive\n";
            }
            if( type->tool->power_draw != 0_W ) {
                msg += "consumption_per_use and power_draw are mutually exclusive\n";
            }
        }
        if( type->legacy_charges_per_use_factor < 1 ) {
            msg += string_format( "legacy_charges_per_use_factor must be >= 1, got %d\n",
                                  type->legacy_charges_per_use_factor );
        }
        std::set<std::string> referenced;
        for( const auto &mode_pair : type->firing_requirements.per_mode ) {
            if( type->gun && !type->gun->modes.count( mode_pair.first ) ) {
                msg += string_format( "firing_requirements mode \"%s\" is not in modes\n",
                                      mode_pair.first.str() );
            }
            for( const pocket_consumption_entry &e : mode_pair.second ) {
                referenced.insert( e.pocket );
            }
        }
        // Every base-gun mode needs an explicit firing_requirements entry
        // so authors can't silently underconsume by omitting BURST or AUTO.
        // Gunmod-added modes (mode_modifier) inherit DEFAULT at runtime.
        if( type->gun ) {
            for( const auto &m : type->gun->modes ) {
                if( !type->firing_requirements.per_mode.count( m.first ) ) {
                    msg += string_format(
                               "firing_requirements is missing entry for base mode \"%s\"\n",
                               m.first.str() );
                }
            }
        }
        for( const std::string &id : referenced ) {
            bool found = false;
            bool right_type = false;
            bool spawnable = false;
            for( const pocket_data &p : type->pockets ) {
                if( p.pocket_id == id ) {
                    found = true;
                    if( p.type == pocket_type::MAGAZINE_WELL ) {
                        right_type = true;
                        spawnable = !p.default_magazine.is_null();
                    } else if( p.type == pocket_type::MAGAZINE && !p.ammo_restriction.empty() ) {
                        right_type = true;
                        spawnable = true;
                    }
                    break;
                }
            }
            if( !found ) {
                msg += string_format(
                           "firing_requirements references unknown pocket id \"%s\"\n", id );
            } else if( !right_type ) {
                msg += string_format(
                           "firing_requirements references pocket id \"%s\" which is neither a MAGAZINE_WELL nor a MAGAZINE with ammo_restriction\n",
                           id );
            } else if( !spawnable ) {
                msg += string_format(
                           "firing_requirements references MAGAZINE_WELL pocket \"%s\" with no default_magazine; spawn paths cannot populate it\n",
                           id );
            }
        }
    }

    if( type->has_flag( flag_FIRING_EXT_POWER ) &&
        ( !type->gun || type->firing_requirements.empty() ) ) {
        msg += "FIRING_EXT_POWER requires a gun with firing_requirements\n";
    }

    // Keys must be modes the mod owns via mode_modifier; flag add+hide of one mode.
    if( type->gunmod ) {
        for( const auto &mode_pair : type->gunmod->firing_requirements.per_mode ) {
            if( !type->gunmod->mode_modifier.count( mode_pair.first ) ) {
                msg += string_format(
                           "gunmod mode_firing_requirements mode \"%s\" is not in this mod's mode_modifier\n",
                           mode_pair.first.str() );
            }
        }
        for( const gun_mode_id &h : type->gunmod->hide_modes ) {
            if( type->gunmod->mode_modifier.count( h ) ) {
                msg += string_format(
                           "gunmod both adds and hides mode \"%s\"\n", h.str() );
            }
        }
    }

    if( !type->category_force.is_valid() ) {
        msg += "undefined category " + type->category_force.str() + "\n";
    }
    if( type->has_flag( flag_ENERGY_SHIELD ) && !type->armor ) {
        msg += "has ENERGY_SHIELD flag specified but the item isn't armor";
    }

    if( type->armor ) {
        cata::flat_set<bodypart_str_id> observed_bps;
        for( const armor_portion_data &portion : type->armor->data ) {
            if( portion.covers.has_value() ) {
                for( const bodypart_str_id &bp : *portion.covers ) {
                    if( portion.covers->test( bp ) ) {
                        if( observed_bps.count( bp ) ) {
                            msg += string_format(
                                       "multiple portions with same body_part %s defined\n",
                                       bp.str() );
                        }
                        observed_bps.insert( bp );
                    }
                }
            }
            if( portion.coverage == 0 && ( portion.cover_melee > 0 || portion.cover_ranged > 0 ) ) {
                msg += "base \"coverage\" value not specified in armor portion despite using \"cover_melee\"/\"cover_ranged\"\n";
            }
        }

        // do tests for the sub bp armor data arrays
        std::vector<sub_bodypart_str_id> observed_sub_bps;
        for( const armor_portion_data &portion : type->armor->sub_data ) {
            for( const sub_bodypart_str_id &bp : portion.sub_coverage ) {
                if( std::find( observed_sub_bps.begin(), observed_sub_bps.end(), bp ) != observed_sub_bps.end() ) {
                    msg += string_format(
                               "multiple portions with same sub_body_part %s defined\n",
                               bp.str() );
                }
                observed_sub_bps.push_back( bp );
            }
            if( portion.coverage == 0 && ( portion.cover_melee > 0 || portion.cover_ranged > 0 ) ) {
                msg += "base \"coverage\" value not specified in armor portion despite using \"cover_melee\"/\"cover_ranged\"\n";
            }
        }

        // check the hanging location aren't being used on the non strapped layer
        if( std::find( type->armor->all_layers.begin(), type->armor->all_layers.end(),
                       layer_level::BELTED ) == type->armor->all_layers.end() ) {
            for( const armor_portion_data &portion : type->armor->sub_data ) {
                if( portion.covers_all ) {
                    continue;
                }
                for( const sub_bodypart_str_id &sbp : portion.sub_coverage ) {
                    if( sbp->secondary ) {
                        msg += string_format( "Secondary hanging locations should only be used on the BELTED layer: %s\n",
                                              sbp.str() );
                    }
                }
            }
        }

        // waist is deprecated
        if( type->has_flag( flag_WAIST ) ) {
            msg += string_format( "Waist has been deprecated as an armor layer and is now a sublocation of the torso on the BELTED layer.  If you are making new content make it BELTED specifically covering the torso_waist.  If you are loading an old mod you are probably safe to ignore this.\n" );
        }

        // check that no item has more coverage on any location than the max coverage (100)
        for( const armor_portion_data &portion : type->armor->sub_data ) {
            if( 100 < portion.coverage || 100 < portion.cover_melee ||
                100 < portion.cover_ranged ) {
                msg += string_format( "coverage exceeds the maximum amount for the sub locations coverage can't exceed 100, item coverage: %d\n",
                                      portion.coverage );
            }
        }
        // check that no item has more coverage on any location than the max coverage (100)
        for( const armor_portion_data &portion : type->armor->data ) {
            if( 100 < portion.coverage || 100 < portion.cover_melee ||
                100 < portion.cover_ranged ) {
                msg += string_format( "coverage exceeds the maximum amount for the locations coverage can't exceed 100, item coverage: %d\n",
                                      portion.coverage );
            }
        }
        // check that all materials are between 0-100 proportional coverage
        for( const armor_portion_data &portion : type->armor->sub_data ) {
            for( const part_material &mat : portion.materials ) {
                if( mat.cover < 0 || mat.cover > 100 ) {
                    msg += string_format( "material %s has proportional coverage %d.  proportional coverage is a value between 0-100.",
                                          mat.id.str(), mat.cover );
                }
            }
        }

        // check that at least 1 material has 100% coverage on each item
        for( const armor_portion_data &portion : type->armor->sub_data ) {
            // if the advanced materials entry is empty skip this stuff
            if( !portion.materials.empty() ) {
                bool found = false;
                for( const part_material &mat : portion.materials ) {
                    if( mat.cover == 100 ) {
                        found = true;
                    }
                }

                if( !found ) {
                    msg += string_format( "at least 1 material for any armor entry should have proportional coverage 100.  Consider dropping overall coverage to compensate." );
                }
            }
        }
        // check each original definition had a valid material thickness
        // valid thickness is a multiple of sheet thickness
        for( const armor_portion_data &portion : type->armor->sub_data ) {
            for( const part_material &mat : portion.materials ) {
                if( !mat.ignore_sheet_thickness && !mat.id->is_valid_thickness( mat.thickness ) ) {
                    msg += string_format( "for material %s, %f isn't a valid multiple of the thickness the underlying material comes in: %f.\n",
                                          mat.id.str(), mat.thickness, mat.id->thickness_multiple() );
                }
            }
        }
    }

    for( const std::pair<const damage_type_id, float> &dt : type->melee.damage_map ) {
        if( !dt.first.is_valid() ) {
            msg += string_format( "Invalid melee damage type \"%s\".\n", dt.first.c_str() );
        }
    }

    if( !type->can_have_charges() && type->charges_default() > 0 ) {
        msg += "charges defined but can not have any\n";
    } else if( type->comestible && type->can_have_charges() && type->charges_default() <= 0 ) {
        msg += "charges expected but not defined or <= 0\n";
    }

    if( type->weight < 0_gram ) {
        msg += "negative weight\n";
    }
    if( type->weight == 0_gram && ccb::internal::item_core_split::is_physical( *type ) ) {
        msg += "zero weight (if zero weight is intentional you can "
               "suppress this error with the ZERO_WEIGHT flag)\n";
    }
    if( type->volume < 0_ml ) {
        msg += "negative volume\n";
    }
    if( type->volume > default_tile_volume ) {
        msg += string_format( "exceeds max volume(%s L)\n",
                              units::to_liter( default_tile_volume ) );
    }
    if( type->stack_size <= 0 ) {
        if( type->count_by_charges() ) {
            msg += string_format( "invalid stack_size %d on type using charges\n", type->stack_size );
        } else if( type->phase == phase_id::LIQUID ) {
            msg += string_format( "invalid stack_size %d on liquid type\n", type->stack_size );
        }
    }
    if( type->price < 0_cent ) {
        msg += "negative price\n";
    }
    if( type->description.empty() ) {
        msg += "empty description\n";
    }

    for( const std::pair<const material_id, int> &mat_id : type->materials ) {
        if( mat_id.first.str() == "null" || !mat_id.first.is_valid() ) {
            msg += string_format( "invalid material %s\n", mat_id.first.c_str() );
        }
    }

    if( type->sym.empty() ) {
        msg += "symbol not defined\n";
    } else if( utf8_width( type->sym ) != 1 ) {
        msg += "symbol must be exactly one console cell width\n";
    }

    for( const auto &_a : type->techniques ) {
        if( !_a.is_valid() ) {
            msg += string_format( "unknown technique %s\n", _a.c_str() );
        }
    }
    if( !type->snippet_category.empty() ) {
        if( !SNIPPET.has_category( type->snippet_category ) ) {
            msg += string_format( "item %s: snippet category %s without any snippets\n", type->id.c_str(),
                                  type->snippet_category.c_str() );
        }
    }
    for( const auto &q : type->qualities ) {
        if( !q.first.is_valid() ) {
            msg += string_format( "item %s has unknown quality %s\n", type->id.c_str(),
                                  q.first.c_str() );
        }
    }
    if( type->pet_equipment ) {
        for( const auto &requirement : type->pet_equipment->install_qualities ) {
            const quality_id &quality = requirement.first;
            if( !quality.is_valid() ) {
                msg += string_format( "item %s requires unknown pet installation quality %s\n",
                                      type->id.c_str(), quality.c_str() );
            }
        }
    }
    if( type->default_container && !type->default_container->is_null() ) {
        if( factory.has_template( *type->default_container ) ) {
            // Spawn the item in its default container to generate an error
            // if it doesn't fit.
            ccb::domains::items::in_its_container( item( type ) );
        } else {
            msg += string_format( "invalid container property %s\n",
                                  type->default_container->c_str() );
        }
    }
    if( !type->repairs_like.is_empty() && !factory.has_template( type->repairs_like ) ) {
        msg += string_format( "invalid repairs_like %s\n", type->repairs_like.c_str() );
    }
    if( type->source_monster != mtype_id::NULL_ID() &&
        !type->source_monster.is_valid() ) {
        msg += string_format( "invalid source_monster %s\n",
                              type->source_monster.c_str() );
    }

    for( const auto &e : type->emits ) {
        if( !e.is_valid() ) {
            msg += string_format( "item %s has unknown emit source %s\n", type->id.c_str(), e.c_str() );
        }
    }

    for( const auto &f : type->faults ) {
        if( !f.first.is_valid() ) {
            msg += string_format( "invalid item fault %s\n", f.first.c_str() );
        }
    }

    for( const auto &f : type->fault_groups ) {
        fault_group_id f_group = fault_group_id( std::get<3>( f ) );
        if( !f_group.is_valid() ) {
            msg += string_format( "invalid fault_group %s\n", f_group.c_str() );
        }
    }

}

} // namespace ccb::internal::item_core_split

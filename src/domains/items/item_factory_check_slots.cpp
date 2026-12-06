#include "domains/items/item_source.h"
#include "domains/iuse/iuse.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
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

#include "domains/items/ammo.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"
#include "item_core_internal.h"
#include "sim/items/item_finalize_pipeline.h"

static const ammotype ammo_NULL( "NULL" );

namespace ccb::internal::item_core_split
{

namespace
{

struct slot_check_ctx {
    const Item_factory &factory;
    const itype *type;
    std::string &msg;
    const std::function<bool( std::string &, const ammotype & )> &check_ammo;
};

void check_fermentable_results(
    const Item_factory &factory,
    const std::map<std::pair<itype_id, std::string>, int> &results,
    std::string &msg )
{
    if( results.empty() ) {
        msg += "empty product list\n";
    }
    for( const auto &b : results ) {
        if( !factory.has_template( b.first.first ) ) {
            msg += string_format( "invalid result id %s\n", b.first.first.c_str() );
        }
        const std::vector<itype_variant_data> &variants = b.first.first->variants;
        const auto has_variant = [&b]( const itype_variant_data & variant ) {
            return b.first.second == variant.id;
        };
        if( !b.first.second.empty() &&
            std::find_if( variants.begin(), variants.end(), has_variant ) == variants.end() ) {
            msg += string_format( "Invalid variant %s for result %s\n", b.first.second, b.first.first.c_str() );
        }
    }
}

void slot_stage_organic_and_comestible( void *raw )
{
    slot_check_ctx &ctx = *static_cast<slot_check_ctx *>( raw );
    const Item_factory &factory = ctx.factory;
    const itype *type = ctx.type;
    std::string &msg = ctx.msg;

    if( type->comestible ) {
        if( !type->comestible->tool.is_null() ) {
            const itype *req_tool = factory.find_template( type->comestible->tool );
            if( !req_tool->tool ) {
                msg += string_format( "invalid tool property %s\n", type->comestible->tool.c_str() );
            }
        }
        static const std::set<std::string> allowed_ctypes = { "FOOD", "DRINK", "MED", "INVALID" };
        if( allowed_ctypes.count( type->comestible->comesttype ) == 0 ) {
            msg += string_format( "Invalid comestible type %s\n", type->comestible->comesttype );
        }
        if( !type->comestible->cooks_like.is_empty() &&
            !factory.has_template( type->comestible->cooks_like ) ) {
            msg += string_format( "invalid cooks_like %s\n", type->comestible->cooks_like.c_str() );
        }
        if( !type->comestible->eats_like.is_empty() &&
            !factory.has_template( type->comestible->eats_like ) ) {
            msg += string_format( "invalid eats_like %s\n", type->comestible->eats_like.c_str() );
        }
        if( !type->comestible->smoking_result.is_null() &&
            !type->comestible->smoking_result.is_empty() &&
            !factory.has_template( type->comestible->smoking_result ) ) {
            msg += string_format( "invalid smoking_result %s\n", type->comestible->smoking_result.c_str() );
        }
        if( !type->comestible->cook_result.is_null() &&
            !type->comestible->cook_result.is_empty() &&
            !factory.has_template( type->comestible->cook_result ) ) {
            msg += string_format( "invalid cook_result %s\n", type->comestible->cook_result.c_str() );
        }
        if( type->comestible->rot_spawn.rot_spawn_monster != mtype_id::NULL_ID() &&
            !type->comestible->rot_spawn.rot_spawn_monster.is_valid() ) {
            msg += string_format( "invalid rot_spawn monster %s\n",
                                  type->comestible->rot_spawn.rot_spawn_monster.c_str() );
        }
        if( type->comestible->rot_spawn.rot_spawn_group != mongroup_id::NULL_ID() &&
            !type->comestible->rot_spawn.rot_spawn_group.is_valid() ) {
            msg += string_format( "invalid rot_spawn group %s\n",
                                  type->comestible->rot_spawn.rot_spawn_group.c_str() );
        }
    }
    if( type->brewable ) {
        if( type->brewable->time < 1_turns ) {
            msg += "brewable time is less than 1 turn\n";
        }
        check_fermentable_results( factory, type->brewable->results, msg );
    }
    if( type->compostable ) {
        if( type->compostable->time < 1_turns ) {
            msg += "fermenting time is less than 1 turn\n";
        }
        check_fermentable_results( factory, type->compostable->results, msg );
    }
    if( type->seed ) {
        for( const auto &pair : type->seed->get_growth_stages() ) {
            if( pair.second < 1_turns ) {
                msg += string_format( "Growth for stage %s is less than 1 turn", pair.first.c_str() );
            }
        }
        if( !factory.has_template( type->seed->fruit_id ) ) {
            msg += string_format( "invalid fruit id %s\n", type->seed->fruit_id.c_str() );
        }
        for( auto &b : type->seed->byproducts ) {
            if( !factory.has_template( b ) ) {
                msg += string_format( "invalid byproduct id %s\n", b.c_str() );
            }
        }
        if( type->seed->water_consumption < 0 ) {
            msg += string_format( "seed %s has negative water_consumption\n", type->id.c_str() );
        }
    }
}

void slot_stage_book_ammo_and_battery( void *raw )
{
    slot_check_ctx &ctx = *static_cast<slot_check_ctx *>( raw );
    const Item_factory &factory = ctx.factory;
    const itype *type = ctx.type;
    std::string &msg = ctx.msg;

    if( type->book ) {
        if( type->book->skill && !type->book->skill.is_valid() ) {
            msg += "uses invalid book skill.\n";
        }
        if( type->book->martial_art && !type->book->martial_art.is_valid() ) {
            msg += string_format( "trains invalid martial art '%s'.\n", type->book->martial_art.str() );
        }
        if( type->can_use( "MA_MANUAL" ) && !type->book->martial_art ) {
            msg += "has use_action MA_MANUAL but does not specify a martial art\n";
        }
        if( type->can_use( "learn_spell" ) ) {
            const use_function learn_spell_action = *type->get_use( "learn_spell" );
            const learn_spell_actor *actor_ptr = static_cast<const learn_spell_actor *>
                                                 ( learn_spell_action.get_actor_ptr() );
            for( const std::string &spell_str : actor_ptr->spells ) {
                const spell_id sp( spell_str );
                if( !sp.is_valid() ) {
                    msg += string_format( "lists invalid spell in learn_spell use_action: '%s'\n", spell_str );
                }
            }
        }
    }
    if( type->can_use( "MA_MANUAL" ) && !type->book ) {
        msg += "has use_action MA_MANUAL but is not a book\n";
    }
    if( type->milling_data && !type->milling_data->into_.is_null() ) {
        if( !factory.has_template( type->milling_data->into_ ) ) {
            msg += "type to mill into is invalid: " + type->milling_data->into_.str() + "\n";
        }
    }
    if( type->ammo ) {
        if( !type->ammo->type && type->ammo->type != ammo_NULL ) {
            msg += "must define at least one ammo type\n";
        }
        ctx.check_ammo( msg, type->ammo->type );
        if( type->ammo->casing && ( !factory.has_template( *type->ammo->casing ) ||
                                    type->ammo->casing->is_null() ) ) {
            msg += string_format( "invalid casing property %s\n", type->ammo->casing->c_str() );
        }
        if( !type->ammo->drop.is_null() && !factory.has_template( type->ammo->drop ) ) {
            msg += string_format( "invalid drop item %s\n", type->ammo->drop.c_str() );
        }
        if( type->ammo->shot_damage.empty() && type->ammo->count != 1 ) {
            msg += string_format( "invalid shot definition, shot count with no shot damage." );
        }
        if( !type->ammo->shot_damage.empty() && type->ammo->count == 1 ) {
            msg += string_format( "invalid shot definition, shot damage with no shot count." );
        }
    }
    if( type->battery && type->battery->max_capacity < 0_mJ ) {
        msg += "battery cannot have negative maximum charge\n";
    }
}

void slot_stage_gun_and_mods( void *raw )
{
    slot_check_ctx &ctx = *static_cast<slot_check_ctx *>( raw );
    const Item_factory &factory = ctx.factory;
    const itype *type = ctx.type;
    std::string &msg = ctx.msg;

    if( type->gun ) {
        for( const ammotype &at : type->gun->ammo ) {
            ctx.check_ammo( msg, at );
        }
        if( type->gun->ammo.empty() ) {
            if( static_cast<bool>( type->gun->clip ) || !type->magazines.empty() ) {
                msg += "cannot specify clip_size or magazine without ammo type\n";
            }
            if( type->has_flag( flag_RELOAD_AND_SHOOT ) ) {
                msg += "RELOAD_AND_SHOOT requires an ammo type to be specified\n";
            }
        } else {
            if( type->has_flag( flag_RELOAD_AND_SHOOT ) && !type->magazines.empty() ) {
                msg += "RELOAD_AND_SHOOT cannot be used with magazines\n";
            }
            for( const ammotype &at : type->gun->ammo ) {
                if( !type->gun->clip && !type->magazines.empty() && !type->magazine_default.count( at ) ) {
                    msg += string_format( "specified magazine but none provided for ammo type %s\n", at.str() );
                }
            }
        }
        if( type->gun->barrel_volume < 0_ml ) {
            msg += "gun barrel volume cannot be negative\n";
        }
        if( !type->gun->skill_used ) {
            msg += "uses no skill\n";
        } else if( !type->gun->skill_used.is_valid() ) {
            msg += string_format( "uses an invalid skill %s\n", type->gun->skill_used.str() );
        }
        for( const itype_id &gm : type->gun->default_mods ) {
            if( !factory.has_template( gm ) ) {
                msg += "invalid default mod.\n";
            }
        }
        for( const itype_id &gm : type->gun->built_in_mods ) {
            if( !factory.has_template( gm ) ) {
                msg += "invalid built-in mod.\n";
            }
        }
    }
    if( type->gunmod ) {
        if( type->gunmod->location.str().empty() ) {
            msg += "gunmod does not specify location\n";
        }
        if( type->gunmod->sight_dispersion >= 0 ) {
            if( type->gunmod->field_of_view <= 0 && type->gunmod->aim_speed < 0 ) {
                msg += "gunmod must have both sight_dispersion and field_of_view set or neither of them set\n";
            } else if( type->gunmod->aim_speed > 0 ) {
                msg += "Aim speed will be converted to FoV and aim_speed_modifier automatically, if FoV is not set.\n";
            }
        } else if( type->gunmod->sight_dispersion < 0 && type->gunmod->field_of_view > 0 ) {
            msg += "gunmod must have both sight_dispersion and field_of_view set or neither of them set\n";
        }
    }
    if( type->mod ) {
        for( const ammotype &at : type->mod->ammo_modifier ) {
            ctx.check_ammo( msg, at );
        }
        for( const auto &e : type->mod->acceptable_ammo ) {
            ctx.check_ammo( msg, e );
        }
        for( const auto &e : type->mod->magazine_adaptor ) {
            ctx.check_ammo( msg, e.first );
            if( e.second.empty() ) {
                msg += string_format( "no magazines specified for ammo type %s\n", e.first.str() );
            }
            for( const itype_id &opt : e.second ) {
                const itype *mag = factory.find_template( opt );
                if( !mag->magazine || !mag->magazine->type.count( e.first ) ) {
                    msg += string_format( "invalid magazine %s in magazine adapter\n", opt.str() );
                }
            }
        }
    }
}

void slot_stage_magazines_tools_and_uses( void *raw )
{
    slot_check_ctx &ctx = *static_cast<slot_check_ctx *>( raw );
    const Item_factory &factory = ctx.factory;
    const itype *type = ctx.type;
    std::string &msg = ctx.msg;

    if( type->magazine ) {
        for( const ammotype &at : type->magazine->type ) {
            ctx.check_ammo( msg, at );
        }
        if( type->magazine->type.empty() ) {
            msg += "magazine did not specify ammo type\n";
        }
        if( type->magazine->capacity < 0 ) {
            msg += string_format( "invalid capacity %i\n", type->magazine->capacity );
        }
        if( type->magazine->count < 0 || type->magazine->count > type->magazine->capacity ) {
            msg += string_format( "invalid count %i\n", type->magazine->count );
        }
        const itype_id &default_ammo = type->magazine->default_ammo;
        const itype *da = factory.find_template( default_ammo );
        if( da->ammo && type->magazine->type.count( da->ammo->type ) ) {
            if( !factory.migrations.count( type->id ) && !item_is_blacklisted( type->id ) ) {
                item( type ).ammo_set( default_ammo, 1 );
            }
        } else {
            msg += string_format( "invalid default_ammo %s\n", type->magazine->default_ammo.str() );
        }
        if( type->magazine->reload_time < 0 ) {
            msg += string_format( "invalid reload_time %i\n", type->magazine->reload_time );
        }
        if( type->magazine->linkage && ( !factory.has_template( *type->magazine->linkage ) ||
                                         type->magazine->linkage->is_null() ) ) {
            msg += string_format( "invalid linkage property %s\n", type->magazine->linkage->c_str() );
        }
    }
    for( const auto &ammo_variety : type->magazines ) {
        if( ammo_variety.second.empty() ) {
            msg += string_format( "no magazine specified for %s\n", ammo_variety.first.str() );
        }
        for( const itype_id &magazine : ammo_variety.second ) {
            const itype *mag_ptr = factory.find_template( magazine );
            if( mag_ptr == nullptr ) {
                msg += string_format( "magazine \"%s\" specified for \"%s\" does not exist\n",
                                      magazine.str(), ammo_variety.first.str() );
            } else if( !mag_ptr->magazine ) {
                msg += string_format(
                           "magazine \"%s\" specified for \"%s\" is not a magazine\n", magazine.str(),
                           ammo_variety.first.str() );
            } else if( !mag_ptr->magazine->type.count( ammo_variety.first ) ) {
                msg += string_format( "magazine \"%s\" does not take compatible ammo\n",
                                      magazine.str() );
            } else if( mag_ptr->has_flag( flag_SPEEDLOADER ) &&
                       mag_ptr->magazine->capacity != type->gun->clip ) {
                msg += string_format(
                           "speedloader %s capacity (%d) does not match gun capacity (%d).\n",
                           magazine.str(), mag_ptr->magazine->capacity, type->gun->clip );
            } else {
                item( type ).put_in( item( magazine ), pocket_type::MAGAZINE_WELL );
            }
        }
    }
    if( type->tool ) {
        for( const ammotype &at : type->tool->ammo_id ) {
            ctx.check_ammo( msg, at );
        }
        if( !type->tool->revert_msg.empty() && !type->transform_into ) {
            msg += "cannot specify revert_msg without revert_to\n";
        }
        if( !type->tool->subtype.is_empty() && !factory.has_template( type->tool->subtype ) ) {
            msg += string_format( "invalid tool subtype %s\n", type->tool->subtype.str() );
        }
    }
    if( type->bionic && !type->bionic->id.is_valid() ) {
        msg += string_format( "there is no bionic with id %s\n", type->bionic->id.c_str() );
    }
    for( const auto &elem : type->use_methods ) {
        const iuse_actor *actor = elem.second.get_actor_ptr();
        cata_assert( actor );
        if( !actor->is_valid() ) {
            msg += string_format( "item action \"%s\" was not described.\n", actor->type.c_str() );
        }
    }
    const bool could_hold_ammo = type->gun || type->magazine ||
    std::any_of( type->pockets.begin(), type->pockets.end(), []( const pocket_data & p ) {
        return p.type == pocket_type::MAGAZINE;
    } );
    if( could_hold_ammo && !factory.migrations.count( type->id ) && !item_is_blacklisted( type->id ) ) {
        item tmp_item( type );
        if( tmp_item.is_gun() || tmp_item.is_magazine() ) {
            if( itype_id ammo_id = tmp_item.ammo_default() ) {
                tmp_item.ammo_set( ammo_id, 1 );
            }
        }
    }
    if( type->transform_into && ( !factory.has_template( type->transform_into.value().target ) ||
                                  type->transform_into.value().target.is_null() ) ) {
        msg += string_format( "invalid revert_to property %s\n does not exist",
                              type->transform_into.value().target.c_str() );
    }
}

const ccb::sim::items::ItemFinalizePipeline &slot_check_pipeline()
{
    static const ccb::sim::items::ItemFinalizePipeline pipeline = []() {
        ccb::sim::items::ItemFinalizePipeline p;
        constexpr std::array<std::pair<const char *, void( * )( void * )>, 4> stages = {{
            { "organic_and_comestible", &slot_stage_organic_and_comestible },
            { "book_ammo_and_battery", &slot_stage_book_ammo_and_battery },
            { "gun_and_mods", &slot_stage_gun_and_mods },
            { "magazines_tools_and_uses", &slot_stage_magazines_tools_and_uses }
        }};
        for( const auto &[name, fn] : stages ) {
            p.add_stage( name, fn );
        }
        return p;
    }();
    return pipeline;
}

} // namespace

void check_itype_slots_and_links(
    const Item_factory &factory, const itype *type, std::string &msg,
    const std::function<bool( std::string &, const ammotype & )> &check_ammo )
{
    slot_check_ctx ctx{ factory, type, msg, check_ammo };
    slot_check_pipeline().run_all( &ctx );
}

} // namespace ccb::internal::item_core_split

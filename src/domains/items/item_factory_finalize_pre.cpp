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
#include "domains/items/item_crafting_ops.h"
#include "sim/items/item_finalize_pipeline.h"

#include "sim/world/world_runtime.h"
static const ammo_effect_str_id ammo_effect_COOKOFF( "COOKOFF" );
static const ammo_effect_str_id ammo_effect_INCENDIARY( "INCENDIARY" );
static const ammo_effect_str_id ammo_effect_SPECIAL_COOKOFF( "SPECIAL_COOKOFF" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const gun_mode_id gun_mode_MELEE( "MELEE" );
static const item_category_id item_category_ammo( "ammo" );
static const item_category_id item_category_bionics( "bionics" );
static const item_category_id item_category_books( "books" );
static const item_category_id item_category_clothing( "clothing" );
static const item_category_id item_category_drugs( "drugs" );
static const item_category_id item_category_food( "food" );
static const item_category_id item_category_guns( "guns" );
static const item_category_id item_category_magazines( "magazines" );
static const item_category_id item_category_mods( "mods" );
static const item_category_id item_category_other( "other" );
static const item_category_id item_category_tools( "tools" );
static const item_category_id item_category_weapons( "weapons" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_hydrocarbons( "hydrocarbons" );
static const material_id material_junk( "junk" );
static const material_id material_oil( "oil" );
static const skill_id skill_pistol( "pistol" );
static const skill_id skill_rifle( "rifle" );
static const skill_id skill_shotgun( "shotgun" );
static const skill_id skill_smg( "smg" );

static void migrate_mag_from_pockets( itype &def )
{
    for( const pocket_data &pocket : def.pockets ) {
        if( pocket.type == pocket_type::MAGAZINE_WELL ) {
            if( def.gun ) {
                for( const ammotype &atype : def.gun->ammo ) {
                    def.magazine_default.emplace( atype, pocket.default_magazine );
                }
            }
            if( def.magazine ) {
                for( const ammotype &atype : def.magazine->type ) {
                    def.magazine_default.emplace( atype, pocket.default_magazine );
                }
            }
            if( def.tool ) {
                for( const ammotype &atype : def.tool->ammo_id ) {
                    def.magazine_default.emplace( atype, pocket.default_magazine );
                }
            }
        }
    }
}

static item_category_id calc_category( const itype &obj );
static void hflesh_to_flesh( itype &item_template );

namespace
{

struct finalize_pre_ctx {
    Item_factory &factory;
    itype &obj;
    const translation &obj_name;
    itype::FlagsSetType &obj_item_tags;
    nutrients *comestible_nutrition;
    const std::unordered_map<itype_id, ammotype> &migrated_ammo;
    const std::unordered_map<itype_id, itype_id> &migrated_magazines;
    std::map<itype_id, std::set<itype_id>> &tool_subtypes;
    std::function<void( std::map<std::string, use_function> &, const std::string & )> emplace_usage;
    std::function<void( itype & )> apply_flags;
};

void migrate_ammo_set_with(
    const std::unordered_map<itype_id, ammotype> &migrated_ammo,
    std::set<ammotype> &ammoset )
{
    for( auto ammo_type_it = ammoset.begin(); ammo_type_it != ammoset.end(); ) {
        const itype_id default_ammo_type = ammo_type_it->obj().default_ammotype();
        auto maybe_migrated = migrated_ammo.find( default_ammo_type );
        if( maybe_migrated != migrated_ammo.end() ) {
            ammo_type_it = ammoset.erase( ammo_type_it );
            ammoset.insert( maybe_migrated->second );
        } else {
            ++ammo_type_it;
        }
    }
}

void migrate_ammo_map_with(
    const std::unordered_map<itype_id, ammotype> &migrated_ammo,
    std::map<ammotype, int> &ammomap )
{
    for( auto ammo_type_it = ammomap.begin(); ammo_type_it != ammomap.end(); ) {
        const itype_id default_ammo_type = ammo_type_it->first.obj().default_ammotype();
        auto maybe_migrated = migrated_ammo.find( default_ammo_type );
        if( maybe_migrated != migrated_ammo.end() ) {
            int capacity = ammo_type_it->second;
            ammo_type_it = ammomap.erase( ammo_type_it );
            ammomap.emplace( maybe_migrated->second, capacity );
        } else {
            ++ammo_type_it;
        }
    }
}

void pre_stage_weights_and_pockets( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;

    const auto pending_it = ccb::internal::item_core_split::pending_material_weight_adjustments().find(
                                obj.id );
    if( pending_it != ccb::internal::item_core_split::pending_material_weight_adjustments().end() ) {
        for( const ccb::internal::item_core_split::deferred_material_weight_adjustment &adj :
             pending_it->second ) {
            if( adj.original.is_valid() && adj.replacement.is_valid() ) {
                const float density_percent = adj.replacement->density() / adj.original->density();
                const units::mass material_weight = obj.weight * adj.mat_percent;
                const units::mass weight_dif = material_weight * density_percent - material_weight;
                obj.weight += weight_dif;
            }
        }
        ccb::internal::item_core_split::pending_material_weight_adjustments().erase( pending_it );
    }
    if( obj.gunmod && !obj.mod ) {
        obj.mod = cata::make_value<islot_mod>();
    }
    ctx.factory.check_and_create_magazine_pockets( obj );
    ctx.factory.add_special_pockets( obj );
    if( obj.magazines.empty() ) {
        migrate_mag_from_pockets( obj );
    }
    if( obj.magazine && obj.magazine->capacity == 0 ) {
        int largest = 0;
        for( pocket_data &pocket : obj.pockets ) {
            for( const ammotype &atype : obj.magazine->type ) {
                int current = pocket.ammo_restriction[atype];
                largest = largest < current ? current : largest;
            }
        }
        obj.magazine->capacity = largest;
    }
    if( obj.relic_data ) {
        obj.relic_data->finalize();
    }
    if( obj.seed ) {
        obj.seed->finalize();
    }
    if( obj.count_by_charges() ) {
        ctx.obj_item_tags.insert( flag_NO_REPAIR );
    }
    if( !obj.melee.damage_map.empty() ) {
        obj.melee.finalize();
    }
    if( obj.thrown_damage.empty() ) {
        obj.thrown_damage.add_damage( damage_bash, obj.melee.damage_map[damage_bash] * 0.75 );
    }
    if( obj.has_flag( flag_STAB ) ) {
        debugmsg( "The \"STAB\" flag used on %s is obsolete, add a \"stab\" value in the \"melee_damage\" object instead.",
                  obj.id.c_str() );
    }
}

void pre_stage_usages_and_defaults( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;

    for( itype_variant_data &var : obj.variants ) {
        if( var.alt_name.empty() ) {
            var.alt_name = ctx.obj_name;
        }
        if( var.alt_description.empty() ) {
            var.alt_description = obj.description;
        }
    }
    for( const auto &q : obj.qualities ) {
        for( const auto &u : q.first.obj().usages ) {
            if( q.second.level >= u.first ) {
                ctx.emplace_usage( obj.use_methods, u.second );
                obj.ammo_scale.emplace( u.second, 0 );
            }
        }
    }
    for( const auto &q : obj.charged_qualities ) {
        for( const auto &u : q.first.obj().usages ) {
            if( q.second.level >= u.first ) {
                ctx.emplace_usage( obj.use_methods, u.second );
            }
        }
    }
    if( obj.mod ) {
        std::string func = obj.gunmod ? "GUNMOD_ATTACH" : "TOOLMOD_ATTACH";
        ctx.emplace_usage( obj.use_methods, func );
        obj.ammo_scale.emplace( func, 0 );
    } else if( obj.gun ) {
        const std::string func = "detach_gunmods";
        ctx.emplace_usage( obj.use_methods, func );
        obj.ammo_scale.emplace( func, 0 );
        const std::string func2 = "modify_gunmods";
        ctx.emplace_usage( obj.use_methods, func2 );
        obj.ammo_scale.emplace( func2, 0 );
    }
    if( obj.gunmod && obj.gunmod->aim_speed >= 0 && obj.gunmod->field_of_view <= 0 ) {
        if( obj.gunmod->aim_speed > 6 ) {
            obj.gunmod->aim_speed_modifier = 5 * ( obj.gunmod->aim_speed - 6 );
            obj.gunmod->field_of_view = 480;
        } else {
            obj.gunmod->field_of_view = 480 - 30 * ( 6 - obj.gunmod->aim_speed );
        }
    }
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "NO_FAULTS" ) ) {
        obj.faults.clear();
    }
    if( !obj.category_force.is_valid() || obj.category_force.is_empty() ) {
        obj.category_force = calc_category( obj );
    }
    if( obj.price_post < 0_cent ) {
        obj.price_post = obj.price;
    }
    if( obj.integral_volume < 0_ml ) {
        obj.integral_volume = obj.volume;
    }
    if( obj.integral_weight < 0_gram ) {
        obj.integral_weight = obj.weight;
    }
    if( obj.count_by_charges() ) {
        if( obj.is_stackable() && obj.stack_size == 0 ) {
            obj.stack_size = 1;
        }
        if( obj.comestible ) {
            obj.stack_size = obj.comestible->stack_size;
        } else if( obj.ammo ) {
            obj.stack_size = obj.ammo->stack_size;
        }
        if( obj.stack_size == 0 ) {
            obj.stack_size = obj.charges_default();
        }
    }
    if( obj.tool && obj.tool->def_charges > obj.tool->max_charges ) {
        debugmsg( "initial_charges is larger than max_charges for %s", obj.id.str() );
    }
    if( obj.volume <= 0_ml ) {
        if( ccb::internal::item_core_split::is_physical( obj ) ) {
            debugmsg( "item %s has zero volume (if zero volume is intentional "
                      "you can suppress this error with the ZERO_WEIGHT "
                      "flag)\n", obj.id.str() );
        }
        obj.volume = units::from_milliliter( 1 );
    }
}

void pre_stage_comestible_and_ammo( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;

    if( obj.comestible && ctx.comestible_nutrition != nullptr ) {
        ctx.comestible_nutrition->calories *= 1000;
        ctx.comestible_nutrition->finalize_vitamins();
        bool is_not_boring = false;
        float specific_heat_solid = 0.0f;
        float specific_heat_liquid = 0.0f;
        float latent_heat = 0.0f;
        int mat_total = 0;
        for( const std::pair<const material_id, int> &pair : obj.materials ) {
            specific_heat_solid += pair.first->specific_heat_solid() * pair.second;
            specific_heat_liquid += pair.first->specific_heat_liquid() * pair.second;
            latent_heat += pair.first->latent_heat() * pair.second;
            mat_total += pair.second;
            is_not_boring = is_not_boring || pair.first == material_junk;
        }
        obj.comestible->specific_heat_liquid = specific_heat_liquid / mat_total;
        obj.comestible->specific_heat_solid = specific_heat_solid / mat_total;
        obj.comestible->latent_heat = latent_heat / mat_total;
        if( obj.comestible->monotony_penalty == -1 ) {
            obj.comestible->monotony_penalty = is_not_boring ? 0 : 2;
        }
    }
    if( obj.bionic ) {
        obj.bionic->id = bionic_id( obj.id.str() );
    }
    if( obj.ammo ) {
        if( obj.ammo->loudness < 0 ) {
            obj.ammo->loudness = obj.ammo->range * 2;
            for( const damage_unit &du : obj.ammo->damage ) {
                obj.ammo->loudness += ( du.amount + du.res_pen ) * 2;
            }
        }
        const auto &mats = obj.materials;
        if( mats.find( material_hydrocarbons ) == mats.end() &&
            mats.find( material_oil ) == mats.end() ) {
            const auto &ammo_effects = obj.ammo->ammo_effects;
            obj.ammo->cookoff = ammo_effects.count( ammo_effect_INCENDIARY ) > 0 ||
                                ammo_effects.count( ammo_effect_COOKOFF ) > 0;
            obj.ammo->special_cookoff = ammo_effects.count( ammo_effect_SPECIAL_COOKOFF ) > 0;
        } else {
            obj.ammo->cookoff = false;
            obj.ammo->special_cookoff = false;
        }
        if( obj.ammo->count > 1 && obj.ammo->shot_damage.total_damage() < 1.0f ) {
            if( obj.ammo->shot_damage.damage_units.empty() ) {
                obj.ammo->shot_damage.damage_units.emplace_back( damage_bullet, 0.1f );
            }
            obj.ammo->count = obj.ammo->count * obj.ammo->shot_damage.total_damage();
            obj.ammo->shot_damage.damage_units.front().amount = 1.0f;
        }
    }
}

void pre_stage_magazine_and_mod_migrations( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;

    if( obj.magazine ) {
        if( obj.magazine->default_ammo.is_null() ) {
            obj.magazine->default_ammo = ammotype( *obj.magazine->type.begin() )->default_ammotype();
        }
        migrate_ammo_set_with( ctx.migrated_ammo, obj.magazine->type );
        auto maybe_migrated = ctx.migrated_ammo.find( obj.magazine->default_ammo );
        if( maybe_migrated != ctx.migrated_ammo.end() ) {
            obj.magazine->default_ammo = maybe_migrated->second.obj().default_ammotype();
        }
        for( pocket_data &magazine : obj.pockets ) {
            if( magazine.type == pocket_type::MAGAZINE ) {
                migrate_ammo_map_with( ctx.migrated_ammo, magazine.ammo_restriction );
            }
        }
        for( const ammotype &am : obj.magazine->type ) {
            auto temp_vec = Item_factory::find( [am]( const itype & e ) {
                return e.ammo && !item_is_blacklisted( e.get_id() ) && e.ammo->type == am;
            } );
            for( const itype *val : temp_vec ) {
                obj.magazine->cached_ammos[am].insert( val->get_id() );
            }
        }
    }
    for( auto kv : obj.magazines ) {
        for( auto mag_it = kv.second.begin(); mag_it != kv.second.end(); ) {
            auto maybe_migrated = ctx.migrated_magazines.find( *mag_it );
            if( maybe_migrated != ctx.migrated_magazines.end() ) {
                mag_it = kv.second.erase( mag_it );
                kv.second.insert( kv.second.begin(), maybe_migrated->second );
            } else {
                ++mag_it;
            }
        }
    }
    for( auto kv : obj.magazine_default ) {
        auto maybe_migrated = ctx.migrated_magazines.find( kv.second );
        if( maybe_migrated != ctx.migrated_magazines.end() ) {
            kv.second = maybe_migrated->second;
        }
    }
    if( obj.mod ) {
        migrate_ammo_set_with( ctx.migrated_ammo, obj.mod->acceptable_ammo );
        migrate_ammo_set_with( ctx.migrated_ammo, obj.mod->ammo_modifier );
        for( auto kv = obj.mod->magazine_adaptor.begin(); kv != obj.mod->magazine_adaptor.end(); ) {
            auto maybe_migrated = ctx.migrated_ammo.find( kv->first.obj().default_ammotype() );
            if( maybe_migrated != ctx.migrated_ammo.end() ) {
                for( const itype_id &compatible_mag : kv->second ) {
                    obj.mod->magazine_adaptor[maybe_migrated->second].insert( compatible_mag );
                }
                kv = obj.mod->magazine_adaptor.erase( kv );
            } else {
                ++kv;
            }
        }
    }
}

void pre_stage_gun_slot( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;
    if( !obj.gun ) {
        return;
    }

    for( auto ammo_type_it = obj.gun->ammo.begin(); ammo_type_it != obj.gun->ammo.end(); ) {
        auto maybe_migrated = ctx.migrated_ammo.find( ammo_type_it->obj().default_ammotype() );
        if( maybe_migrated != ctx.migrated_ammo.end() ) {
            const ammotype old_ammo = *ammo_type_it;
            ammo_type_it = obj.gun->ammo.erase( ammo_type_it );
            const ammotype &new_ammo = maybe_migrated->second;
            obj.gun->ammo.insert( obj.gun->ammo.begin(), new_ammo );
            auto old_mag_it = obj.magazines.find( old_ammo );
            if( old_mag_it != obj.magazines.end() ) {
                for( const itype_id &old_mag : old_mag_it->second ) {
                    obj.magazines[new_ammo].insert( old_mag );
                }
                obj.magazines.erase( old_ammo );
            }
            auto old_default_mag_it = obj.magazine_default.find( old_ammo );
            if( old_default_mag_it != obj.magazine_default.end() ) {
                const itype_id &old_default_mag = old_default_mag_it->second;
                obj.magazine_default[new_ammo] = old_default_mag;
                obj.magazine_default.erase( old_ammo );
            }
        } else {
            ++ammo_type_it;
        }
    }
    for( const pocket_data &pocket : obj.pockets ) {
        if( pocket.type != pocket_type::MAGAZINE_WELL ) {
            continue;
        }
        for( const itype_id &mag_type_id : pocket.item_id_restriction ) {
            if( !item_is_blacklisted( mag_type_id ) && !item_is_blacklisted( obj.id ) ) {
                islot_magazine::compatible_guns[mag_type_id].insert( obj.id );
            }
        }
    }
    for( pocket_data &magazine : obj.pockets ) {
        if( magazine.type == pocket_type::MAGAZINE ) {
            migrate_ammo_map_with( ctx.migrated_ammo, magazine.ammo_restriction );
        }
    }
    const auto defmode_name = [&]() {
        if( obj.gun->clip == 1 ) {
            return to_translation( "manual" );
        } else if( obj.gun->skill_used == skill_pistol && obj.has_flag( flag_RELOAD_ONE ) ) {
            return to_translation( "revolver" );
        } else {
            return to_translation( "semi-auto" );
        }
    };
    obj.gun->modes.emplace( gun_mode_DEFAULT,
                            gun_modifier_data( defmode_name(), 1, std::set<std::string>() ) );
    if( obj.has_flag( flag_REACH_ATTACK ) ) {
        obj.gun->modes.emplace( gun_mode_MELEE,
                                gun_modifier_data( to_translation( "melee" ), 1, { "MELEE" } ) );
    }
    if( obj.gun->handling < 0 ) {
        if( obj.gun->skill_used == skill_rifle ||
            obj.gun->skill_used == skill_smg ||
            obj.gun->skill_used == skill_shotgun ) {
            obj.gun->handling = 20;
        } else {
            obj.gun->handling = 10;
        }
    }
    for( const ammotype &am : obj.gun->ammo ) {
        auto temp_vec = Item_factory::find( [am]( const itype & e ) {
            return e.ammo && !item_is_blacklisted( e.get_id() ) && e.ammo->type == am;
        } );
        for( const itype *val : temp_vec ) {
            obj.gun->cached_ammos[am].insert( val->get_id() );
        }
    }
    const int max_recoil = static_cast<int>( MAX_RECOIL );
    if( obj.gun->sight_dispersion > max_recoil ) {
        obj.gun->sight_dispersion = max_recoil;
    }
    if( obj.gun->durability > 10 ) {
        obj.gun->durability = 10;
    }
}

void pre_stage_flags_vitamins_and_trailing( void *raw )
{
    finalize_pre_ctx &ctx = *static_cast<finalize_pre_ctx *>( raw );
    itype &obj = ctx.obj;

    ctx.apply_flags( obj );
    if( obj.comestible && ctx.comestible_nutrition != nullptr ) {
        std::map<vitamin_id, int> vitamins = ctx.comestible_nutrition->vitamins();
        if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                               "NO_VITAMINS" ) ) {
            for( auto &vit : vitamins ) {
                if( vit.first->type() == vitamin_type::VITAMIN ) {
                    ctx.comestible_nutrition->set_vitamin( vit.first, 0 );
                }
            }
        } else if( vitamins.empty() && obj.comestible->healthy >= 0 ) {
            int healthy = std::max( obj.comestible->healthy, 1 ) * 10;
            auto mat = obj.materials;
            for( const vitamin &v : vitamin::all() ) {
                if( !vitamins.count( v.id ) ) {
                    for( const auto &m : mat ) {
                        double amount = m.first->vitamin( v.id ) * healthy / mat.size();
                        ctx.comestible_nutrition->add_vitamin( v.id, std::ceil( amount ) );
                    }
                }
            }
        }
    }
    for( itype_id it = obj.id; it->tool && it->tool->subtype.is_valid(); it = it->tool->subtype ) {
        ctx.tool_subtypes[ it->tool->subtype ].insert( obj.id );
    }
    for( auto &e : obj.use_methods ) {
        e.second.get_actor_ptr()->finalize( obj.id );
    }
    if( obj.drop_action.get_actor_ptr() != nullptr ) {
        obj.drop_action.get_actor_ptr()->finalize( obj.id );
    }
    if( obj.book && obj.ememory_size == 0_KB ) {
        obj.ememory_size = 20_KB * ccb::domains::items::pages_in_book( obj );
    }
    if( obj.can_use( "MA_MANUAL" ) && obj.book && obj.book->martial_art.is_null() &&
        string_starts_with( obj.get_id().str(), "manual_" ) ) {
        obj.book->martial_art = matype_id( "style_" + obj.get_id().str().substr( 7 ) );
    }
    if( obj.can_use( "link_up" ) ) {
        obj.ammo_scale.emplace( "link_up", 0 );
    }
    if( obj.longest_side == -1_mm ) {
        units::volume effective_volume = obj.count_by_charges() &&
                                         obj.stack_size > 0 ? ( obj.volume / obj.stack_size ) : obj.volume;
        obj.longest_side = units::default_length_from_volume<int>( effective_volume );
    }
}

const ccb::sim::items::ItemFinalizePipeline &finalize_pre_pipeline()
{
    static const ccb::sim::items::ItemFinalizePipeline pipeline = []() {
        ccb::sim::items::ItemFinalizePipeline p;
        constexpr std::array<std::pair<const char *, void( * )( void * )>, 6> stages = {{
            { "weights_and_pockets", &pre_stage_weights_and_pockets },
            { "usages_and_defaults", &pre_stage_usages_and_defaults },
            { "comestible_and_ammo", &pre_stage_comestible_and_ammo },
            { "magazine_and_mod_migrations", &pre_stage_magazine_and_mod_migrations },
            { "gun_slot", &pre_stage_gun_slot },
            { "flags_vitamins_and_trailing", &pre_stage_flags_vitamins_and_trailing }
        }};
        for( const auto &[name, fn] : stages ) {
            p.add_stage( name, fn );
        }
        return p;
    }();
    return pipeline;
}

} // namespace

void Item_factory::finalize_pre( itype &obj )
{
    finalize_pre_ctx ctx{
        *this,
        obj,
        obj.name,
        obj.item_tags,
        obj.comestible ? &obj.comestible->default_nutrition : nullptr,
        migrated_ammo,
        migrated_magazines,
        tool_subtypes,
        [this]( std::map<std::string, use_function> &container, const std::string & iuse_id ) {
            emplace_usage( container, iuse_id );
        },
        []( itype & target ) {
            set_allergy_flags( target );
            hflesh_to_flesh( target );
            npc_implied_flags( target );
        }
    };
    finalize_pre_pipeline().run_all( &ctx );
}

void Item_factory::register_cached_uses( const itype &obj )
{
    for( const auto &e : obj.use_methods ) {
        // can this item function as a repair tool?
        if( repair_actions.count( e.first ) ) {
            repair_tools.insert( obj.id );
        }

        // can this item be used to repair complex firearms?
        if( e.first == "GUN_REPAIR" ) {
            gun_tools.insert( obj.id );
        }
    }
}

static void hflesh_to_flesh( itype &item_template )
{
    auto &mats = item_template.materials;
    const size_t old_size = mats.size();
    int ports = 0;
    for( auto mat = mats.begin(); mat != mats.end(); ) {
        if( mat->first == material_hflesh ) {
            ports += mat->second;
            mat = mats.erase( mat );
        } else {
            mat++;
        }
    }
    // Only add "flesh" material if not already present
    if( old_size != mats.size() &&
        mats.find( material_flesh ) == mats.end() ) {
        mats.emplace( "flesh", ports );
    }
}

static item_category_id calc_category( const itype &obj )
{
    if( obj.gun && !obj.gunmod ) {
        return item_category_guns;
    }
    if( obj.magazine ) {
        return item_category_magazines;
    }
    if( obj.ammo ) {
        return item_category_ammo;
    }
    if( obj.tool ) {
        return item_category_tools;
    }
    if( obj.armor ) {
        return item_category_clothing;
    }
    if( obj.comestible ) {
        return obj.comestible->comesttype == "MED" ?
               item_category_drugs : item_category_food;
    }
    if( obj.book ) {
        return item_category_books;
    }
    if( obj.gunmod ) {
        return item_category_mods;
    }
    if( obj.bionic ) {
        return item_category_bionics;
    }

    bool weap = std::any_of( obj.melee.damage_map.begin(), obj.melee.damage_map.end(),
    []( const std::pair < const damage_type_id, float > &qty ) {
        return qty.second > MELEE_STAT;
    } );

    return weap ? item_category_weapons : item_category_other;
}

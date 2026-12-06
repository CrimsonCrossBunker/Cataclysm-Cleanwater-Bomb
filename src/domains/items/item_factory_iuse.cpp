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
#include "domains/character/character.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/items/item_crafting_ops.h"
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

static const item_group_id Item_spawn_data_EMPTY_GROUP( "EMPTY_GROUP" );

namespace
{
class iuse_function_wrapper : public iuse_actor
{
    private:
        use_function_pointer cpp_function;
    public:
        iuse_function_wrapper( const std::string &type, const use_function_pointer f )
            : iuse_actor( type ), cpp_function( f ) { }

        ~iuse_function_wrapper() override = default;
        std::optional<int> use( Character *p, item &it, map *here,
                                const tripoint_bub_ms &pos ) const override {
            if( it.runtime_state().world == nullptr ) {
                ccb::sim::WorldRuntime *const wr =
                    ( p != nullptr && p->world() != nullptr ) ? p->world() :
                    ( here != nullptr ? ccb::sim::map_world( *here ) : nullptr );
                if( wr != nullptr ) {
                    ccb::domains::items::bind_item_world( it, wr );
                }
            }
            return cpp_function( p, &it, pos );
        }
        std::unique_ptr<iuse_actor> clone() const override {
            return std::make_unique<iuse_function_wrapper>( *this );
        }
        bool is_function_wrapper() const override {
            return true;
        }

        bool is_immediate_consumption() const override {
            // These native callbacks use the supplied Character and finish
            // immediately. Keep UI/target selection and activity starters out.
            static const use_function_pointer immediate[] = {
                &iuse::antibiotic, &iuse::weak_antibiotic, &iuse::strong_antibiotic,
                &iuse::antifungal, &iuse::antiparasitic, &iuse::anticonvulsant,
                &iuse::xanax, &iuse::prozac, &iuse::thorazine, &iuse::coke,
                &iuse::meth, &iuse::flumed, &iuse::flusleep, &iuse::flu_vaccine,
                &iuse::eyedrops, &iuse::chew, &iuse::smoking, &iuse::ecig
            };
            return std::find( std::begin( immediate ), std::end( immediate ), cpp_function ) !=
                   std::end( immediate );
        }

        bool supports_owned_activation() const override {
            return is_immediate_consumption() || cpp_function == &iuse::crowbar ||
                   cpp_function == &iuse::crowbar_weak || cpp_function == &iuse::pickaxe ||
                   cpp_function == &iuse::jackhammer || cpp_function == &iuse::pick_lock ||
                   cpp_function == &iuse::remoteveh || cpp_function == &iuse::radiocontrol ||
                   cpp_function == &iuse::towel || cpp_function == &iuse::unfold_generic ||
                   cpp_function == &iuse::weather_tool || cpp_function == &iuse::hacksaw ||
                   cpp_function == &iuse::oxytorch || cpp_function == &iuse::boltcutters ||
                   cpp_function == &iuse::chop_tree || cpp_function == &iuse::chop_logs ||
                   cpp_function == &iuse::lumber || cpp_function == &iuse::makemound;
        }

        bool valid_activation_choices( const item_activation_choices &choices,
                                       const time_point &now = calendar::turn_zero ) const override {
            if( cpp_function == &iuse::lumber ) {
                item_activation_choices remaining = choices;
                remaining.lumber.reset();
                return choices.lumber && remaining.empty();
            }
            if( cpp_function == &iuse::radiocontrol ) {
                return choices.radio && *choices.radio >= 0 && *choices.radio <= 3 &&
                       !choices.timer_seconds && choices.remote_vehicle_action.empty() && !choices.remote_vehicle_uid &&
                       !choices.fire_target && !choices.fire_tinder && !choices.lumber && !choices.salvage &&
                       choices.salvage_batch.empty();
            }
            return cpp_function == &iuse::remoteveh ? valid_remote_vehicle_choices( choices ) :
                   iuse_actor::valid_activation_choices( choices, now );
        }

        std::optional<int> use_with_choices( Character *who, item &source, map *here,
                                             const tripoint_bub_ms &position,
                                             const item_activation_choices &choices ) const override {
            const time_point now = calendar::now(
                                       who != nullptr && who->world() != nullptr ? who->world() :
                                       ( here != nullptr ? ccb::sim::map_world( *here ) : nullptr ) );
            if( cpp_function == &iuse::lumber ) {
                return who && valid_activation_choices( choices, now ) &&
                       start_plank_work( *who, locate_cutting_tool( *who, source ), *choices.lumber ) ?
                       std::optional<int>( 1 ) : std::nullopt;
            }
            if( cpp_function == &iuse::remoteveh ) {
                return who ? begin_remote_vehicle_access( *who, source, choices ) : std::nullopt;
            }
            if( cpp_function == &iuse::radiocontrol ) {
                return valid_activation_choices( choices, now ) ?
                       iuse::radiocontrol_action( who, &source, *choices.radio ) : std::nullopt;
            }
            return iuse_actor::use_with_choices( who, source, here, position, choices );
        }

        void load( const JsonObject &, const std::string & ) override {}
};

class iuse_function_wrapper_with_info : public iuse_function_wrapper
{
    private:
        translation info_string;
    public:
        iuse_function_wrapper_with_info(
            const std::string &type, const use_function_pointer f, const translation &info )
            : iuse_function_wrapper( type, f ), info_string( info ) { }

        void info( const item &, std::vector<iteminfo> &info ) const override {
            info.emplace_back( "DESCRIPTION", info_string.translated() );
        }
        std::unique_ptr<iuse_actor> clone() const override {
            return std::make_unique<iuse_function_wrapper_with_info>( *this );
        }
};
} // namespace

use_function::use_function( const std::string &type, const use_function_pointer f )
    : use_function( std::make_unique<iuse_function_wrapper>( type, f ) ) {}

bool Item_factory::has_iuse( const item_action_id &type )
{
    return iuse_function_list.find( type ) != iuse_function_list.end();
}

bool Item_factory::has_parameterless_iuse( const item_action_id &type )
{
    const auto it = iuse_function_list.find( type );
    return it != iuse_function_list.end() && it->second.get_actor_ptr() != nullptr &&
           it->second.get_actor_ptr()->is_function_wrapper();
}

void Item_factory::add_iuse( const std::string &type, const use_function_pointer f )
{
    iuse_function_list[ type ] = use_function( type, f );
}

void Item_factory::add_iuse( const std::string &type, const use_function_pointer f,
                             const translation &info )
{
    iuse_function_list[ type ] =
        use_function( std::make_unique<iuse_function_wrapper_with_info>( type, f, info ) );
}

void Item_factory::add_actor( std::unique_ptr<iuse_actor> ptr )
{
    std::string type = ptr->type;
    iuse_function_list[type] = use_function( std::move( ptr ) );
}

use_function Item_factory::usage_from_string( const std::string &type )
{
    auto func = iuse_function_list.find( type );
    if( func != iuse_function_list.end() ) {
        return func->second;
    }

    // Otherwise, return a hardcoded function we know exists (hopefully)
    debugmsg( "Received unrecognized iuse function %s, using iuse::none instead", type.c_str() );
    return use_function();
}

// Helper to safely look up and store iuse actions.
void Item_factory::emplace_usage( std::map<std::string, use_function> &container,
                                  const std::string &iuse_id )
{
    use_function use_func = usage_from_string( iuse_id );
    if( use_func ) {
        container.emplace( iuse_id, use_func );
    }
}

use_function Item_factory::read_use_function( const JsonObject &jo,
        std::map<std::string, int> &ammo_scale,
        std::string &type )
{
    if( type == "repair_item" ) {
        type = jo.get_string( "item_action_type" ); //NOTE: replaces type
        if( !has_iuse( type ) ) {
            add_actor( std::make_unique<repair_item_actor>( type ) );
            repair_actions.insert( type );
        }
    }
    use_function method = usage_from_string( type );

    if( method ) {
        if( jo.has_int( "ammo_scale" ) ) {
            ammo_scale.emplace( type, static_cast<int>( jo.get_float( "ammo_scale" ) ) );
        }
    }
    return method;
}

namespace
{

struct iuse_fn_entry {
    const char *id;
    use_function_pointer fn;
};

constexpr iuse_fn_entry builtin_iuse_entries[] = {
    { "ACIDBOMB_ACT", &iuse::acidbomb_act },
    { "ADRENALINE_INJECTOR", &iuse::adrenaline_injector },
    { "AFS_TRANSLOCATOR", &iuse::afs_translocator },
    { "ANTIBIOTIC", &iuse::antibiotic },
    { "ANTICONVULSANT", &iuse::anticonvulsant },
    { "ANTIFUNGAL", &iuse::antifungal },
    { "ANTIPARASITIC", &iuse::antiparasitic },
    { "BELL", &iuse::bell },
    { "BLECH", &iuse::blech },
    { "BLECH_BECAUSE_UNCLEAN", &iuse::blech_because_unclean },
    { "BOLTCUTTERS", &iuse::boltcutters },
    { "CAMERA", &iuse::camera },
    { "CAN_GOO", &iuse::can_goo },
    { "COIN_FLIP", &iuse::coin_flip },
    { "DIRECTIONAL_HOLOGRAM", &iuse::directional_hologram },
    { "CAPTURE_MONSTER_ACT", &iuse::capture_monster_act },
    { "CAPTURE_MONSTER_VEH", &iuse::capture_monster_veh },
    { "CHEW", &iuse::chew },
    { "RPGDIE", &iuse::rpgdie },
    { "CHANGE_EYES", &iuse::change_eyes },
    { "CHANGE_SKIN", &iuse::change_skin },
    { "CHOP_TREE", &iuse::chop_tree },
    { "CHOP_LOGS", &iuse::chop_logs },
    { "CLEAR_RUBBLE", &iuse::clear_rubble },
    { "COKE", &iuse::coke },
    { "CROWBAR", &iuse::crowbar },
    { "CROWBAR_WEAK", &iuse::crowbar_weak },
    { "DATURA", &iuse::datura },
    { "DIG", &iuse::dig },
    { "DIRECTIONAL_ANTENNA", &iuse::directional_antenna },
    { "DISASSEMBLE", &iuse::disassemble },
    { "CRAFT", &iuse::craft },
    { "DOG_WHISTLE", &iuse::dog_whistle },
    { "DOLLCHAT", &iuse::talking_doll },
    { "E_FILE_DEVICE", &iuse::efiledevice },
    { "ECIG", &iuse::ecig },
    { "EHANDCUFFS", &iuse::ehandcuffs },
    { "EHANDCUFFS_TICK", &iuse::ehandcuffs_tick },
    { "EBOOKSAVE", &iuse::ebooksave },
    { "EMF_PASSIVE_ON", &iuse::emf_passive_on },
    { "EXTINGUISHER", &iuse::extinguisher },
    { "EYEDROPS", &iuse::eyedrops },
    { "FILL_PIT", &iuse::fill_pit },
    { "FIRECRACKER_PACK_ACT", &iuse::firecracker_pack_act },
    { "FISH_ROD", &iuse::fishing_rod },
    { "FISH_TRAP", &iuse::fish_trap },
    { "FISH_TRAP_TICK", &iuse::fish_trap_tick },
    { "FITNESS_CHECK", &iuse::fitness_check },
    { "FLUMED", &iuse::flumed },
    { "FLUSLEEP", &iuse::flusleep },
    { "FLU_VACCINE", &iuse::flu_vaccine },
    { "FOODPERSON", &iuse::foodperson },
    { "FOODPERSON_VOICE", &iuse::foodperson_voice },
    { "FUNGICIDE", &iuse::fungicide },
    { "GASMASK", &iuse::gasmask },
    { "GEIGER", &iuse::geiger },
    { "GEIGER_ACTIVE", &iuse::geiger_active },
    { "GRANADE_ACT", &iuse::granade_act },
    { "GRENADE_INC_ACT", &iuse::grenade_inc_act },
    { "GUN_REPAIR", &iuse::gun_repair },
    { "GUNMOD_ATTACH", &iuse::gunmod_attach },
    { "TOOLMOD_ATTACH", &iuse::toolmod_attach },
    { "HACKSAW", &iuse::hacksaw },
    { "HEATPACK", &iuse::heatpack },
    { "HEAT_FOOD", &iuse::heat_food },
    { "HONEYCOMB", &iuse::honeycomb },
    { "HOTPLATE", &iuse::hotplate },
    { "HOTPLATE_ATOMIC", &iuse::hotplate_atomic },
    { "INHALER", &iuse::inhaler },
    { "JACKHAMMER", &iuse::jackhammer },
    { "JET_INJECTOR", &iuse::jet_injector },
    { "LUMBER", &iuse::lumber },
    { "MACE", &iuse::mace },
    { "MAGIC_8_BALL", &iuse::magic_8_ball },
    { "MEASURE_RESONANCE", &iuse::measure_resonance },
    { "CHANGE_OUTFIT", &iuse::change_outfit },
    { "PLAY_GAME", &iuse::play_game },
    { "MAKEMOUND", &iuse::makemound },
    { "DIG_CHANNEL", &iuse::dig_channel },
    { "MARLOSS", &iuse::marloss },
    { "MARLOSS_GEL", &iuse::marloss_gel },
    { "MARLOSS_SEED", &iuse::marloss_seed },
    { "MA_MANUAL", &iuse::ma_manual },
    { "MANAGE_EXOSUIT", &iuse::manage_exosuit },
    { "MEDITATE", &iuse::meditate },
    { "METH", &iuse::meth },
    { "MININUKE", &iuse::mininuke },
    { "MOP", &iuse::mop },
    { "MP3_ON", &iuse::mp3_on },
    { "MULTICOOKER", &iuse::multicooker },
    { "MULTICOOKER_TICK", &iuse::multicooker_tick },
    { "MYCUS", &iuse::mycus },
    { "NOISE_EMITTER_ON", &iuse::noise_emitter_on },
    { "OXYGEN_BOTTLE", &iuse::oxygen_bottle },
    { "OXYTORCH", &iuse::oxytorch },
    { "PACK_CBM", &iuse::pack_cbm },
    { "PACK_ITEM", &iuse::pack_item },
    { "PAPR_BLOWER", &iuse::papr_blower },
    { "PAPR_MASK", &iuse::papr_mask },
    { "PAPR_MASK_ACTIVATE", &iuse::papr_mask_activate },
    { "PETFOOD", &iuse::petfood },
    { "PICK_LOCK", &iuse::pick_lock },
    { "PICKAXE", &iuse::pickaxe },
    { "PLANTBLECH", &iuse::plantblech },
    { "POISON", &iuse::poison },
    { "PORTABLE_GAME", &iuse::portable_game },
    { "PORTAL", &iuse::portal },
    { "POST_UP", &iuse::post_up },
    { "PROZAC", &iuse::prozac },
    { "PURIFY_SMART", &iuse::purify_smart },
    { "RADGLOVE", &iuse::radglove },
    { "RADIOCAR", &iuse::radiocar },
    { "RADIOCONTROL", &iuse::radiocontrol },
    { "RADIOCONTROL_TICK", &iuse::radiocontrol_tick },
    { "RADIO_MOD", &iuse::radio_mod },
    { "RADIO_ON", &iuse::radio_on },
    { "RADIO_TICK", &iuse::radio_tick },
    { "BINDER_ADD_RECIPE", &iuse::binder_add_recipe },
    { "BINDER_MANAGE_RECIPE", &iuse::binder_manage_recipe },
    { "REMOTEVEH", &iuse::remoteveh },
    { "REMOTEVEH_TICK", &iuse::remoteveh_tick },
    { "REMOVE_ALL_MODS", &iuse::remove_all_mods },
    { "ROBOTCONTROL", &iuse::robotcontrol },
    { "SCBA_MASK", &iuse::scba_mask },
    { "SCBA_MASK_ACTIVATE", &iuse::scba_mask_activate },
    { "SCBA_TANK_ACTIVATE", &iuse::scba_tank_activate },
    { "SEED", &iuse::seed },
    { "SEWAGE", &iuse::sewage },
    { "SIPHON", &iuse::siphon },
    { "SMOKING", &iuse::smoking },
    { "SOLARPACK", &iuse::solarpack },
    { "SOLARPACK_OFF", &iuse::solarpack_off },
    { "SPRAY_CAN", &iuse::spray_can },
    { "STIMPACK", &iuse::stimpack },
    { "STRONG_ANTIBIOTIC", &iuse::strong_antibiotic },
    { "TAZER", &iuse::tazer },
    { "TELEPORT", &iuse::teleport },
    { "THORAZINE", &iuse::thorazine },
    { "TOWEL", &iuse::towel },
    { "UNFOLD_GENERIC", &iuse::unfold_generic },
    { "CALL_OF_TINDALOS", &iuse::call_of_tindalos },
    { "BLOOD_DRAW", &iuse::blood_draw },
    { "VIBE", &iuse::vibe },
    { "VIEW_PHOTOS", &iuse::view_photos },
    { "VIEW_RECIPES", &iuse::view_recipes },
    { "HAND_CRANK", &iuse::hand_crank },
    { "VORTEX", &iuse::vortex },
    { "WASH_SOFT_ITEMS", &iuse::wash_soft_items },
    { "WASH_HARD_ITEMS", &iuse::wash_hard_items },
    { "WASH_ALL_ITEMS", &iuse::wash_all_items },
    { "HEAT_LIQUID_ITEMS", &iuse::heat_liquid_items },
    { "HEAT_SOLID_ITEMS", &iuse::heat_solid_items },
    { "HEAT_ALL_ITEMS", &iuse::heat_all_items },
    { "WATER_PURIFIER", &iuse::water_purifier },
    { "WEAK_ANTIBIOTIC", &iuse::weak_antibiotic },
    { "WEATHER_TOOL", &iuse::weather_tool },
    { "SEXTANT", &iuse::sextant },
    { "XANAX", &iuse::xanax },
    { "BREAK_STICK", &iuse::break_stick },
    { "LUX_METER", &iuse::lux_meter },
    { "DBG_LUX_METER", &iuse::dbg_lux_meter },
    { "CALORIES_INTAKE_TRACKER", &iuse::calories_intake_tracker },
    { "VOLTMETER", &iuse::voltmeter }
};

template<typename... Actors>
void register_iuse_actors()
{
    ( Item_factory::add_actor( std::make_unique<Actors>() ), ... );
}

} // namespace

void Item_factory::init()
{
    for( const iuse_fn_entry &entry : builtin_iuse_entries ) {
        add_iuse( entry.id, entry.fn );
    }
    add_iuse( "GASMASK_ACTIVATE", &iuse::gasmask_activate,
              to_translation( "Can be activated to <good>increase environmental "
                              "protection</good>.  Will consume charges when active, "
                              "but <info>only when environmental hazards are "
                              "present</info>."
                            ) );

    register_iuse_actors <
        ammobelt_actor, consume_drug_iuse, delayed_transform_iuse, explosion_iuse,
        firestarter_actor, fireweapon_off_actor, fireweapon_on_actor, heal_actor,
        holster_actor, inscribe_actor, iuse_transform, message_iuse, paint_vehicle,
        mp3_iuse, sound_iuse, play_instrument_iuse, manualnoise_actor,
        musical_instrument_actor, deploy_furn_actor, deploy_appliance_actor,
        place_monster_iuse, change_scent_iuse, place_npc_iuse, reveal_map_actor,
        salvage_actor, place_trap_actor, emit_actor, saw_barrel_actor, saw_stock_actor,
        molle_attach_actor, molle_detach_actor, install_bionic_actor,
        detach_gunmods_actor, modify_gunmods_actor, link_up_actor, deploy_tent_actor,
        learn_spell_actor, cast_spell_actor, weigh_self_actor, sew_advanced_actor,
        effect_on_conditions_actor
    >();

    // An empty dummy group, it will not spawn anything. However, it makes that item group
    // id valid, so it can be used all over the place without need to explicitly check for it.
    m_template_groups[Item_spawn_data_EMPTY_GROUP] =
        std::make_unique<Item_group>( Item_group::G_COLLECTION, 100, 0, 0, "EMPTY_GROUP" );
}

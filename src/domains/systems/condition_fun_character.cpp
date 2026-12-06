#include "domains/dialogue/condition.h"
#include "domains/systems/systems_internal.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/game/world_ops.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/math_parser_type.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/widget.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_thermal_ops.h"


namespace conditional_fun
{

conditional_t::func f_has_any_trait( const JsonObject &jo, std::string_view member, bool is_npc )
{
    std::vector<str_or_var> traits_to_check;
    for( JsonValue jv : jo.get_array( member ) ) {
        traits_to_check.emplace_back( get_str_or_var( jv, member ) );
    }
    return dialogue_data::has_any_trait( std::move( traits_to_check ), is_npc );
}

conditional_t::func f_has_trait( const JsonObject &jo, std::string_view member, bool is_npc )
{
    str_or_var trait_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return dialogue_data::has_trait( std::move( trait_to_check ), is_npc );
}

conditional_t::func f_is_trait_purifiable( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var trait_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [trait_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_trait_purifiable( trait_id( trait_to_check.evaluate( d ) ) );
    };
}

conditional_t::func f_has_visible_trait( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var trait_to_check_var = get_str_or_var( jo.get_member( member ), member, true );
    return [trait_to_check_var, is_npc]( const_dialogue const & d ) {
        const_talker const *observer = d.const_actor( !is_npc );
        const_talker const *observed = d.const_actor( is_npc );
        int visibility_cap = observer->get_const_character()->get_mutation_visibility_cap(
                                 observed->get_const_character() );
        const trait_id trait_to_check( trait_to_check_var.evaluate( d ) );
        bool observed_has = observed->has_trait( trait_to_check );
        const mutation_branch &mut_branch = trait_to_check.obj();
        bool is_visible = mut_branch.visibility > 0 && mut_branch.visibility >= visibility_cap;
        return observed_has && is_visible;
    };
}

conditional_t::func f_has_profession( const JsonObject &jo, std::string_view member, bool is_npc )
{
    str_or_var prof_to_check_var = get_str_or_var( jo.get_member( member ), member, true );
    return [prof_to_check_var, is_npc ]( const_dialogue const & d ) {
        const Character *ch = d.const_actor( is_npc )->get_const_character();
        const profession *prof_present = ch->identity().prof;
        const profession_id prof_to_check( prof_to_check_var.evaluate( d ) );
        if( !!prof_present ) {
            if( prof_present->get_profession_id() == prof_to_check ) {
                return true;
            }
        }
        if( prof_to_check->is_hobby() ) {
            for( const profession *hob : ch->get_hobbies() ) {
                if( hob->get_profession_id() == prof_to_check ) {
                    return true;
                }
            }
        }
        return false;
    };
}

conditional_t::func f_has_martial_art( const JsonObject &jo, std::string_view member,
                                       bool is_npc )
{
    str_or_var style_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [style_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->knows_martial_art( matype_id( style_to_check.evaluate( d ) ) );
    };
}

conditional_t::func f_has_flag( const JsonObject &jo, std::string_view member,
                                bool is_npc )
{
    str_or_var trait_flag_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return dialogue_data::has_flag( std::move( trait_flag_to_check ), is_npc );
}

conditional_t::func f_has_part_flag( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    str_or_var trait_flag_to_check = get_str_or_var( jo.get_member( member ), member, true );
    bool enabled = jo.get_bool( "enabled", false );
    return [trait_flag_to_check, enabled, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return actor->has_part_flag( trait_flag_to_check.evaluate( d ), enabled );
    };
}

conditional_t::func f_has_species( const JsonObject &jo, std::string_view member,
                                   bool is_npc )
{
    str_or_var species_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [species_to_check, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return actor->has_species( species_id( species_to_check.evaluate( d ) ) );
    };
}

conditional_t::func f_bodytype( const JsonObject &jo, std::string_view member,
                                bool is_npc )
{
    str_or_var bt_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [bt_to_check, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        return actor->bodytype( bodytype_id( bt_to_check.evaluate( d ) ) );
    };
}

conditional_t::func f_has_activity( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_activity();
    };
}

conditional_t::func f_has_activity( const JsonObject &, std::string_view, bool is_npc )
{
    return f_has_activity( is_npc );
}

conditional_t::func f_has_proficiency( const JsonObject &jo, std::string_view member,
                                       bool is_npc )
{
    str_or_var proficiency_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [proficiency_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->knows_proficiency( proficiency_id( proficiency_to_check.evaluate(
                    d ) ) );
    };
}

conditional_t::func f_is_riding( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_mounted();
    };
}

conditional_t::func f_is_riding( const JsonObject &, std::string_view, bool is_npc )
{
    return f_is_riding( is_npc );
}

conditional_t::func f_npc_has_class( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    str_or_var class_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [class_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_myclass( npc_class_id( class_to_check.evaluate( d ) ) );
    };
}

conditional_t::func f_u_has_mission( const JsonObject &jo, std::string_view member )
{
    str_or_var u_mission = get_str_or_var( jo.get_member( member ), member, true );
    return dialogue_data::has_mission( std::move( u_mission ) );
}

conditional_t::func f_u_monsters_in_direction( const JsonObject &jo,
        std::string_view member )
{
    str_or_var dir = get_str_or_var( jo.get_member( member ), member, true );
    return [dir]( const_dialogue const & d ) {
        //This string_to_enum function is defined in widget.h. Should it be moved?
        const int card_dir = static_cast<int>( io::string_to_enum<cardinal_direction>( dir.evaluate(
                d ) ) );
        const Character *const u = d.world() != nullptr ? d.world()->primary_avatar() : nullptr;
        int monster_count = ( u != nullptr && ccb::domains::character::has_player_session( *u ) )
                            ? ccb::domains::character::get_mon_visible( *u ).unique_mons[card_dir].size() : 0;
        return monster_count > 0;
    };
}

conditional_t::func f_u_safe_mode_trigger( const JsonObject &jo, std::string_view member )
{
    str_or_var dir = get_str_or_var( jo.get_member( member ), member, true );
    return [dir]( const_dialogue const & d ) {
        //This string_to_enum function is defined in widget.h. Should it be moved?
        const int card_dir = static_cast<int>( io::string_to_enum<cardinal_direction>( dir.evaluate(
                d ) ) );
        const Character *const u = d.world() != nullptr ? d.world()->primary_avatar() : nullptr;
        return u != nullptr && ccb::domains::character::has_player_session( *u ) &&
               ccb::domains::character::get_mon_visible( *u ).dangerous[card_dir];
    };
}

conditional_t::func f_has_strength( const JsonObject &jo, std::string_view member,
                                    bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->str_cur() >= dov.evaluate( d );
    };
}

conditional_t::func f_has_dexterity( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->dex_cur() >= dov.evaluate( d );
    };
}

conditional_t::func f_has_intelligence( const JsonObject &jo, std::string_view member,
                                        bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->int_cur() >= dov.evaluate( d );
    };
}

conditional_t::func f_has_perception( const JsonObject &jo, std::string_view member,
                                      bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    return [dov, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->per_cur() >= dov.evaluate( d );
    };
}

conditional_t::func f_has_part_temp( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    dbl_or_var dov = get_dbl_or_var( jo, member );
    std::optional<bodypart_id> bp;
    optional( jo, false, "bodypart", bp );
    return [dov, bp, is_npc]( const_dialogue const & d ) {
        bodypart_id bid = bp.value_or( ccb::internal::condition_split::get_bp_from_str( d.reason ) );
        return units::to_legacy_bodypart_temp( d.const_actor( is_npc )->get_cur_part_temp(
                bid ) ) >= dov.evaluate( d );
    };
}

conditional_t::func f_is_wearing( const JsonObject &jo, std::string_view member,
                                  bool is_npc )
{
    str_or_var item_id = get_str_or_var( jo.get_member( member ), member, true );
    return dialogue_data::wears( std::move( item_id ), is_npc );
}

conditional_t::func current_dimension( const JsonObject &jo, std::string_view member )
{
    str_or_var dimension_prefix = get_str_or_var( jo.get_member( member ), member, true );
    return [dimension_prefix]( const_dialogue const & d ) {
        return d.world() != nullptr &&
               ccb::domains::game::get_dimension_prefix( *d.world() ) ==
               dimension_id( dimension_prefix.evaluate( d ) );
    };
}

conditional_t::func f_has_item( const JsonObject &jo, std::string_view member, bool is_npc )
{
    str_or_var item_id = get_str_or_var( jo.get_member( member ), member, true );
    return dialogue_data::has_item( std::move( item_id ), is_npc );
}

conditional_t::func f_has_items( const JsonObject &jo, std::string_view member,
                                 bool is_npc )
{
    JsonObject has_items = jo.get_object( member );
    if( !has_items.has_member( "item" ) || ( !has_items.has_member( "count" ) &&
            !has_items.has_member( "charges" ) ) ) {
        return []( const_dialogue const & ) {
            return false;
        };
    } else {
        str_or_var item_id = get_str_or_var( has_items.get_member( "item" ), "item", true );
        dbl_or_var count = get_dbl_or_var( has_items, "count", false );
        dbl_or_var charges = get_dbl_or_var( has_items, "charges", false );
        return dialogue_data::has_items( std::move( item_id ), std::move( count ), std::move( charges ),
                                         is_npc );
    }
}

conditional_t::func f_has_items_sum( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    std::vector<std::pair<str_or_var, dbl_or_var>> item_and_amount;

    for( const JsonObject jsobj : jo.get_array( member ) ) {
        const str_or_var item = get_str_or_var( jsobj.get_member( "item" ), "item", true );
        const dbl_or_var amount = get_dbl_or_var( jsobj, "amount", true, 1 );
        item_and_amount.emplace_back( item, amount );
    }
    return [item_and_amount, is_npc]( const_dialogue const & d ) {
        add_msg_debug( debugmode::DF_TALKER, "using _has_items_sum:" );

        itype_id item_to_find;
        double percent = 0.0f;
        double count_desired;
        double count_present;
        double charges_present;
        double total_present;
        const Character *you = d.const_actor( is_npc )->get_const_character();
        temp_crafting_inventory inventory_and_around = you->crafting_inventory( you->pos_bub(),
            pickup_range );

        // Include cargo from vehicles owned by the actor's faction.  Vehicle
        // inventories are not part of crafting_inventory(), but mission
        // deliveries should accept items stored in the player's truck.
        if( you != nullptr && you->world() != nullptr &&
            you->world()->active_map_context() != nullptr ) {
            map &here = you->world()->current_map();
            std::set<vehicle *> vehicles_found;
            for( const wrapped_vehicle &wv : here.get_vehicles() ) {
                if( wv.v->owner == you->get_faction_id() ) {
                    for( const tripoint_abs_ms &veh_pt : wv.v->get_points() ) {
                        if( optional_vpart_position vp = here.veh_at( veh_pt ) ) {
                            vp->form_inventory( here, inventory_and_around, vehicles_found );
                        }
                    }
                }
            }
        }

        for( const auto &pair : item_and_amount ) {
            item_to_find = itype_id( pair.first.evaluate( d ) );
            count_desired = pair.second.evaluate( d );
            count_present = inventory_and_around.amount_of( item_to_find );
            charges_present = inventory_and_around.charges_of( item_to_find );
            total_present = std::max( count_present, charges_present );
            percent += total_present / count_desired;

            add_msg_debug( debugmode::DF_TALKER,
                           "item: %s, count_desired: %f, count_present: %f, charges_present: %f, total_present: %f, percent: %f",
                           item_to_find.str(), count_desired, count_present, charges_present, total_present, percent );

            if( percent >= 1 ) {
                return true;
            }
        }
        return false;
    };
}

conditional_t::func f_has_item_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var flag = get_str_or_var( jo.get_member( member ), member, true );
    return [flag, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->has_item_with_flag( flag_id( flag.evaluate( d ) ) );
    };
}

conditional_t::func f_has_item_category( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var category_id = get_str_or_var( jo.get_member( member ), member, true );
    size_t count = 1;
    if( jo.has_int( "count" ) ) {
        int tcount = jo.get_int( "count" );
        if( tcount > 1 && tcount < INT_MAX ) {
            count = static_cast<size_t>( tcount );
        }
    }

    return [category_id, count, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        const item_category_id cat_id = item_category_id( category_id.evaluate( d ) );
        const auto items_with = actor->const_items_with( [cat_id]( const item & it ) {
            return ccb::domains::items::get_category_shallow( it ).get_id() == cat_id;
        } );
        return items_with.size() >= count;
    };
}

conditional_t::func f_has_software( const JsonObject &jo, std::string_view member, bool is_npc )
{
    JsonObject has_software = jo.get_object( member );

    str_or_var software_id = get_str_or_var( has_software.get_member( "item" ), "item", true );
    dbl_or_var charges = get_dbl_or_var( has_software, "charges", false, 0.0 );
    str_or_var device_id;
    optional( has_software, false, "device", device_id );

    return [software_id, charges, device_id, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        itype_id soft_id = itype_id( software_id.evaluate( d ) );
        int min_charges = static_cast<int>( charges.evaluate( d ) );
        itype_id dev_id = device_id.evaluate( d ).empty() ? itype_id::NULL_ID() : itype_id(
                              device_id.evaluate( d ) );

        return actor->has_software( soft_id, min_charges, dev_id );
    };
}

conditional_t::func f_has_bionics( const JsonObject &jo, std::string_view member,
                                   bool is_npc )
{
    str_or_var bionics_id = get_str_or_var( jo.get_member( member ), member, true );
    return [bionics_id, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        if( bionics_id.evaluate( d ) == "ANY" ) {
            return actor->num_bionics() > 0 || actor->has_max_power();
        }
        return actor->has_bionic( bionic_id( bionics_id.evaluate( d ) ) );
    };
}

conditional_t::func f_has_any_effect( const JsonObject &jo, std::string_view member,
                                      bool is_npc )
{
    std::vector<str_or_var> effects_to_check;
    for( JsonValue jv : jo.get_array( member ) ) {
        effects_to_check.emplace_back( get_str_or_var( jv, member ) );
    }
    dbl_or_var intensity = get_dbl_or_var( jo, "intensity", false, -1 );
    str_or_var bp;
    optional( jo, false, "bodypart", bp );

    return [effects_to_check, intensity, bp, is_npc]( const_dialogue const & d ) {
        bodypart_id bid = bp.evaluate( d ).empty() ? ccb::internal::condition_split::get_bp_from_str(
                              d.reason ) :
                          bodypart_id( bp.evaluate( d ) );
        for( const str_or_var &effect_id : effects_to_check ) {
            effect target = d.const_actor( is_npc )->get_effect( efftype_id( effect_id.evaluate( d ) ), bid );
            if( !target.is_null() && intensity.evaluate( d ) <= target.get_intensity() ) {
                return true;
            }
        }
        return false;
    };
}

conditional_t::func f_has_effect( const JsonObject &jo, std::string_view member,
                                  bool is_npc )
{
    str_or_var effect_id = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var intensity = get_dbl_or_var( jo, "intensity", false, -1 );
    str_or_var bp;
    optional( jo, false, "bodypart", bp );

    return dialogue_data::has_effect( std::move( effect_id ), std::move( intensity ), std::move( bp ),
                                      is_npc );
}

conditional_t::func f_need( const JsonObject &jo, std::string_view member, bool is_npc )
{
    str_or_var need = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var dov;
    if( jo.has_member( "amount" ) ) {
        mandatory( jo, false, "amount", dov );
    } else if( jo.has_string( "level" ) ) {
        const std::string &level = jo.get_string( "level" );
        auto flevel = sleepiness_level_strs.find( level );
        if( flevel != sleepiness_level_strs.end() ) {
            dov = static_cast<int>( flevel->second );
        }
    }
    return [need, dov, is_npc]( const_dialogue const & d ) {
        const_talker const *actor = d.const_actor( is_npc );
        int amount = dov.evaluate( d );
        return ( actor->get_sleepiness() > amount && need.evaluate( d ) == "sleepiness" ) ||
               ( actor->get_hunger() > amount && need.evaluate( d ) == "hunger" ) ||
               ( actor->get_thirst() > amount && need.evaluate( d ) == "thirst" );
    };
}


conditional_t::func f_has_worn_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var flag = get_str_or_var( jo.get_member( member ), member, true );
    std::optional<bodypart_id> bp;
    optional( jo, false, "bodypart", bp );
    return [flag, bp, is_npc]( const_dialogue const & d ) {
        bodypart_id bid = bp.value_or( ccb::internal::condition_split::get_bp_from_str( d.reason ) );
        return d.const_actor( is_npc )->worn_with_flag( flag_id( flag.evaluate( d ) ), bid );
    };
}

conditional_t::func f_has_wielded_with_flag( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var flag = get_str_or_var( jo.get_member( member ), member, true );
    return [flag, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->wielded_with_flag( flag_id( flag.evaluate( d ) ) );
    };
}

conditional_t::func f_has_wielded_with_weapon_category( const JsonObject &jo,
        std::string_view member,
        bool is_npc )
{
    str_or_var w_cat = get_str_or_var( jo.get_member( member ), member, true );
    return [w_cat, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->wielded_with_weapon_category( weapon_category_id( w_cat.evaluate(
                    d ) ) );
    };
}

conditional_t::func f_has_wielded_with_skill( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    // ideally all this "u wield with X" should be moved to some mutator
    // and a single effect should check mutator applied to the item in your hands
    str_or_var w_skill = get_str_or_var( jo.get_member( member ), member, true );
    return [w_skill, is_npc]( const_dialogue const & d ) {

        return d.const_actor( is_npc )->wielded_with_weapon_skill( skill_id( w_skill.evaluate( d ) ) );
    };
}

conditional_t::func f_has_wielded_with_ammotype( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var w_ammotype = get_str_or_var( jo.get_member( member ), member, true );
    return [w_ammotype, is_npc]( const_dialogue const & d ) {

        return d.const_actor( is_npc )->wielded_with_item_ammotype( ammotype( w_ammotype.evaluate( d ) ) );
    };
}

conditional_t::func f_can_see( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->can_see();
    };
}

conditional_t::func f_is_deaf( bool is_npc )
{
    return [is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->is_deaf();
    };
}


conditional_t::func f_has_move_mode( const JsonObject &jo, std::string_view member,
                                     bool is_npc )
{
    str_or_var mode = get_str_or_var( jo.get_member( member ), member, true );
    return [mode, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->get_move_mode() == move_mode_id( mode.evaluate( d ) );
    };
}


conditional_t::func f_using_martial_art( const JsonObject &jo, std::string_view member,
        bool is_npc )
{
    str_or_var style_to_check = get_str_or_var( jo.get_member( member ), member, true );
    return [style_to_check, is_npc]( const_dialogue const & d ) {
        return d.const_actor( is_npc )->using_martial_art( matype_id( style_to_check.evaluate( d ) ) );
    };
}


} // namespace conditional_fun

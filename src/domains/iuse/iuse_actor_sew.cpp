#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"

#include <cstdint>

#include "domains/items/item_activation.h"
#include "domains/items/item_source.h"

#include "domains/systems/color.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <list>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "activities/repair_activity.h"
#include "domains/character/character_id.h"
#include "domains/crafting/clothing_mod.h"
#include "domains/map/clzones.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/worldgen/north_america.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/combat/vfx_emit.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_heat( "heat" );


void sew_advanced_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "materials", materials );
    mandatory( obj, false, "clothing_mods", materials );

    optional( obj, false, "skill", used_skill );
}

void sew_advanced_actor::finalize( const itype_id &my_item_type )
{
    if( !used_skill.is_empty() && !used_skill.is_valid() ) {
        debugmsg( "Item %s sew_advanced actor has invalid skill '%s'", my_item_type.c_str(),
                  used_skill.c_str() );
    }
}

namespace
{

struct sew_mod_entry {
    int index;
    bool enab;
    std::string prompt;
    std::string desc;
};

std::string build_sew_mod_comparison( const Character &p, const item &mod, const item &temp_item )
{
    const auto get_compare_color = []( const float before, const float after,
    const bool higher_is_better ) {
        return before == after ? c_unset : ( ( after > before ) == higher_is_better ? c_light_green :
                                             c_red );
    };
    std::string desc;
    desc += colorize( string_format( "%s: %.2f->%.2f\n", _( "Bash" ),
                                     ccb::domains::items::resist( mod, damage_bash ),
                                     ccb::domains::items::resist( temp_item, damage_bash ) ),
                      get_compare_color( ccb::domains::items::resist( mod, damage_bash ),
                                         ccb::domains::items::resist( temp_item, damage_bash ), true ) );
    desc += colorize( string_format( "%s: %.2f->%.2f\n", _( "Cut" ),
                                     ccb::domains::items::resist( mod, damage_cut ),
                                     ccb::domains::items::resist( temp_item, damage_cut ) ),
                      get_compare_color( ccb::domains::items::resist( mod, damage_cut ),
                                         ccb::domains::items::resist( temp_item, damage_cut ), true ) );
    desc += colorize( string_format( "%s: %.2f->%.2f\n", _( "Ballistic" ),
                                     ccb::domains::items::resist( mod, damage_bullet ),
                                     ccb::domains::items::resist( temp_item, damage_bullet ) ),
                      get_compare_color( ccb::domains::items::resist( mod, damage_bullet ),
                                         ccb::domains::items::resist( temp_item, damage_bullet ), true ) );
    desc += colorize( string_format( "%s: %.2f->%.2f\n", _( "Acid" ),
                                     ccb::domains::items::resist( mod, damage_acid ),
                                     ccb::domains::items::resist( temp_item, damage_acid ) ),
                      get_compare_color( ccb::domains::items::resist( mod, damage_acid ),
                                         ccb::domains::items::resist( temp_item, damage_acid ), true ) );
    desc += colorize( string_format( "%s: %.2f->%.2f\n", _( "Fire" ),
                                     ccb::domains::items::resist( mod, damage_heat ),
                                     ccb::domains::items::resist( temp_item, damage_heat ) ),
                      get_compare_color( ccb::domains::items::resist( mod, damage_heat ),
                                         ccb::domains::items::resist( temp_item, damage_heat ), true ) );
    desc += colorize( string_format( "%s: %d->%d\n", _( "Warmth" ),
                                     ccb::domains::items::get_warmth( mod ),
                                     ccb::domains::items::get_warmth( temp_item ) ),
                      get_compare_color( ccb::domains::items::get_warmth( mod ),
                                         ccb::domains::items::get_warmth( temp_item ), true ) );
    desc += colorize( string_format( "%s: %d->%d\n", _( "Encumbrance" ),
                                     ccb::domains::items::get_avg_encumber( mod, p ),
                                     ccb::domains::items::get_avg_encumber( temp_item, p ) ),
                      get_compare_color( ccb::domains::items::get_avg_encumber( mod, p ),
                                         ccb::domains::items::get_avg_encumber( temp_item, p ), false ) );
    return desc;
}

std::vector<sew_mod_entry> build_sew_mod_entries(
    Character *p, const item &it, const item &mod,
    const std::vector<clothing_mod_id> &mods,
    const std::map<itype_id, bool> &has_enough,
    const int items_needed, const int thread_needed )
{
    const auto valid_mods = ccb::domains::items::find_armor_data( mod )->valid_mods;
    std::vector<sew_mod_entry> mod_entries;
    mod_entries.reserve( mods.size() );
    int index = 0;
    for( const clothing_mod_id &cm : mods ) {
        const clothing_mod &obj = cm.obj();
        item temp_item = mod;
        if( temp_item.has_own_flag( obj.flag ) == 0 ) {
            temp_item.set_flag( obj.flag );
        } else {
            temp_item.unset_flag( obj.flag );
        }
        ccb::domains::items::update_clothing_mod_val( temp_item, p );

        bool enab = false;
        std::string prompt;
        if( !mod.has_own_flag( obj.flag ) ) {
            const auto enough_it = has_enough.find( obj.item_string );
            const bool enough_mats = enough_it != has_enough.end() && enough_it->second;
            if( obj.restricted &&
                std::find( valid_mods.begin(), valid_mods.end(), obj.flag.str() ) == valid_mods.end() ) {
                prompt = string_format( _( "Can't %1$s (incompatible with %2$s)" ),
                                        lowercase_first_letter( obj.implement_prompt.translated() ),
                                        mod.tname( 1, false ) );
            } else if( !ccb::domains::items::ammo_sufficient( it, p, thread_needed ) ) {
                prompt = string_format( _( "Can't %1$s (need %2$d thread loaded)" ),
                                        lowercase_first_letter( obj.implement_prompt.translated() ), thread_needed );
            } else if( !enough_mats ) {
                prompt = string_format( _( "Can't %1$s (need %2$d %3$s)" ),
                                        lowercase_first_letter( obj.implement_prompt.translated() ),
                                        items_needed, item::nname( obj.item_string, items_needed ) );
            } else {
                enab = true;
                prompt = string_format( _( "%1$s (%2$d %3$s and %4$d thread)" ),
                                        lowercase_first_letter( obj.implement_prompt.translated() ),
                                        items_needed, item::nname( obj.item_string, items_needed ), thread_needed );
            }
        } else {
            enab = true;
            prompt = obj.destroy_prompt.translated();
        }
        mod_entries.push_back( { index++, enab, std::move( prompt ),
                                 build_sew_mod_comparison( *p, mod, temp_item ) } );
    }
    return mod_entries;
}

int apply_sew_mod_roll( Character *p, item &mod, const skill_id &used_skill,
                        const flag_id &the_mod, const itype_id &repair_item,
                        const int items_needed, const int thread_needed, const int mod_count )
{
    std::vector<item_comp> comps;
    comps.emplace_back( repair_item, items_needed );
    p->mod_moves( -to_moves<int>( 30_seconds * p->fine_detail_vision_mod() ) );
    p->practice( used_skill, items_needed * 3 + 3 );
    int rn = dice( ( p != nullptr ? p->world() : nullptr ),  3,
                   2 + round( p->get_skill_level( used_skill ) ) );
    rn += ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, p->get_dex() / 2 );
    rn += ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0, p->get_per() / 2 );
    rn -= mod_count * 10;

    if( rn <= 8 ) {
        const std::string startdurability = ccb::domains::items::durability_indicator( mod, true );
        const bool destroyed = ccb::domains::items::inc_damage( mod );
        const std::string resultdurability = ccb::domains::items::durability_indicator( mod, true );
        p->add_msg_if_player( m_bad, _( "You damage your %s trying to modify it!  ( %s-> %s)" ),
                              mod.tname( 1, false ), startdurability, resultdurability );
        if( destroyed ) {
            p->add_msg_if_player( m_bad, _( "You destroy it!" ) );
            ccb::domains::character::i_rem_keep_contents( *( p ), &mod );
            p->calc_encumbrance();
            ccb::domains::character::calc_discomfort( *( p ) );
        }
        return thread_needed / 2;
    }
    if( rn <= 10 ) {
        p->add_msg_if_player( m_bad,
                              _( "You fail to modify the clothing, and you waste thread and materials." ) );
        p->consume_items( comps, 1, is_crafting_component );
        return thread_needed;
    }
    if( rn <= 14 ) {
        p->add_msg_if_player( m_mixed, _( "You modify your %s, but waste a lot of thread." ),
                              mod.tname() );
        p->consume_items( comps, 1, is_crafting_component );
        mod.set_flag( the_mod );
        ccb::domains::items::update_clothing_mod_val( mod, p );
        p->calc_encumbrance();
        ccb::domains::character::calc_discomfort( *( p ) );
        return thread_needed;
    }

    p->add_msg_if_player( m_good, _( "You modify your %s!" ), mod.tname() );
    mod.set_flag( the_mod );
    ccb::domains::items::update_clothing_mod_val( mod, p );
    p->consume_items( comps, 1, is_crafting_component );
    p->calc_encumbrance();
    ccb::domains::character::calc_discomfort( *( p ) );
    return thread_needed / 2;
}

} // namespace

std::optional<int> sew_advanced_actor::use( Character *p, item &it, map *here,
        const tripoint_bub_ms & ) const
{
    if( !( p != nullptr && p->world() != nullptr && p == &p->world()->player() ) ||
        ccb::domains::character::cant_do_mounted( *( p ) ) ||
        p->cant_do_underwater() ) {
        return std::nullopt;
    }
    if( p->fine_detail_vision_mod() > 4 ) {
        ccb::sim::messages::push( ( p != nullptr ? p->world() : nullptr ),  m_info,
                                  _( "You can't see to sew!" ) );
        return std::nullopt;
    }

    auto filter = [this]( const item & itm ) {
        return itm.is_armor() && !ccb::domains::items::is_firearm( itm ) &&
               !ccb::domains::items::is_power_armor( itm ) && !itm.is_gunmod() &&
               ccb::domains::items::made_of_any( itm, materials ) && !itm.has_flag( flag_INTEGRATED );
    };
    item_location loc;
    {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> item_opts;
        for( const item_location &cand : p->all_items_loc() ) {
            if( cand && filter( *cand ) ) {
                item_opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                p->world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::sew_advanced_target", _( "Enhance which clothing?" ),
                    std::move( item_opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                loc = candidates[*ans->selected_index];
            }
        }
    }
    if( !loc ) {
        p->add_msg_if_player( m_info, _( "You don't have that item!" ) );
        return std::nullopt;
    }
    item &mod = *loc;
    if( &mod == &it ) {
        p->add_msg_if_player( m_info,
                              _( "This can be used to repair or modify other items, not itself." ) );
        return std::nullopt;
    }

    std::map<itype_id, bool> has_enough;
    const int items_needed = ccb::domains::items::base_volume( mod ) / 750_ml + 1;
    const temp_crafting_inventory &crafting_inv = p->crafting_inventory( here );
    const std::function<bool( const item & )> is_filthy_filter = is_crafting_component;
    int mod_count = 0;
    for( const clothing_mod &cm : clothing_mods::get_all() ) {
        has_enough[cm.item_string] = crafting_inv.has_amount( cm.item_string, items_needed, false,
                                     is_filthy_filter );
        mod_count += mod.has_own_flag( cm.flag );
    }

    const int thread_needed = ccb::domains::items::base_volume( mod ) / 125_ml + 10;
    const std::vector<sew_mod_entry> mod_entries =
        build_sew_mod_entries( p, it, mod, clothing_mods, has_enough, items_needed, thread_needed );

    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( mod_entries.size() );
    for( const sew_mod_entry &entry : mod_entries ) {
        options.push_back( { std::to_string( entry.index ), entry.prompt, entry.enab } );
    }
    const ccb::protocol::ChoiceAnswer *const mod_ans = ccb::sim::ChoiceSession::query_active(
        p->world(),
        ccb::protocol::ChoiceSpec::select_one(
            "iuse_actor::sew_advanced", _( "How do you want to modify it?" ),
            std::move( options ) ) );
    const int choice = ( mod_ans && !mod_ans->cancelled && mod_ans->selected_index )
                       ? *mod_ans->selected_index : -1;
    if( choice < 0 || choice >= static_cast<int>( clothing_mods.size() ) ||
        !mod_entries[choice].enab ) {
        return std::nullopt;
    }

    const flag_id &the_mod = clothing_mods[choice].obj().flag;
    if( mod.has_own_flag( the_mod ) ) {
        const ccb::protocol::ChoiceAnswer *const destroy_ans = ccb::sim::ChoiceSession::query_active(
            p->world(),
            ccb::protocol::ChoiceSpec::confirm(
                "iuse_actor::sew_advanced_destroy",
                _( "Are you sure?  You will not gain any materials back." ) ) );
        if( destroy_ans && !destroy_ans->cancelled && destroy_ans->confirmed ) {
            mod.unset_flag( the_mod );
        }
        ccb::domains::items::update_clothing_mod_val( mod, p );
        return 0;
    }

    return apply_sew_mod_roll( p, mod, used_skill, the_mod, clothing_mods[choice].obj().item_string,
                               items_needed, thread_needed, mod_count );
}

std::unique_ptr<iuse_actor> sew_advanced_actor::clone() const
{
    return std::make_unique<sew_advanced_actor>( *this );
}


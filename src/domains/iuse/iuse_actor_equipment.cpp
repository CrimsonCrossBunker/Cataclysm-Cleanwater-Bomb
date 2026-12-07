#include "domains/iuse/iuse_actor.h"
#include "sim/world/choice_session.h"
#include "domains/items/item_pockets_ops.h"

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
#include "sim/session/viewport_presentation_port.h"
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
#include "sim/world/world_runtime.h"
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
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_playing_instrument( "playing_instrument" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_stunned( "stunned" );

using namespace ccb::internal::iuse_split;

static const map *resolve_bubble_map( const map *here, const Character *p )
{
    if( here != nullptr && here->world() != nullptr ) {
        return &here->bubble_map();
    }
    if( p != nullptr && p->world() != nullptr ) {
        return &p->bubble_map();
    }
    return nullptr;
}

void fireweapon_off_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "target_id", target_id );
    optional( obj, false, "success_message", success_message, to_translation( "hsss" ) );
    optional( obj, false, "failure_message", failure_message, to_translation( "hsss" ) );
    optional( obj, false, "noise", noise, 0 );
    optional( obj, false, "moves", moves, 0 );
    optional( obj, false, "success_chance", success_chance, INT_MIN );
}

std::unique_ptr<iuse_actor> fireweapon_off_actor::clone() const
{
    return std::make_unique<fireweapon_off_actor>( *this );
}

std::optional<int> fireweapon_off_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms & ) const
{
    if( !p ) {
        debugmsg( "%s called action fireweapon_off that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    // Uses the moves specified by iuse_actor's definition
    p->mod_moves( -moves );
    if( ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  0,
                                 10 ) - it.damage_level() > success_chance && !p->is_underwater() ) {
        if( noise > 0 ) {
            const map *bubble_map = resolve_bubble_map( here, p );

            if( bubble_map != nullptr && bubble_map->inbounds( p->pos_abs() ) ) {
                sounds::sound( bubble_map->world(), bubble_map->get_bub( p->pos_abs() ), noise,
                               sounds::sound_t::combat, success_message );
            }
        } else {
            p->add_msg_if_player( "%s", success_message );
        }

        it.convert( target_id, p );
        it.active = true;
    } else if( !failure_message.empty() ) {
        p->add_msg_if_player( m_bad, "%s", failure_message );
    }

    return 1;
}

ret_val<void> fireweapon_off_actor::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( !ccb::domains::items::ammo_sufficient( it,  &p ) ) {
        return ret_val<void>::make_failure( _( "This tool doesn't have enough charges." ) );
    }

    if( p.is_underwater() ) {
        return ret_val<void>::make_failure( _( "You can't do that while underwater." ) );
    }

    return ret_val<void>::make_success();
}

void fireweapon_on_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "noise_message", noise_message, to_translation( "hsss" ) );
    optional( obj, false, "charges_extinguish_message", charges_extinguish_message );
    optional( obj, false, "water_extinguish_message", water_extinguish_message );
    optional( obj, false, "noise_chance", noise_chance, 1 );
}

std::unique_ptr<iuse_actor> fireweapon_on_actor::clone() const
{
    return std::make_unique<fireweapon_on_actor>( *this );
}

std::optional<int> fireweapon_on_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos ) const
{
    bool extinguish = true;
    translation deactivation_msg;
    if( !ccb::domains::items::ammo_sufficient( it,  p ) ) {
        deactivation_msg = charges_extinguish_message;
    } else if( p && p->is_underwater() ) {
        deactivation_msg = water_extinguish_message;
    } else {
        extinguish = false;
    }

    if( !p ) {
        if( ccb::domains::maps::is_water_shallow_current( *(here),  pos ) || here->is_divable( pos ) ) {
            // Item is on ground on water
            extinguish = true;
        }
    }

    if( extinguish ) {
        it.deactivate( p, false );
        if( p ) {
            p->add_msg_if_player( m_bad, "%s", deactivation_msg );
        }
        return 0;

    } else if( p &&
               ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  noise_chance ) ) {
        p->add_msg_if_player( "%s", noise_message );
    }

    return 0;
}

void manualnoise_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "use_message", use_message );
    optional( obj, false, "noise_message", noise_message, to_translation( "hsss" ) );
    optional( obj, false, "noise_id", noise_id, "misc" );
    optional( obj, false, "noise_variant", noise_variant, "default" );
    optional( obj, false, "noise", noise, 0 );
    optional( obj, false, "moves", moves, 0 );
}

std::unique_ptr<iuse_actor> manualnoise_actor::clone() const
{
    return std::make_unique<manualnoise_actor>( *this );
}

std::optional<int> manualnoise_actor::use( Character *p, item &, map *here,
        const tripoint_bub_ms & ) const
{
    const map *bubble_map = resolve_bubble_map( here, p );

    // Uses the moves specified by iuse_actor's definition
    p->mod_moves( -moves );
    if( noise > 0 && bubble_map != nullptr && bubble_map->inbounds( p->pos_abs() ) ) {
        sounds::sound( bubble_map->world(), bubble_map->get_bub( p->pos_abs() ), noise,
                       sounds::sound_t::activity,
                       noise_message.empty() ? _( "Hsss" ) : noise_message.translated(), true, noise_id, noise_variant );
    }
    p->add_msg_if_player( "%s", use_message );
    return 1;
}

ret_val<void> manualnoise_actor::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( !ccb::domains::items::ammo_sufficient( it,  &p ) ) {
        return ret_val<void>::make_failure( _( "This tool doesn't have enough charges." ) );
    }

    return ret_val<void>::make_success();
}

void play_instrument_iuse::load( const JsonObject &, const std::string & )
{
}

std::unique_ptr<iuse_actor> play_instrument_iuse::clone() const
{
    return std::make_unique<play_instrument_iuse>( *this );
}

std::optional<int> play_instrument_iuse::use( Character *p, item &it,
        map *, const tripoint_bub_ms & ) const
{
    if( it.active ) {
        it.active = false;
        p->remove_effect( effect_playing_instrument );
        p->add_msg_player_or_npc( _( "You stop playing your %s." ),
                                  _( "<npcname> stops playing their %s." ),
                                  it.display_name() );
    } else {
        p->add_msg_player_or_npc( m_good,
                                  _( "You start playing your %s." ),
                                  _( "<npcname> starts playing their %s." ),
                                  it.display_name() );
        it.active = true;
        p->add_effect( effect_playing_instrument, 1_turns, false, 1 );
    }
    return std::nullopt;
}

ret_val<void> play_instrument_iuse::can_use( const Character &p, const item &it,
        map *, const tripoint_bub_ms & ) const
{
    // TODO (maybe): Mouth encumbrance? Smoke? Lack of arms? Hand encumbrance?
    if( p.is_underwater() ) {
        return ret_val<void>::make_failure( _( "You can't do that while underwater." ) );
    }
    if( p.is_mounted() ) {
        return ret_val<void>::make_failure( _( "You can't do that while mounted." ) );
    }
    if( !p.is_worn( it ) && !p.is_wielding( it ) ) {
        return ret_val<void>::make_failure( _( "You need to hold or wear %s to play it." ),
                                            it.type_name() );
    }
    // No one-man band for now
    // Remove/rework this check after we will be able to distinguish between wind, string, and percussion instruments
    // TODO: allow playing several string/percussion instruments if you have additional arms
    if( !it.active && p.has_effect( effect_playing_instrument ) ) {
        return ret_val<void>::make_failure( _( "You can't play multiple musical instruments at once." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> musical_instrument_actor::clone() const
{
    return std::make_unique<musical_instrument_actor>( *this );
}

void musical_instrument_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "speed_penalty", speed_penalty, 10 );
    mandatory( obj, false, "volume", volume );
    mandatory( obj, false, "fun", fun );
    optional( obj, false, "fun_bonus", fun_bonus, 0 );
    mandatory( obj, false, "description_frequency", description_frequency );
    optional( obj, false, "player_descriptions", player_descriptions );
    optional( obj, false, "npc_descriptions", npc_descriptions );
}

std::optional<int> musical_instrument_actor::use( Character *p, item &it,
        map *here, const tripoint_bub_ms & ) const
{
    if( !here || !here->is_reality_bubble() ) { // Or change 'sound', 'can_hear', and 'play' below
        debugmsg( "musical instrument used outside of the reality bubble" );
        return std::nullopt;
    }

    if( !p ) {
        it.active = false;
        return std::nullopt;
    }

    const ccb::sim::WorldRuntime *const world = p->world() != nullptr ? p->world() : here->world();
    const bool is_player = world != nullptr && p == &world->player();
    if( is_player &&
        ccb::sim::session::is_active_music_id( ccb::sim::session::SoundMusicId::instrument ) ) {
        ccb::sim::session::deactivate_music_id( ccb::sim::session::SoundMusicId::instrument );
        // Because musical instrument creates musical sound too
        if( ccb::sim::session::is_active_music_id( ccb::sim::session::SoundMusicId::sound ) ) {
            ccb::sim::session::deactivate_music_id( ccb::sim::session::SoundMusicId::sound );
        }
    }

    if( p->is_mounted() ) {
        p->add_msg_player_or_npc( m_bad, _( "You can't play music while mounted." ),
                                  _( "<npcname> can't play music while mounted." ) );
        it.active = false;
        return std::nullopt;
    }
    if( p->is_underwater() ) {
        p->add_msg_player_or_npc( m_bad,
                                  _( "You can't play music underwater." ),
                                  _( "<npcname> can't play music underwater." ) );
        it.active = false;
        return std::nullopt;
    }

    // Stop playing a wind instrument when winded or even eventually become winded while playing it?
    // It's impossible to distinguish instruments for now anyways.
    if( p->has_effect( effect_sleep ) || p->has_effect( effect_stunned ) ||
        p->has_effect( effect_asthma ) ) {
        p->add_msg_player_or_npc( m_bad,
                                  _( "You stop playing your %s." ),
                                  _( "<npcname> stops playing their %s." ),
                                  it.display_name() );
        it.active = false;
        return std::nullopt;
    }

    // Check for worn or wielded - no "floating"/bionic instruments for now
    // TODO: Distinguish instruments played with hands and with mouth, consider encumbrance
    const int inv_pos = ccb::domains::character::get_item_position( *(p),  &it );
    if( inv_pos >= 0 || inv_pos == INT_MIN ) {
        p->add_msg_player_or_npc( m_bad,
                                  _( "You need to hold or wear %s to play it." ),
                                  _( "<npcname> needs to hold or wear %s to play it." ),
                                  it.display_name() );
        it.active = false;
        return std::nullopt;
    }

    // At speed this low you can't coordinate your actions well enough to play the instrument
    if( p->get_speed() <= 25 + speed_penalty ) {
        p->add_msg_player_or_npc( m_bad,
                                  _( "You feel too weak to play your %s." ),
                                  _( "<npcname> feels too weak to play their %s." ),
                                  it.display_name() );
        it.active = false;
        return std::nullopt;
    }

    // We can play the music now
    if( is_player ) {
        ccb::sim::session::activate_music_id( ccb::sim::session::SoundMusicId::instrument );
    }

    if( p->get_effect_int( effect_playing_instrument ) <= speed_penalty ) {
        // Only re-apply the effect if it wouldn't lower the intensity
        p->add_effect( effect_playing_instrument, 2_turns, false, speed_penalty );
    }

    std::string desc = "music";
    /** @EFFECT_PER increases morale bonus when playing an instrument */
    const int morale_effect = fun + fun_bonus * p->get_per();
    if( morale_effect >= 0 && calendar::once_every( world, description_frequency ) ) {
        if( !player_descriptions.empty() && is_player ) {
            desc = random_entry( world, player_descriptions ).translated();
        } else if( !npc_descriptions.empty() && !is_player ) {
            //~ %1$s: npc name, %2$s: npc action description
            desc = string_format( pgettext( "play music", "%1$s %2$s" ), p->disp_name( false ),
                                  random_entry( world, npc_descriptions ) );
        }
    } else if( morale_effect < 0 && calendar::once_every( world, 1_minutes ) ) {
        // No musical skills = possible morale penalty
        if( is_player ) {
            desc = _( "You produce an annoying sound." );
        } else {
            desc = string_format( _( "%s produces an annoying sound." ), p->disp_name( false ) );
        }
    }

    const ccb::sim::WorldRuntime *const sound_world =
        here != nullptr ? here->world() : ( p != nullptr ? p->world() : nullptr );
    if( morale_effect >= 0 ) {
        sounds::sound( sound_world, p->pos_bub( *here ), volume, sounds::sound_t::music, desc, true,
                       "musical_instrument", it.typeId().str() );
    } else {
        sounds::sound( sound_world, p->pos_bub( *here ), volume, sounds::sound_t::music, desc, true,
                       "musical_instrument_bad", it.typeId().str() );
    }

    if( desc != "music" && ccb::domains::character::can_hear( *(p),  p->pos_bub( *here ), volume ) ) {
        p->add_msg_if_player( m_info, desc );
    }

    // We already played the sounds, just handle applying effects now
    iuse::make_music( p, p->pos_bub( *here ), volume, morale_effect, /*play_sounds=*/false );

    return 0;
}

ret_val<void> musical_instrument_actor::can_use( const Character &p, const item &,
        map *, const tripoint_bub_ms & ) const
{
    // TODO: (maybe): Mouth encumbrance? Smoke? Lack of arms? Hand encumbrance?
    if( p.is_underwater() ) {
        return ret_val<void>::make_failure( _( "You can't do that while underwater." ) );
    }
    if( p.is_mounted() ) {
        return ret_val<void>::make_failure( _( "You can't do that while mounted." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> cast_spell_actor::clone() const
{
    return std::make_unique<cast_spell_actor>( *this );
}

void cast_spell_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "no_fail", no_fail );
    mandatory( obj, false, "spell_id", item_spell );
    mandatory( obj, false, "level", spell_level );
    optional( obj, false, "need_worn", need_worn, false );
    optional( obj, false, "need_wielding", need_wielding, false );
    optional( obj, false, "mundane", mundane, false );
}

void cast_spell_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    if( mundane ) {
        const std::string message = string_format( _( "This item when activated: %1$s" ),
            item_spell->description );
        dump.emplace_back( "DESCRIPTION", message );
    } else {
        //~ %1$s: spell name, %2$i: spell level
        const std::string message = string_format( _( "This item casts %1$s at level %2$i." ),
            item_spell->name, spell_level );
        dump.emplace_back( "DESCRIPTION", message );
        if( no_fail ) {
            dump.emplace_back( "DESCRIPTION", _( "This item never fails." ) );
        }
    }
}

std::string cast_spell_actor::get_name() const
{
    return mundane ? _( "Activate" ) : _( "Cast spell" );
}

std::optional<int> cast_spell_actor::use( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos ) const
{
    spell casting( item_spell );
    if( p == nullptr ) {
        casting.cast_all_effects( here != nullptr ? here->world() : nullptr, pos );
        return 0;
    }
    if( need_worn && !p->is_worn( it ) ) {
        p->add_msg_if_player( m_info, _( "You need to wear the %1$s before activating it." ), it.tname() );
        return std::nullopt;
    }
    if( need_wielding && !p->is_wielding( it ) ) {
        p->add_msg_if_player( m_info, _( "You need to wield the %1$s before activating it." ), it.tname() );
        return std::nullopt;
    }

    const auto source = try_form_loc( *p, here, pos, it );
    if( !source ) {
        return std::nullopt;
    }

    p->assign_activity( spellcasting_activity_actor(
                            time_duration::from_moves<int>( casting.casting_time( *p ) ),
                            casting.id(), std::nullopt, spell_level,
                            no_fail, it.has_flag( flag_USE_PLAYER_ENERGY ), *source ) );
    // Actual handling of charges_to_use is in spellcasting_activity_actor::finish
    return 0;
}

std::unique_ptr<iuse_actor> holster_actor::clone() const
{
    return std::make_unique<holster_actor>( *this );
}

void holster_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "holster_prompt", holster_prompt );
    optional( obj, false, "holster_msg", holster_msg );
}

bool holster_actor::can_holster( const item &holster, const item &obj ) const
{
    return obj.active ? false : ccb::domains::items::can_contain( holster,  obj ).success();
}

bool holster_actor::store( Character &you, item &holster, item &obj ) const
{
    if( obj.is_null() || holster.is_null() ) {
        debugmsg( "Null item was passed to holster_actor" );
        return false;
    }

    const ret_val<void> contain = ccb::domains::items::can_contain( holster,  obj );
    if( !contain.success() ) {
        you.add_msg_if_player( m_bad, contain.str(), holster.tname(), obj.tname() );
    }
    if( obj.active ) {
        you.add_msg_if_player( m_info, _( "You don't think putting your %1$s in your %2$s is a good idea" ),
                               obj.tname(), holster.tname() );
        return false;
    }
    you.add_msg_if_player( holster_msg.empty() ? _( "You holster your %s." ) : holster_msg.translated(),
                           obj.tname(), holster.tname() );

    // holsters ignore penalty effects (e.g. GRABBED) when determining number of moves to consume
    you.store( holster, obj, false, ccb::domains::items::obtain_cost( holster,  obj ),
               pocket_type::CONTAINER, true );
    return true;
}

std::optional<int> holster_actor::use( Character *you, item &it, map *here,
                                       const tripoint_bub_ms &p ) const
{
    if( you->is_wielding( it ) ) {
        you->add_msg_if_player( _( "You need to unwield your %s before using it." ), it.tname() );
        return std::nullopt;
    }

    int pos = 0;
    std::vector<std::string> opts;

    std::string prompt = holster_prompt.empty() ? _( "Holster item" ) : holster_prompt.translated();
    opts.push_back( prompt );
    pos = -1;
    std::list<item *> all_items = ccb::domains::items::all_holstered_items( it );
    std::transform( all_items.begin(), all_items.end(), std::back_inserter( opts ),
    []( const item * elem ) {
        return string_format( _( "Draw %s" ), elem->display_name() );
    } );

    ccb::sim::WorldRuntime *const world = you->world() != nullptr
                                          ? you->world()
                                          : ( here != nullptr ? here->world() : nullptr );
    item *internal_item = nullptr;
    if( opts.size() > 1 ) {
        const std::string title = string_format( _( "Use %s" ), it.tname() );
        std::vector<ccb::protocol::ChoiceOption> choice_opts;
        choice_opts.reserve( opts.size() );
        for( std::size_t i = 0; i < opts.size(); ++i ) {
            choice_opts.push_back( { std::to_string( i ), opts[i], true } );
        }
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( world,
            ccb::protocol::ChoiceSpec::select_one( "iuse_actor::holster", title, std::move( choice_opts ) ) );
        int ret = ( ans && !ans->cancelled && ans->selected_index ) ? *ans->selected_index : -1;
        if( ret < 0 || static_cast<size_t>( ret ) >= opts.size() ) {
            pos = -2;
        } else {
            pos += ret;
            if( opts.size() != ccb::domains::items::num_item_stacks( it ) ) {
                ret--;
            }
            // If the action selected is Holster item / sheath item, then don't pick an item to use.
            if( ret >= 0 ) {
                auto iter = std::next( all_items.begin(), ret );
                internal_item = *iter;
            }
        }
    } else {
        if( !all_items.empty() ) {
            internal_item = all_items.front();
        }
    }

    if( pos < -1 ) {
        you->add_msg_if_player( _( "Never mind." ) );
        return std::nullopt;
    }

    if( pos >= 0 ) {
        item_location weapon =  you->get_wielded_item();
        if( weapon && weapon.get_item()->has_flag( flag_NO_UNWIELD ) ) {
            std::optional<bionic *> bio_opt = you->find_bionic_by_uid( you->get_weapon_bionic_uid() );
            if( !bio_opt || !you->deactivate_bionic( **bio_opt ) ) {
                you->add_msg_if_player( m_bad, _( "You can't unwield your %s." ), weapon.get_item()->tname() );
                return std::nullopt;
            }
        }
        // worn holsters ignore penalty effects (e.g. GRABBED) when determining number of moves to consume
        if( you->is_worn( it ) ) {
            ccb::domains::character::wield_contents( *(you),  it, internal_item, false, ccb::domains::items::obtain_cost( it,  *internal_item ) );
        } else {
            ccb::domains::character::wield_contents( *(you),  it, internal_item );
        }

    } else {
        if( world == nullptr || you != &world->player() ) {
            return std::nullopt;
        }

        // iuse_actor really needs to work with item_location
        item_location item_loc = form_loc( *you, here, p, it );
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> insert_opts;
        for( const item_location &loc : you->all_items_loc() ) {
            if( loc && loc.get_item() != &it && ccb::domains::items::can_contain( it, *loc ).success() ) {
                insert_opts.push_back( { std::to_string( candidates.size() ), loc->tname(), true } );
                candidates.push_back( loc );
            }
        }
        if( !candidates.empty() ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( world,
                ccb::protocol::ChoiceSpec::select_one(
                    "iuse_actor::holster_insert", prompt, std::move( insert_opts ) ) );
            if( ans && !ans->cancelled && ans->selected_index && *ans->selected_index >= 0 &&
                static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
                const item_location &picked = candidates[*ans->selected_index];
                you->assign_activity( insert_item_activity_actor( item_loc, { { picked, picked->count() } } ) );
            }
        }
    }

    return 0;
}

void holster_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    std::string message = _( "Can be activated to store suitable items." );
    dump.emplace_back( "DESCRIPTION", message );
}

std::unique_ptr<iuse_actor> ammobelt_actor::clone() const
{
    return std::make_unique<ammobelt_actor>( *this );
}

void ammobelt_actor::load( const JsonObject &obj, const std::string & )
{
    mandatory( obj, false, "belt", belt );
}

void ammobelt_actor::info( const item &, std::vector<iteminfo> &dump ) const
{
    dump.emplace_back( "AMMO", string_format( _( "Can be used to assemble: %s" ),
            item::nname( belt ) ) );
}

std::optional<int> ammobelt_actor::use( Character *p, item &, map *, const tripoint_bub_ms & ) const
{
    item mag( belt );
    ccb::domains::items::ammo_unset( mag );

    if( ccb::domains::character::rate_action_reload( *(p),  mag ) != hint_rating::good ) {
        p->add_msg_if_player( _( "Insufficient ammunition to assemble %s" ), mag.tname() );
        return std::nullopt;
    }

    item_location loc = p->i_add( mag );
    item::reload_option opt = p->select_ammo( loc, true );
    if( opt ) {
        p->assign_activity( reload_activity_actor( std::move( opt ) ) );
    } else {
        loc.remove_item();
    }

    return 0;
}


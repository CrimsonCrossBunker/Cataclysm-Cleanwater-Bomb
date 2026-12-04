#include "iuse_actor.h"

#include <cstdint>

#include "item_activation.h"
#include "item_source.h"

#include <color.h>
#include <iuse.h>
#include <ret_val.h>
#include <translation.h>
#include <units.h>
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

#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar.h" // IWYU pragma: keep
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character_action_guard.h"
#include "charcoal_kiln.h"
#include "smoking_rack.h"
#include "repair_activity.h"
#include "character_id.h"
#include "clothing_mod.h"
#include "clzones.h"
#include "condition.h"
#include "coordinates.h"
#include "sim/world/choice_session.h"
#include "crafting.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_source.h"
#include "enum_conversions.h"
#include "enums.h"
#include "explosion.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game_inventory.h"
#include "generic_factory.h"
#include "hsv_color.h"
#include "iexamine.h"
#include "item_healing.h"
#include "item_components.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_transformation.h"
#include "itype.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "north_america.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "material.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "safe_reference.h"
#include "sounds.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "vfx_emit.h"
#include "visitable.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "character.h"
#include "game.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_fire( "fire" );

using namespace ccb::internal::iuse_split;

// Like parents_can_contain_recursive but with replacement semantics: an
// in-place transform swaps `it` out, so each level credits `it`'s footprint.
static ret_val<void> transform_fits_parent_pocket( const Character &p, const item &it,
        const item &result, map *here, const tripoint_bub_ms &pos )
{
    const std::optional<item_location> loc = try_form_loc(
            const_cast<Character &>( p ), here, pos, const_cast<item &>( it ) );
    if( !loc || !loc->has_parent() ) {
        return ret_val<void>::make_success();
    }

    units::mass result_weight = result.weight();
    units::volume result_volume = result.volume();
    units::length result_length = result.length();
    units::mass it_weight = it.weight();
    units::volume it_volume = it.volume();
    units::length it_length = it.length();
    const std::vector<const item_pocket *> innermost = ccb::domains::items::get_standard_pockets( *(loc->get_item()) );
    const item_pocket *current_pocket = innermost.empty() ? nullptr : innermost.front();
    const pocket_data *current_pocket_data = current_pocket ? current_pocket->get_pocket_data()
        : nullptr;

    item_location current = *loc;
    while( current.has_parent() ) {
        const item_pocket *parent_pocket = current.parent_pocket();
        if( parent_pocket == nullptr ) {
            break;
        }
        if( current_pocket && current_pocket->rigid() ) {
            result_volume = 0_ml;
            result_length = 0_mm;
            it_volume = 0_ml;
            it_length = 0_mm;
        }
        if( current_pocket_data ) {
            result_weight = result_weight * current_pocket_data->weight_multiplier;
            result_volume = result_volume * current_pocket_data->volume_multiplier;
            result_length = result_length * std::cbrt( current_pocket_data->volume_multiplier );
            it_weight = it_weight * current_pocket_data->weight_multiplier;
            it_volume = it_volume * current_pocket_data->volume_multiplier;
            it_length = it_length * std::cbrt( current_pocket_data->volume_multiplier );
        }

        if( result_weight - it_weight > parent_pocket->remaining_weight() ) {
            return ret_val<void>::make_failure(
                       _( "The %1$s would not fit in its container after transforming: item is too heavy for a parent pocket" ),
                       result.tname() );
        }
        if( result_volume - it_volume > parent_pocket->remaining_volume() ) {
            return ret_val<void>::make_failure(
                       _( "The %1$s would not fit in its container after transforming: item is too big for a parent pocket" ),
                       result.tname() );
        }
        if( result_length > parent_pocket->get_pocket_data()->max_item_length ) {
            return ret_val<void>::make_failure(
                       _( "The %1$s would not fit in its container after transforming: item is too long for a parent pocket" ),
                       result.tname() );
        }

        current_pocket = parent_pocket;
        current_pocket_data = current_pocket->get_pocket_data();
        current = current.parent_item();
    }
    return ret_val<void>::make_success();
}

std::unique_ptr<iuse_actor> iuse_transform::clone() const
{
    return std::make_unique<iuse_transform>( *this );
}

void iuse_transform::load( const JsonObject &obj, const std::string & )
{
    transform.deserialize( obj );

    optional( obj, false, "msg", msg_transform );
    optional( obj, false, "sound_volume", sound_volume );

    optional( obj, false, "moves", moves, numeric_bound_reader<int> { 0 }, 0 );
    optional( obj, false, "chance", chance, numeric_bound_reader<int> { 0, 100 }, 100 );

    optional( obj, false, "set_timer", set_timer, false );

    if( set_timer && transform.target_timer != 0_seconds ) {
        obj.throw_error_at( "set_timer", "Cannot use both set_timer and target_timer at once" );
    }

    optional( obj, false, "damage_failure_msg", damage_failure_msg,
              to_translation( "Activation of your damaged %s fails." ) );

    optional( obj, false, "need_fire", need_fire, numeric_bound_reader<int> { 0 }, 0 );
    optional( obj, false, "need_charges_msg", need_charges_msg, to_translation( "The %s is empty!" ) );

    optional( obj, false, "need_charges", need_charges, numeric_bound_reader<int> { 0 }, 0 );
    optional( obj, false, "need_fire_msg", need_fire_msg,
              to_translation( "You need a source of fire!" ) );

    optional( obj, false, "need_worn", need_worn, false );
    optional( obj, false, "need_wielding", need_wielding, false );

    optional( obj, false, "need_empty", need_empty, false );

    optional( obj, false, "qualities_needed", qualities_needed );

    optional( obj, false, "menu_text", menu_text );
}

bool iuse_transform::query_activation_choices( ccb::sim::WorldRuntime *rt,
        item_activation_choices &choices ) const
{
    choices = {};
    if( !set_timer ) {
        return true;
    }
    const std::string prompt_msg = _( "Set the timer to how many seconds (0 to cancel)?" );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::integer_input( "iuse_actor::iuse_transform_timer", prompt_msg ) );
    if( !ans || ans->cancelled || !ans->int_value || *ans->int_value <= 0 ) {
        return false;
    }
    choices.timer_seconds = *ans->int_value;
    return valid_activation_choices( choices, calendar::now( rt ) );
}

bool iuse_transform::query_activation_choices( item_activation_choices &choices ) const // WAVE2-CROSS-SHARD
{
    return query_activation_choices( g != nullptr ? &g->runtime() : nullptr, choices ); // WAVE2-CROSS-SHARD
}

bool iuse_transform::valid_activation_choices( const item_activation_choices &choices,
        const time_point &now ) const
{
    if( !set_timer ) {
        return choices.empty();
    }
    return !choices.lumber && choices.salvage_batch.empty() && !choices.salvage &&
           !choices.fire_target &&
           !choices.fire_tinder &&
           choices.remote_vehicle_action.empty() &&
           !choices.remote_vehicle_uid && !choices.radio &&
           choices.timer_seconds && *choices.timer_seconds > 0 &&
           static_cast<int64_t>( to_turn<int>( now ) ) + *choices.timer_seconds <=
           to_turn<int>( calendar::turn_max );
}

std::optional<int> iuse_transform::use_with_choices( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    const time_point now = calendar::now(
                               p != nullptr &&
                               p->world() != nullptr ? p->world() : ( here != nullptr ? here->world() : nullptr ) );
    if( !valid_activation_choices( choices, now ) ) {
        return std::nullopt;
    }
    return use_impl( p, it, here, pos, &choices );
}

std::optional<int> iuse_transform::use( Character *p, item &it, map *here,
                                        const tripoint_bub_ms &pos ) const
{
    return use_impl( p, it, here, pos, nullptr );
}

std::optional<int> iuse_transform::use_impl( Character *p, item &it, map *here,
        const tripoint_bub_ms &pos, const item_activation_choices *choices ) const
{
    if( !ccb::sim::random::ratio( ( p != nullptr ? p->world() : nullptr ),  chance, 100 ) ) {
        return 0;
    }

    int scale = 1;
    auto iter = it.type->ammo_scale.find( type );
    if( iter != it.type->ammo_scale.end() ) {
        scale = iter->second;
    }
    if( !p ) {
        debugmsg( "%s called action transform that requires character but no character is present",
                  it.typeId().str() );
        return std::nullopt;
    }

    it.set_var( "last_act_by_char_id", p->getID().get_value() );

    int result = 0;

    if( need_fire ) {
        if( !ccb::domains::character::use_charges_if_avail( *(p),  itype_fire, need_fire ) ) {
            p->add_msg_if_player( m_info, need_fire_msg, it.tname() );
            return std::nullopt;
        }
        if( p->cant_do_underwater() ) {
            return std::nullopt;
        }
    }

    if( !ccb::domains::items::activation_success( it, ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              damage_failure_msg, it.tname() );
        return std::nullopt;
    }

    int timer_time = 0;
    bool got_timer_value = false;
    ccb::sim::WorldRuntime *rt = p->world() != nullptr ? p->world()
                                 : ( here != nullptr ? here->world() : nullptr );

    if( set_timer && ( choices || ( rt != nullptr && p == &rt->player() ) ) ) {
        item_activation_choices selected;
        got_timer_value = choices ? valid_activation_choices( *choices, calendar::now( rt ) ) :
                          query_activation_choices( rt, selected );
        if( !got_timer_value ) {
            p->add_msg_if_player( _( "Never mind." ) );
            return std::nullopt;
        }

        timer_time = *( choices ? choices->timer_seconds : selected.timer_seconds );
        p->add_msg_if_player( n_gettext( "You set the timer to %d second.",
                                         "You set the timer to %d seconds.", timer_time ), timer_time );
    }

    if( !msg_transform.empty() ) {
        p->add_msg_if_player( m_neutral, msg_transform, it.tname() );

        if( sound_volume > 0 ) {
            sounds::sound( pos, sound_volume, sounds::sound_t::combat, msg_transform );
        }
    }

    // Uses the moves specified by iuse_actor's definition
    p->mod_moves( -moves );

    if( need_fire && ccb::domains::character::has_unfulfilled_pyromania( *(p) ) ) {
        if( ccb::sim::random::chance( rt,  2 ) ) {
            p->add_msg_if_player( m_mixed,
                                  _( "You light a fire, but it isn't enough.  You need to light more." ) );
        } else {
            ccb::domains::character::fulfill_pyromania_msg( *(p),  _( "You happily light a fire." ), 5, 10, 3_hours, 2_hours );
        }
    }

    if( transform.target_group.is_empty() &&
        it.count_by_charges() != transform.target->count_by_charges() &&
        it.count() > 1 ) {
        item take_one = it.split( 1 );
        transform.transform( p, take_one );
        // TODO: Change to map aware operation when available
        p->i_add_or_drop( take_one );
    } else {
        transform.transform( p, it, true );
    }

    if( set_timer ) {
        const time_point now = calendar::now( rt );
        if( got_timer_value ) {
            it.countdown_point = now + time_duration::from_seconds( timer_time );
        } else {
            // Uses value from the converted type
            it.countdown_point = now + it.type->countdown_interval;
        }
    }

    if( it.is_tool() ) {
        result = scale;
    }
    return result;
}

ret_val<void> iuse_transform::can_use( const Character &p, const item &it,
                                       map *here, const tripoint_bub_ms &pos ) const
{
    if( need_worn && !p.is_worn( it ) ) {
        return ret_val<void>::make_failure( _( "You need to wear the %1$s before activating it." ),
                                            it.tname() );
    }
    if( need_wielding && !p.is_wielding( it ) ) {
        return ret_val<void>::make_failure( _( "You need to wield the %1$s before activating it." ),
                                            it.tname() );
    }
    if( need_empty && !it.empty() ) {
        return ret_val<void>::make_failure( _( "You need to empty the %1$s before activating it." ),
                                            it.tname() );
    }

    if( transform.target_group.is_empty() && !transform.target.is_empty() ) {
        const item result = transform.container.is_empty()
                            ? item( transform.target )
                            : item( transform.container );
        ret_val<void> fits = transform_fits_parent_pocket( p, it, result, here, pos );
        if( !fits.success() ) {
            return fits;
        }
    }

    if( p.is_worn( it ) ) {
        item tmp = item( transform.target );
        if( !tmp.has_flag( flag_OVERSIZE ) && !tmp.has_flag( flag_INTEGRATED ) &&
            !tmp.has_flag( flag_SEMITANGIBLE ) ) {
            for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( p ) ) {
                const mutation_branch &branch = mut.obj();
                if( branch.conflicts_with_item( tmp ) ) {
                    return ret_val<void>::make_failure( _( "Your %1$s mutation prevents you from doing that." ),
                                                        p.mutation_name( mut ) );
                }
            }
        }
    }

    if( need_charges && it.ammo_remaining( &p ) < need_charges ) {
        return ret_val<void>::make_failure( string_format( need_charges_msg.translated(), it.tname() ) );
    }

    if( qualities_needed.empty() ) {
        return ret_val<void>::make_success();
    }

    std::map<quality_id, int> unmet_reqs;
    temp_crafting_inventory inv;
    inv.form_from_map( p.pos_bub( *here ), 1, &p, true );
    for( const auto &quality : qualities_needed ) {
        if( !p.has_quality( quality.first, quality.second ) &&
            !inv.has_quality( quality.first, quality.second ) ) {
            unmet_reqs.insert( quality );
        }
    }
    if( unmet_reqs.empty() ) {
        return ret_val<void>::make_success();
    }
    std::string unmet_reqs_string = enumerate_as_string( unmet_reqs.begin(), unmet_reqs.end(),
    [&]( const std::pair<quality_id, int> &unmet_req ) {
        return string_format( "%s %d", unmet_req.first.obj().name, unmet_req.second );
    } );
    return ret_val<void>::make_failure( n_gettext( "You need a tool with %s.",
            "You need tools with %s.",
            unmet_reqs.size() ), unmet_reqs_string );
}

std::string iuse_transform::get_name() const
{
    if( !menu_text.empty() ) {
        return menu_text.translated();
    }
    return iuse_actor::get_name();
}

void iuse_transform::finalize( const itype_id &my_item_type )
{
    if( !item::type_is_defined( transform.target ) && transform.target_group.is_empty() ) {
        debugmsg( "Invalid transform target: %s", transform.target.c_str() );
    }

    if( !transform.container.is_empty() ) {
        if( !item::type_is_defined( transform.container ) ) {
            debugmsg( "Invalid transform container: %s", transform.container.c_str() );
        }

        // todo: check contents fit container?
        // transform uses migration pocket if not
    }

    if( my_item_type.obj().can_use( "link_up" ) ) {
        // The linkage logic currently assumes that the links persist
        // through transformation, and fails pretty badly (segfaults)
        // if that happens to not be the case.
        // It is not unreasonable to want items that violate this assumption (one example is
        // the infamous Apple mouse which cannot be operated while charging),
        // but we don't have any of those implemented right now, so the check stays.
        if( !transform.target.obj().can_use( "link_up" ) ) {
            debugmsg( "Item %s has link_up action, yet transforms into %s which doesn't.",
                      my_item_type.c_str(), transform.target.c_str() );
        }
    }
}

void iuse_transform::info( const item &it, std::vector<iteminfo> &dump ) const
{

    if( !transform.target_group.is_empty() ) {
        dump.emplace_back( "TOOL", _( "Can transform into one of several items" ) );
        return;
    }
    int amount = std::max( transform.ammo_qty, 1 );
    item dummy( transform.target, calendar::turn_zero,
                transform.target->count_by_charges() ? amount : 1 );
    ccb::domains::items::set_itype_variant( dummy,  transform.variant_type );
    // If the variant is to be randomized, use default no-variant name
    if( transform.variant_type == "<any>" ) {
        ccb::domains::items::clear_itype_variant( dummy );
    }
    if( it.has_flag( flag_FIT ) ) {
        dummy.set_flag( flag_FIT );
    }
    if( transform.target->count_by_charges() || !transform.ammo_type.is_empty() ) {
        if( !transform.ammo_type.is_empty() ) {
            dump.emplace_back( "TOOL", _( "<bold>Turns into</bold>: " ),
                               string_format( _( "%s (%d %s)" ), dummy.tname(), amount, transform.ammo_type->nname( amount ) ) );
        } else if( !transform.container.is_empty() ) {
            dump.emplace_back( "TOOL", _( "<bold>Turns into</bold>: " ),
                               amount > 1 ?
                               string_format( _( "%s (%d %s)" ),
                                              transform.container->nname( 1 ), amount, transform.target->nname( amount ) ) :
                               string_format( _( "%s (%s)" ),
                                              transform.container->nname( 1 ), transform.target->nname( amount ) ) );
        } else {
            dump.emplace_back( "TOOL", _( "<bold>Turns into</bold>: " ),
                               string_format( _( "%s (%d)" ), transform.target->nname( amount ), amount ) );
        }
    } else {
        dump.emplace_back( "TOOL", _( "<bold>Turns into</bold>: " ),
                           amount > 1 ?
                           string_format( _( "%d %s" ), amount, transform.target->nname( amount ) ) :
                           string_format( _( "%s" ), transform.target->nname( amount ) ) );
    }

    if( transform.target_timer > 0_seconds ) {
        dump.emplace_back( "TOOL", _( "Countdown: " ), to_seconds<int>( transform.target_timer ) );
    }

    const auto *explosion_use = dummy.get_use( "explosion" );
    if( explosion_use != nullptr ) {
        explosion_use->get_actor_ptr()->info( it, dump );
    }
}

int iuse_transform::transformation_timer_seconds() const
{
    return to_seconds<int>( transform.target_timer );
}

bool iuse_transform::transformation_uses_ups() const
{
    return transform.target->has_flag( flag_id( "USE_UPS" ) );
}

ret_val<void> iuse_transform::can_use_from_sling( const Character &who, const item &round,
        map *here, const tripoint_bub_ms &pos ) const
{
    iuse_transform activation = *this;
    activation.need_wielding = false;
    if( activation.need_fire &&
        ( who.is_underwater() || !ccb::domains::character::has_fire( who, activation.need_fire ) ) ) {
        return ret_val<void>::make_failure( _( "You need a usable source of fire to light this fuse." ) );
    }
    return activation.can_use( who, round, here, pos );
}

std::optional<int> iuse_transform::use_from_sling( Character &who, item &round,
        map *here, const tripoint_bub_ms &pos ) const
{
    iuse_transform activation = *this;
    activation.need_wielding = false;
    return activation.use( &who, round, here, pos );
}

std::unique_ptr<iuse_actor> delayed_transform_iuse::clone() const
{
    return std::make_unique<delayed_transform_iuse>( *this );
}

void delayed_transform_iuse::load( const JsonObject &obj, const std::string &src )
{
    iuse_transform::load( obj, src );
    mandatory( obj, false, "not_ready_msg", not_ready_msg );
    mandatory( obj, false, "transform_age", transform_age );
}

int delayed_transform_iuse::time_to_do( const item &it, const time_point &now ) const
{
    // TODO: change return type to time_duration
    return transform_age - to_turns<int>( ccb::domains::items::age( it, now ) );
}

std::optional<int> delayed_transform_iuse::use( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos ) const
{
    if( time_to_do( it, calendar::now( p != nullptr ? p->world() : ( here != nullptr ? here->world() :
                                       nullptr ) ) ) > 0 ) {
        p->add_msg_if_player( m_info, "%s", not_ready_msg );
        return std::nullopt;
    }
    return iuse_transform::use( p, it, here, pos );
}

std::optional<int> delayed_transform_iuse::use_with_choices( Character *p, item &it,
        map *here, const tripoint_bub_ms &pos, const item_activation_choices &choices ) const
{
    if( !p || time_to_do( it, calendar::now( p->world() ) ) > 0 ) {
        return std::nullopt;
    }
    return iuse_transform::use_with_choices( p, it, here, pos, choices );
}

void emit_actor::load( const JsonObject &obj, const std::string & )
{
    optional( obj, false, "emits", emits );
    optional( obj, false, "scale_qty", scale_qty, false );
}

std::optional<int> emit_actor::use( Character *, item &it, map *here,
                                    const tripoint_bub_ms &pos ) const
{
    const float scaling = scale_qty ? it.charges : 1.0f;
    for( const auto &e : emits ) {
        here->emit_field( pos, e, scaling );
    }

    return 1;
}

std::unique_ptr<iuse_actor> emit_actor::clone() const
{
    return std::make_unique<emit_actor>( *this );
}

void emit_actor::finalize( const itype_id &my_item_type )
{
    /*
    // TODO: This must be called after all finalization
    for( const auto& e : emits ) {
        if( !e.is_valid() ) {
            debugmsg( "Item %s has unknown emit source %s", my_item_type.c_str(), e.c_str() );
        }
    }
    */

    if( scale_qty && !item::count_by_charges( my_item_type ) ) {
        debugmsg( "Item %s has emit_actor with scale_qty, but is not counted by charges",
                  my_item_type.c_str() );
        scale_qty = false;
    }
}


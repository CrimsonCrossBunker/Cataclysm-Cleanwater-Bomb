#include "domains/creatures/creature_render_view.h"

#include "domains/systems/color_grading_mask.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/systems/magic_enchantment.h"
#include "sim/map/map_world_access.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mtype.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/monster_weather_dormancy.h"

namespace
{
int rotation_for( FacingDirection facing )
{
    return facing == FacingDirection::RIGHT ? 0 : facing == FacingDirection::LEFT ? -1 : -2;
}

std::string body_size_to_modifier_state( const creature_size size )
{
    switch( size ) {
        case creature_size::tiny:
            return "tiny";
        case creature_size::small:
            return "small";
        case creature_size::medium:
            return "medium";
        case creature_size::large:
            return "large";
        case creature_size::huge:
            return "huge";
        default:
            return "medium";
    }
}

character_state_snapshot capture_character_state_snapshot( const Character &ch )
{
    // Ported from Cataclysm-BN PR #7929 by AzmodiusX (Jarreth Weiler), CC-BY-SA-3.0.
    character_state_snapshot snap;
    const move_mode_id mode = ch.current_movement_mode();
    if( mode.is_valid() && !mode.str().empty() ) {
        snap.movement_mode = mode.str();
    }
    if( const npc *guy = dynamic_cast<const npc *>( &ch ) ) {
        if( guy->current_activity_id ) {
            snap.activity = guy->current_activity_id.str();
        }
    } else if( ch.mind().activity ) {
        snap.activity = ch.mind().activity.id().str();
    }
    snap.downed = ch.has_effect( efftype_id( "downed" ) );
    // Separate sleeping / trying to sleep from active prone crawling: both set move_mode_prone
    // mechanically, so treat them as lying_down so slot 4/5 overrides slot 16.
    snap.lying_down = ch.has_effect( efftype_id( "lying_down" ) ) ||
                      ch.has_effect( efftype_id( "sleep" ) ) ||
                      snap.activity == "ACT_TRY_SLEEP";
    snap.body_size = body_size_to_modifier_state( ch.get_size() );
    return snap;
}
} // namespace

bool is_creature_overlay_icon( const std::string &id )
{
    return id.compare( 0, 7, "effect_" ) == 0 || move_mode_id( id ).is_valid();
}

entity_render_view capture_character_render_view( const Character &ch,
        FacingDirection facing_override )
{
    entity_render_view view;
    view.male = ch.get_gender();
    view.color_grading = ch.get_color_grading_mask();
    view.state_modifiers = capture_character_state_snapshot( ch );
    view.rotation = rotation_for( facing_override == FacingDirection::NONE ? ch.facing :
                                  facing_override );
    const std::vector<trait_id> mutations = ccb::domains::character::get_functioning_mutations( ch,
                                            true,
    false, []( const mutation_branch & mut ) {
        return mut.override_look.has_value();
    } );
    if( mutations.empty() ) {
        const bool controlled = ch.world() != nullptr && ch.world()->controls() != nullptr ?
                                ch.world()->controls()->controlled( ch ) : ch.has_native_player_control();
        view.body = !controlled ? ( ch.get_gender() ? "npc_male" : "npc_female" ) :
                    ( ch.get_gender() ? "player_male" : "player_female" );
        view.category = "none";
        view.overlays = ccb::domains::character::get_overlay_ids( ch,  &view.overlay_masks );
    } else {
        const mutation_branch::OverrideLook &look = *mutations.front().obj().override_look;
        view.body = look.id;
        view.category = look.tile_category;
        view.overlays = ccb::domains::character::get_overlay_ids_when_override_look( ch );
    }
    return view;
}

entity_render_view capture_monster_overlay_view( const monster &mon )
{
    entity_render_view view;
    view.rotation = rotation_for( mon.facing );
    view.stack_overlays = true;
    view.color_grading = mon.get_color_grading_mask();
    view.overlays = mon.get_overlay_ids( &view.overlay_masks );
    return view;
}

void Character::populate_render_view( creature_render_view &view,
                                      const FacingDirection facing_override ) const
{
    view.character = capture_character_render_view( *this, facing_override );
    view.character_result = true;
}

void monster::populate_render_view( creature_render_view &view,
                                    const FacingDirection /*facing_override*/ ) const
{
    view.rotation = facing == FacingDirection::RIGHT ? 0 :
                    facing == FacingDirection::LEFT ? -1 : -2;
    if( view.rotation < -1 ) {
        return;
    }
    view.body = type->id.str();
    if( ccb::domains::creatures::is_weather_frozen( *this ) ) {
        view.variant = "frozen";
    }
    view.color_grading = get_color_grading_mask();
    view.species = type->species.empty() ? std::string{} :
                   type->species.begin()->str();
    if( has_effect( efftype_id( "ridden" ) ) ) {
        view.ridden_body = "rid_" + view.body;
        if( mounted_player ) {
            view.rider = capture_character_render_view( *mounted_player, FacingDirection::NONE );
        }
    }
    Creature *summoner = has_flag( mon_flag_COPY_SUMMONER_LOOK ) ? get_summoner() : nullptr;
    if( summoner ) {
        view.body.clear();
        if( const std::optional<mtype_id> summoner_mtype = summoner->monster_type_id() ) {
            view.body = summoner_mtype->str();
        } else {
            summoner->populate_render_view( view, facing );
            if( view.character ) {
                view.character->color_grading = view.color_grading;
            }
        }
        view.ridden_body.clear();
    } else if( has_flag( mon_flag_COPY_AVATAR_LOOK ) ) {
        view.body.clear();
        view.ridden_body.clear();
        ccb::sim::WorldRuntime *const wr = world();
        if( wr != nullptr && wr->primary_avatar() != nullptr ) {
            view.character = capture_character_render_view( wr->u(), facing );
            view.character->color_grading = view.color_grading;
        }
        // Retain the legacy copy-avatar branch's false result after drawing.
    }
    view.monster_overlays = capture_monster_overlay_view( *this );
}

std::optional<creature_render_view> capture_creature_render_view( const map &here,
        Character &you, const Creature *critter, const tripoint_bub_ms &p, bool invisible )
{
    ccb::sim::WorldRuntime *const wr = ccb::sim::map_world( here ) != nullptr ? ccb::sim::map_world(
                                           here ) : you.world();
    if( critter && critter->is_underwater() &&
        ccb::domains::maps::has_flag( here, ter_furn_flag::TFLAG_SWIM_UNDER, p ) && !you.is_underwater() ) {
        critter = you.pos_bub() == p ? &you :
                  ( wr != nullptr && wr->creatures() != nullptr ?
                    wr->creatures()->creature_at<npc>( p ) : nullptr );
    }
    creature_render_view view;
    if( !critter ) {
        return std::nullopt;
    }
    view.color_grading = critter->get_color_grading_mask();
    const bool always_visible = critter->has_flag( mon_flag_ALWAYS_VISIBLE );
    const bool visible_branch = !invisible || always_visible;
    if( !visible_branch || !you.sees( here, *critter ) ) {
        const_dialogue d( get_const_talker_for( you ), get_const_talker_for( *critter ) );
        const enchant_cache::special_vision vision = you.enchantment_cache->get_vision( d );
        if( vision.is_empty() || ( !visible_branch &&
                                   wr != nullptr && wr->primary_avatar() != nullptr &&
                                   &you == &wr->u() &&
                                   ( you.cant_see( p ) || vision.ignores_aiming_cone ) ) ) {
            return std::nullopt;
        }
        view.special = true;
        view.body = you.enchantment_cache->get_vision_description_struct( vision, d ).id;
        return view;
    }
    critter->populate_render_view( view, FacingDirection::NONE );
    if( view.character.has_value() || view.monster_overlays.has_value() ) {
        view.disposition = capture_creature_disposition( here, you, *critter );
    }
    return view;
}

std::string capture_creature_disposition( const map &here, Character &you, const Creature &actor )
{
    if( &actor == &you ) {
        return {};
    }
    const bool sees = actor.sees( here, you );
    const Creature::Attitude attitude = actor.attitude_to( you );
    std::string id = "overlay_" + Creature::attitude_raw_string( attitude );
    if( sees && !you.has_trait( trait_id( "INATTENTIVE" ) ) ) {
        id += "_sees_player";
    }
    return id;
}

#include "domains/movement/grappling.h"
#include <algorithm>
#include <memory>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "item.h"
#include "domains/items/item_pocket.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/rng.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/monster_ops.h"

static const character_modifier_id
character_modifier_grab_break_limb_mod( "grab_break_limb_mod" );

static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_webbed( "webbed" );

static const flag_id json_flag_GRAB( "GRAB" );

static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_rope_6( "rope_6" );
static const itype_id itype_snare_trigger( "snare_trigger" );

static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const json_character_flag json_flag_DOWNED_RECOVERY( "DOWNED_RECOVERY" );

static const limb_score_id limb_score_balance( "balance" );
static const limb_score_id limb_score_grip( "grip" );
static const limb_score_id limb_score_manip( "manip" );

static const skill_id skill_melee( "melee" );
static const skill_id skill_unarmed( "unarmed" );

static const trait_id trait_SLIMY( "SLIMY" );
static const trait_id trait_VISCOUS( "VISCOUS" );

bool ccb::domains::character::can_escape_trap( const Character &char_self,  int difficulty,
        bool manip = false )
{
    int chance = ccb::domains::character::get_arm_str( char_self );
    chance *= manip ? char_self.get_limb_score( limb_score_manip ) : char_self.get_limb_score(
                  limb_score_grip );
    return ccb::sim::random::ratio( char_self.world(),  chance, difficulty );
}

void ccb::domains::character::try_remove_downed( Character &char_self )
{

    /** @EFFECT_DEX increases chance to stand up when knocked down */
    /** @EFFECT_ARM_STR increases chance to stand up when knocked down, slightly */
    // Downed reduces balance score to 10% unless resisted, multiply to compensate
    int chance = ( char_self.get_dex() + ccb::domains::character::get_arm_str(
                       char_self ) / 2.0 ) * char_self.get_limb_score( limb_score_balance ) * 10.0;
    // Always 2,5% chance to stand up
    chance += char_self.has_flag( json_flag_DOWNED_RECOVERY ) ? 20 : 1;
    if( !char_self.has_flag( json_flag_CANNOT_MOVE ) ) {
        if( !ccb::sim::random::ratio( char_self.world(),  chance, 40 ) ) {
            char_self.add_msg_if_player( _( "You struggle to stand." ) );
        } else {
            char_self.add_msg_player_or_npc( m_good,
                                             char_self.has_flag( json_flag_DOWNED_RECOVERY ) ? _( "You deftly roll to your feet." ) :
                                             _( "You stand up." ),
                                             char_self.has_flag( json_flag_DOWNED_RECOVERY ) ? _( "<npcname> deftly rolls to their feet." ) :
                                             _( "<npcname> stands up." ) );
            char_self.remove_effect( effect_downed );
        }
    }
}

void ccb::domains::character::try_remove_bear_trap( Character &char_self )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();

    /* Real bear traps can't be removed without the proper tools or immense strength; eventually this should
       allow normal players two options: removal of the limb or removal of the trap from the ground
       (at which point the player could later remove it from the leg with the right tools).
       As such we are currently making it a bit easier for players and NPCs to get out of bear traps.
    */
    // If is riding, then despite the character having the effect, it is the mounted creature that escapes.
    if( char_self.is_mounted() ) {
        auto *mon = char_self.body_state().mounted_creature.get();
        if( mon->type->melee_dice * mon->type->melee_sides >= 18 ) {
            if( ccb::sim::random::ratio( char_self.world(),  mon->type->melee_dice * mon->type->melee_sides,
                                         200 ) ) {
                mon->remove_effect( effect_beartrap );
                char_self.remove_effect( effect_beartrap );
                here.spawn_item( char_self.pos_bub(), itype_beartrap );
                ccb::sim::messages::push( char_self.world(),  _( "The %s escapes the bear trap!" ),
                                          mon->get_name() );
            } else {
                char_self.add_msg_if_player( m_bad,
                                             _( "Your %s tries to free itself from the bear trap, but can't get loose!" ), mon->get_name() );
            }
        }
    } else {
        // If we were caught in several bear traps at once, conduct a separate attempt to free for each one
        for( const bodypart_id &bp : char_self.get_all_body_parts() ) {
            if( char_self.has_effect( effect_beartrap, bp ) ) {
                if( ccb::domains::character::can_escape_trap( char_self,  100 ) ) {
                    char_self.remove_effect( effect_beartrap, bp );
                    here.spawn_item( char_self.pos_bub(), itype_beartrap );
                    char_self.add_msg_player_or_npc( m_good, _( "You free yourself from the bear trap!" ),
                                                     _( "<npcname> frees themselves from the bear trap!" ) );
                } else {
                    char_self.add_msg_if_player( m_bad,
                                                 _( "You try to free yourself from the bear trap, but can't get loose!" ) );
                }
            }
        }
    }
}

void ccb::domains::character::try_remove_lightsnare( Character &char_self )
{
    if( char_self.is_mounted() ) {
        auto *mon = char_self.body_state().mounted_creature.get();
        if( ccb::sim::random::ratio( char_self.world(),  mon->type->melee_dice * mon->type->melee_sides,
                                     12 ) ) {
            mon->remove_effect( effect_lightsnare );
            char_self.remove_effect( effect_lightsnare );
            ccb::sim::messages::push( char_self.world(),  _( "The %s escapes the light snare!" ),
                                      mon->get_name() );
        }
    } else {
        if( ccb::domains::character::can_escape_trap( char_self,  12 ) ) {
            char_self.remove_effect( effect_lightsnare );
            char_self.add_msg_player_or_npc( m_good, _( "You free yourself from the light snare!" ),
                                             _( "<npcname> frees themselves from the light snare!" ) );
        } else {
            char_self.add_msg_if_player( m_bad,
                                         _( "You try to free yourself from the light snare, but can't get loose!" ) );
        }
    }
}

void ccb::domains::character::try_remove_heavysnare( Character &char_self )
{
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( char_self.is_mounted() ) {
        auto *mon = char_self.body_state().mounted_creature.get();
        if( mon->type->melee_dice * mon->type->melee_sides >= 7 ) {
            if( ccb::sim::random::ratio( char_self.world(),  mon->type->melee_dice * mon->type->melee_sides,
                                         32 ) ) {
                mon->remove_effect( effect_heavysnare );
                char_self.remove_effect( effect_heavysnare );
                here.spawn_item( char_self.pos_bub(), itype_rope_6 );
                here.spawn_item( char_self.pos_bub(), itype_snare_trigger );
                ccb::sim::messages::push( char_self.world(),  _( "The %s escapes the heavy snare!" ),
                                          mon->get_name() );
            }
        }
    } else {
        if( ccb::domains::character::can_escape_trap( char_self,  32 - char_self.get_dex(), true ) ) {
            char_self.remove_effect( effect_heavysnare );
            char_self.add_msg_player_or_npc( m_good, _( "You free yourself from the heavy snare!" ),
                                             _( "<npcname> frees themselves from the heavy snare!" ) );
            item rope( itype_rope_6, calendar::now( char_self.world() ) );
            item snare( itype_snare_trigger, calendar::now( char_self.world() ) );
            here.add_item_or_charges( char_self.pos_bub(), rope );
            here.add_item_or_charges( char_self.pos_bub(), snare );
        } else {
            char_self.add_msg_if_player( m_bad,
                                         _( "You try to free yourself from the heavy snare, but can't get loose!" ) );
        }
    }
}

void ccb::domains::character::try_remove_crushed( Character &char_self )
{
    if( ccb::domains::character::can_escape_trap( char_self,  100 ) ) {
        char_self.remove_effect( effect_crushed );
        char_self.add_msg_player_or_npc( m_good, _( "You free yourself from the rubble!" ),
                                         _( "<npcname> frees themselves from the rubble!" ) );
    } else {
        char_self.add_msg_if_player( m_bad,
                                     _( "You try to free yourself from the rubble, but can't get loose!" ) );
    }
}

static bool try_remove_mounted_grab( Character &char_self )
{
    auto *mon = char_self.body_state().mounted_creature.get();
    if( mon->has_effect_with_flag( json_flag_GRAB ) ) {
        for( const effect &grab : mon->get_effects_with_flag( json_flag_GRAB ) ) {
            const efftype_id effid = grab.get_effect_type()->id;
            if( !ccb::sim::random::ratio( char_self.world(),
                                          mon->type->melee_skill + mon->type->melee_damage.total_damage(),
                                          mon->get_effect_int( effid ) ) ) {
                ccb::sim::messages::push( char_self.world(),  m_bad, _( "Your %s tries to break free, but fails!" ),
                                          mon->get_name() );
                return false;
            } else {
                ccb::sim::messages::push( char_self.world(),  m_good, _( "Your %s breaks free from the grab!" ),
                                          mon->get_name() );
                mon->remove_effect( effid );
            }
        }
    } else if( ccb::sim::random::chance( char_self.world(), 4 ) ) {
        // No chivalrous zombies letting you go after pulling you off your horse
        ccb::sim::messages::push( char_self.world(),  m_bad, _( "You are pulled from your %s!" ),
                                  mon->get_name() );
        ccb::domains::character::forced_dismount( char_self );
    }
    return true;
}

static bool try_tear_pocket_in_grab( Character &char_self, map &here, ccb::sim::WorldRuntime *wr,
                                     const effect &eff )
{
    std::vector<item_pocket *> pd = char_self.inventory_state().worn.grab_drop_pockets( eff.get_bp() );
    if( pd.empty() ) {
        return false;
    }
    // choose an item to be ripped off
    int index = ccb::sim::random::range( wr,  0, pd.size() - 1 );
    int chance = ccb::sim::random::range( wr,  0, char_self.get_effect_int( eff.get_id(),
                                          eff.get_bp() ) );
    int sturdiness = ccb::sim::random::range( wr,  0,
                     pd[index]->get_pocket_data()->ripoff * 10 );
    add_msg_debug( debugmode::DF_MATTACK, "Tearoff pocket %s chosen, sturdiness %d, tearing chance %d",
                   pd[index]->get_name(), sturdiness, chance );
    // the item is ripped off your character
    if( sturdiness < chance ) {
        pd[index]->spill_contents( &here, ccb::domains::character::adjacent_tile( char_self ) );
        char_self.add_msg_player_or_npc( m_bad,
                                         _( "As you struggle to escape the grab something comes loose and falls to the ground!" ),
                                         _( "As <npcname> struggles to escape the grab something comes loose and falls to the ground!" ) );
        return true;
    }
    return false;
}

static monster *find_limb_grabber( creature_tracker &creatures,
                                   const tripoint_range<tripoint_bub_ms> &surrounding, const effect &eff )
{
    for( const tripoint_bub_ms &loc : surrounding ) {
        monster *mon = creatures.creature_at<monster>( loc );
        if( mon && mon->is_grabbing( eff.get_bp().id() ) ) {
            add_msg_debug( debugmode::DF_MATTACK, "Grabber %s found", mon->name() );
            return mon;
        }
    }
    return nullptr;
}

bool ccb::domains::character::try_remove_grab( Character &char_self,  bool attacking )
{
    if( char_self.is_mounted() ) {
        // Use the same calc as monster::move_effect
        return try_remove_mounted_grab( char_self );
    }
    if( !char_self.has_effect_with_flag( json_flag_GRAB ) ) {
        return true;
    }
    if( !ccb::domains::grappling::escape( char_self, attacking ) ) {
        return false;
    }
    // Need to know who's around for targeted removal
    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                 wr->creatures() != nullptr );
    map &here = wr->current_map();
    creature_tracker &creatures = *wr->creatures();

    // No need to recalculate it in-loop, breaking previous grabs doesn't change skills
    float skill_factor = std::min( 0.8f,
    std::max( {
        static_cast<float>( char_self.get_skill_level( skill_melee ) ) / 10,
        0.1f,
        static_cast<float>( char_self.get_skill_level( skill_unarmed ) ) / 8
    } ) );
    int grab_break_factor = char_self.has_grab_break_tec() ? 10 : 0;
    const tripoint_range<tripoint_bub_ms> &surrounding = here.points_in_radius( char_self.pos_bub(), 1,
            0 );

    // Iterate through all our grabs and attempt to break them one by one
    for( const effect &eff : char_self.get_effects_with_flag( json_flag_GRAB ) ) {
        if( eff.get_id() == efftype_id( "grappled" ) ) {
            continue;
        }
        float escape_chance = 1.0f;
        float grabber_roll = static_cast<float>( eff.get_intensity() );
        // We need to figure out which monster is responsible for this grab early for good messaging
        // For now, one grabber per limb TODO: handle multiple grabbers and decrement intensity
        monster *grabber = find_limb_grabber( creatures, surrounding, eff );

        // Something went wrong, remove grab to be sure and throw an error
        if( grabber == nullptr ) {
            char_self.remove_effect( eff.get_id(), eff.get_bp() );
            add_msg_debug( debugmode::DF_MATTACK, "Orphan grab found and removed" );
            continue;
        }

        // Short out the check when attacking after removing any orphan grabs
        if( attacking ) {
            add_msg_debug( debugmode::DF_MATTACK,
                           "Grab break check triggered by an attack, only removing orphan grabs allowed" );
            continue;
        }

        const bool torn_pocket = try_tear_pocket_in_grab( char_self, here, wr, eff );

        // Limb factor we check directly
        // Stats might get modified by certain grabby effects, check them to be safe
        float stat_factor = std::max( char_self.get_str() / 2, char_self.get_dex() / 3 );
        float limb_factor = ccb::domains::character::get_modifier( char_self,
                            character_modifier_grab_break_limb_mod );
        escape_chance = ( skill_factor * limb_factor ) * 100 + stat_factor;
        grabber_roll = std::max( grabber_roll, escape_chance ) + ccb::sim::random::range( char_self.world(),
                       1, 10 );
        escape_chance += grab_break_factor;
        if( char_self.has_trait( trait_SLIMY ) || char_self.has_trait( trait_VISCOUS ) ) {
            const float slime_factor = char_self.inventory_state().worn.clothing_wetness_mult(
                                           eff.get_bp() ) * 6;
            // Slime offers a 6% bonus to escaping from a grab on a naked body part.
            // Slime exudes from the skin and will only soak through clothes according to their combined breathability and coverage.
            // Since the attacker is grabbing at the outermost layer, that 6% is multiplied by clothing_wetness_mult for that body part.
            escape_chance += slime_factor;
            add_msg_debug( debugmode::DF_MATTACK,
                           "%s is slimy, escape chance increased by %f",
                           eff.get_bp()->name, slime_factor );
        }
        add_msg_debug( debugmode::DF_MATTACK,
                       "Attempting to break grab on %s, grab strength roll %.1f, skill factor %.1f, limb factor %.1f, stat bonus %.1f, grab break bonus %d, escape chance %.1f, final chance %.1f %%",
                       eff.get_bp()->name, grabber_roll, skill_factor, limb_factor, stat_factor, grab_break_factor,
                       escape_chance,
                       escape_chance * 100 / grabber_roll );
        if( torn_pocket ) {
            escape_chance *= 1.5f;
            add_msg_debug( debugmode::DF_MATTACK,
                           "Pocket torn off in the attempt, escape chance increased to %.1f",
                           escape_chance * 100 / eff.get_intensity() );
        }

        // Every attempt burns some stamina - maybe some moves?
        ccb::domains::character::burn_energy_arms( char_self,  -5 * eff.get_intensity() );
        if( ccb::sim::random::ratio( char_self.world(),  escape_chance, grabber_roll ) ) {
            ccb::domains::creatures::remove_grab( *grabber, eff.get_bp().id() );
            add_msg_debug( debugmode::DF_MATTACK, "Removed grab effect %s from monster %s",
                           eff.get_bp()->name, grabber->name() );

            if( grab_break_factor > 0 ) {
                char_self.add_msg_if_player( m_info,
                                             char_self.progression().martial_arts_data->get_grab_break( char_self ).avatar_message.translated(),
                                             grabber->disp_name() );
            } else {
                char_self.add_msg_player_or_npc( m_good, _( "You break %s grab on your %s!" ),
                                                 _( "<npcname> breaks %s grab on their %s!" ), grabber->disp_name( true ),
                                                 eff.get_bp()->name );
            }
            // Remove only this one grab
            char_self.remove_effect( eff.get_id(), eff.get_bp() );
        } else {
            char_self.add_msg_player_or_npc( m_bad, _( "You try to break %s grab on your %s, but fail!" ),
                                             _( "<npcname> tries to break out of the grab, but fails!" ), grabber->disp_name( true ),
                                             eff.get_bp()->name );
        }
    }

    // We have attempted to break every grab but have failed to break at least one
    // Attacks only get the abbreviated grab check, grabs don't prevent attacking
    if( char_self.has_effect_with_flag( json_flag_GRAB ) && !attacking ) {
        return false;
    }
    return true;
}

void ccb::domains::character::try_remove_webs( Character &char_self )
{
    if( char_self.is_mounted() ) {
        auto *mon = char_self.body_state().mounted_creature.get();
        if( ccb::sim::random::ratio( char_self.world(),  mon->type->melee_dice * mon->type->melee_sides,
                                     6 * char_self.get_effect_int( effect_webbed ) ) ) {
            ccb::sim::messages::push( char_self.world(),  _( "The %s breaks free of the webs!" ),
                                      mon->get_name() );
            mon->remove_effect( effect_webbed );
            char_self.remove_effect( effect_webbed );
        }
    } else if( ccb::domains::character::can_escape_trap( char_self,
               6 * char_self.get_effect_int( effect_webbed ) ) ) {
        char_self.add_msg_player_or_npc( m_good, _( "You free yourself from the webs!" ),
                                         _( "<npcname> frees themselves from the webs!" ) );
        char_self.remove_effect( effect_webbed );
    } else {
        char_self.add_msg_if_player( _( "You try to free yourself from the webs, but can't get loose!" ) );
    }
}

void ccb::domains::character::try_remove_impeding_effect( Character &char_self )
{
    for( const effect &eff : char_self.get_effects_with_flag( flag_EFFECT_IMPEDING ) ) {
        const efftype_id &eff_id = eff.get_id();
        if( char_self.is_mounted() ) {
            auto *mon = char_self.body_state().mounted_creature.get();
            if( ccb::sim::random::ratio( char_self.world(),  mon->type->melee_dice * mon->type->melee_sides,
                                         6 * char_self.get_effect_int( eff_id ) ) ) {
                ccb::sim::messages::push( char_self.world(),  _( "The %s breaks free!" ), mon->get_name() );
                mon->remove_effect( eff_id );
                char_self.remove_effect( eff_id );
            }
            /** @EFFECT_STR increases chance to escape webs */
        } else if( ccb::domains::character::can_escape_trap( char_self,
                   6 * char_self.get_effect_int( eff_id ) ) ) {
            char_self.add_msg_player_or_npc( m_good, _( "You free yourself!" ),
                                             _( "<npcname> frees themselves!" ) );
            char_self.remove_effect( eff_id );
        } else {
            char_self.add_msg_if_player( _( "You try to free yourself, but can't!" ) );
        }
    }
}

bool Character::move_effects( bool attacking )
{
    if( martial_grapple_blocks_movement( *this ) && !attacking ) {
        return false;
    }
    if( has_effect( effect_downed ) ) {
        ccb::domains::character::try_remove_downed( *this );
        return false;
    }
    if( has_effect( effect_webbed ) ) {
        ccb::domains::character::try_remove_webs( *this );
        return false;
    }
    if( has_effect( effect_lightsnare ) ) {
        ccb::domains::character::try_remove_lightsnare( *this );
        return false;

    }
    if( has_effect( effect_heavysnare ) ) {
        ccb::domains::character::try_remove_heavysnare( *this );
        return false;
    }
    if( has_effect( effect_beartrap ) ) {
        ccb::domains::character::try_remove_bear_trap( *this );
        return false;
    }
    if( has_effect( effect_crushed ) ) {
        ccb::domains::character::try_remove_crushed( *this );
        return false;
    }
    if( has_effect_with_flag( flag_EFFECT_IMPEDING ) ) {
        ccb::domains::character::try_remove_impeding_effect( *this );
        return false;
    }

    // Below this point are things that allow for movement if they succeed

    // Currently we only have one thing that forces movement if you succeed, should we get more
    // than this will need to be reworked to only have success effects if /all/ checks succeed
    if( has_effect( effect_in_pit ) ) {
        /** @EFFECT_DEX increases chance to escape pit, slightly */
        if( !ccb::domains::character::can_escape_trap( *this,  40 - get_dex() / 2 ) ) {
            add_msg_if_player( m_bad, _( "You try to escape the pit, but slip back in." ) );
            return false;
        } else {
            add_msg_player_or_npc( m_good, _( "You escape the pit!" ),
                                   _( "<npcname> escapes the pit!" ) );
            remove_effect( effect_in_pit );
        }
    }
    // Attempt to break grabs, only check for orphan grabs on attack
    if( has_flag( json_flag_GRAB ) ) {
        return ccb::domains::character::try_remove_grab( *this,  attacking );
    }
    return true;
}

void ccb::domains::character::wait_effects( Character &char_self,  bool attacking )
{
    if( char_self.has_effect( effect_downed ) ) {
        ccb::domains::character::try_remove_downed( char_self );
        return;
    }
    if( char_self.has_effect( effect_beartrap ) ) {
        ccb::domains::character::try_remove_bear_trap( char_self );
        return;
    }
    if( char_self.has_effect( effect_lightsnare ) ) {
        ccb::domains::character::try_remove_lightsnare( char_self );
        return;
    }
    if( char_self.has_effect( effect_heavysnare ) ) {
        ccb::domains::character::try_remove_heavysnare( char_self );
        return;
    }
    if( char_self.has_effect( effect_webbed ) ) {
        ccb::domains::character::try_remove_webs( char_self );
        return;
    }
    if( char_self.has_effect_with_flag( flag_EFFECT_IMPEDING ) ) {
        ccb::domains::character::try_remove_impeding_effect( char_self );
        return;
    }
    if( char_self.has_flag( json_flag_GRAB ) && !attacking &&
        !ccb::domains::character::try_remove_grab( char_self,  false ) ) {
        return;
    }
}


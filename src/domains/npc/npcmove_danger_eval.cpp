#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_combat_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc_perception_cache.h"
#include "domains/map/clzones.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );
static const damage_type_id damage_stab( "stab" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_npc_fire_bad( "npc_fire_bad" );
static const efftype_id effect_npc_player_still_looking( "npc_player_still_looking" );
static const efftype_id effect_npc_run_away( "npc_run_away" );
static const trait_id trait_RETURN_TO_START_POS( "RETURN_TO_START_POS" );
static const zone_type_id zone_type_NPC_RETREAT( "NPC_RETREAT" );
static constexpr float MAX_FLOAT = 5000000000.0f;

static std::optional<tripoint_bub_ms> try_find_retreat_or_ally_escape_path(
    npc &who, const ccb::sim::WorldRuntime &rt, map &here,
    const bool careful_retreat, const bool run_to_friend )
{
    if( who.path.empty() && careful_retreat ) {
        add_msg_debug( debugmode::DF_NPC_MOVEAI,
                       "%s doesn't already have an escape path.  Checking for retreat zone.", who.identity().name );
        const zone_type_id retreat_zone = zone_type_NPC_RETREAT;
        const tripoint_abs_ms abs_pos = who.pos_abs();
        cata_assert( rt.zones() != nullptr );
        const std::optional<tripoint_abs_ms> retreat_target =
            rt.zones()->get_nearest( retreat_zone, abs_pos, MAX_VIEW_DISTANCE, who.identity().fac_id );
        if( retreat_target && *retreat_target != abs_pos ) {
            add_msg_debug( debugmode::DF_NPC_MOVEAI,
                           "<color_light_gray>%s is </color><color_brown>repositioning</color> to %s",
                           who.identity().name, here.get_bub( *retreat_target ).to_string_writable() );
            who.update_path( here.get_bub( *retreat_target ) );
        }
        if( !who.path.empty() ) {
            return who.path[0];
        }
        add_msg_debug( debugmode::DF_NPC_MOVEAI,
                       "<color_light_gray>%s did not detect a zone to reposition to, or is too panicked.  Checking to see if there's an ally.</color>",
                       who.identity().name );
    }
    if( who.path.empty() && run_to_friend && who.is_player_ally() ) {
        cata_assert( rt.primary_character() != nullptr );
        Character &player_character = rt.player();
        const int dist = rl_dist( who.pos_bub(), player_character.pos_bub() );
        if( dist > who.desired_follow_radius() ) {
            add_msg_debug( debugmode::DF_NPC_MOVEAI,
                           "<color_light_gray>%s is repositioning closer to</color> you", who.identity().name );
            tripoint_bub_ms destination = player_character.pos_bub();
            int loop_avoider = 0;
            while( !who.can_move_to( destination ) && loop_avoider < 10 ) {
                destination.x() += ccb::sim::random::range( player_character.world(), -2, 2 );
                destination.y() += ccb::sim::random::range( player_character.world(), -2, 2 );
                loop_avoider += 1;
            }
            who.update_path( destination );
            if( loop_avoider == 10 ) {
                add_msg_debug( debugmode::DF_NPC_MOVEAI,
                               "<color_red>%s had to break out of an infinite loop when looking for a good escape destination</color>.  This might not be that big a deal but if you're seeing this a lot, there might be something wrong in good_escape_direction().",
                               who.identity().name );
            }
        }
    } else {
        add_msg_debug( debugmode::DF_NPC_MOVEAI,
                       "<color_light_gray>%s couldn't find anywhere preset to reposition to.  Looking for a random location.</color>",
                       who.identity().name );
    }
    return std::nullopt;
}

tripoint_bub_ms npc::good_escape_direction( bool include_pos )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    // if NPC is repositioning rather than fleeing, they do smarter things
    add_msg_debug( debugmode::DF_NPC_MOVEAI,
                   "<color_brown>good_escape_direction</color> activated by %s", identity_.name );

    // To do: Eventually careful_retreat should determine if NPC will go to previously identified
    // safe locations.  For now it just sends them to a retreat zone if one exists.
    bool careful_retreat = mem_combat.repositioning || mem_combat.panic == 0;
    if( !careful_retreat ) {
        careful_retreat = mem_combat.panic < 10 + personality.bravery + get_int();
        if( !careful_retreat ) {
            add_msg_debug( debugmode::DF_NPC_MOVEAI, "%s is panicking too much to use retreat zones and stuff.",
                           identity_.name );
        } else {
            add_msg_debug( debugmode::DF_NPC_MOVEAI, "%s is running away but still being smart about it.",
                           identity_.name );
        }
    }
    //if not, consider regrouping on the player if they're getting far away.
    //in the future this should run to the strongest nearby ally, remembered in mem_combat or cached.
    bool run_to_friend = mem_combat.repositioning || mem_combat.panic == 0;
    if( !run_to_friend ) {
        run_to_friend = mem_combat.panic < 10 + personality.bravery + op_of_u.trust;
    }
    if( const std::optional<tripoint_bub_ms> step =
            try_find_retreat_or_ally_escape_path( *this, *rt, here, careful_retreat, run_to_friend ) ) {
        return *step;
    }


    if( !path.empty() && !sees_dangerous_field( path.front() ) &&
        !is_no_go_position( here.get_abs( path.front() ) ) ) {
        return path.front();
    }

    std::vector<tripoint_bub_ms> candidates;

    const auto rate_pt = [&]( const tripoint_bub_ms & pt, const float threat_val ) {
        if( !can_move_to( pt, !rules.has_flag( ally_rule::allow_bash ) ) ) {
            add_msg_debug( debugmode::DF_NPC_MOVEAI,
                           "<color_dark_gray>%s can't move to %s. Rate_pt returning absurdly high rating.</color>",
                           identity_.name, pt.to_string_writable() );
            return MAX_FLOAT;
        }
        float rating = threat_val;
        for( const auto &e : here.field_at( pt ) ) {
            if( is_dangerous_field( e.second ) ) {
                // Note, field danger should be rated more specifically than this,
                // to distinguish eg fire vs smoke. Probably needs to be handled by field code, not here.
                add_msg_debug( debugmode::DF_NPC_MOVEAI,
                               "<color_dark_gray>%s spotted field %s at %s; adding %f to rating</color>", identity_.name,
                               e.second.name(), pt.to_string_writable(), e.second.get_field_intensity() );
                rating += e.second.get_field_intensity();
            }
        }
        return rating;
    };

    float best_rating = include_pos ? rate_pt( pos_bub(), 0.0f ) : FLT_MAX;
    candidates.emplace_back( pos_bub() );

    std::map<direction, float> adj_map;
    int num_points_searched = 1;
    for( direction pt_dir : npc_threat_dir ) {
        const tripoint_bub_ms pt = pos_bub() + displace_XY( pt_dir );
        float cur_rating = rate_pt( pt, ai_cache.threat_map[ pt_dir ] );
        adj_map[pt_dir] = cur_rating;
        if( cur_rating == best_rating ) {
            add_msg_debug( debugmode::DF_NPC_MOVEAI,
                           "<color_light_gray>%s thinks </color><color_light_blue>%s</color><color_light_gray> is the best retreat spot they've seen so far</color><color_light_blue> rated %1.2f</color><color_light_gray>after checking %i candidates</color>",
                           identity_.name, pt.to_string_writable(), best_rating, num_points_searched );
            candidates.emplace_back( pos_bub() + displace_XY( pt_dir ) );
        } else if( cur_rating < best_rating ) {
            if( ccb::sim::random::chance( here.world(),  5 ) ) {
                add_msg_debug( debugmode::DF_NPC_MOVEAI,
                               "<color_dark_gray>%s just wants to let you know, esteemed debugger, that they're still checking escape points but haven't found any new good ones.  Checked %i.</color>",
                               identity_.name, num_points_searched );
            }
            candidates.clear();
            candidates.emplace_back( pos_bub() + displace_XY( pt_dir ) );
            best_rating = cur_rating;
        }
        num_points_searched += 1;
    }
    ( void )num_points_searched;
    tripoint_bub_ms redirect_goal = random_entry( here.world(),  candidates );
    add_msg_debug( debugmode::DF_NPC_MOVEAI, "%s is repositioning to %s", identity_.name,
                   redirect_goal.to_string_writable() );
    return redirect_goal;
}

bool npc::sees_dangerous_field( const tripoint_bub_ms &p ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    return is_dangerous_fields( here.field_at( p ) );
}

bool npc::could_move_onto( const tripoint_bub_ms &p ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( !here.passable_through( p ) ) {
        return false;
    }

    if( !sees_dangerous_field( p ) ) {
        return true;
    }

    const field fields_here = here.field_at( pos_bub() );
    for( const auto &e : here.field_at( p ) ) {
        if( !is_dangerous_field( e.second ) ) {
            continue;
        }

        const auto *entry_here = fields_here.find_field( e.first );
        if( entry_here == nullptr || entry_here->get_field_intensity() < e.second.get_field_intensity() ) {
            return false;
        }
    }

    return true;
}

std::vector<sphere> npc::find_dangerous_explosives() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    std::vector<sphere> result;

    const ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache( rt );
    const bool has_explosives = ( perception_cache != nullptr && perception_cache->active_map == &here )
                                ? perception_cache->has_active_explosives
                                : ccb::domains::npcs::map_has_active_special(
                                    here, special_item_type::explosive );
    if( !has_explosives ) {
        return result;
    }

    const auto active_items = ccb::domains::maps::get_active_items_in_radius( here,  pos_bub(),
                              MAX_VIEW_DISTANCE,
                              special_item_type::explosive );

    for( const item_location &elem : active_items ) {
        const use_function *use = elem->type->get_use( "explosion" );

        if( !use ) {
            continue;
        }

        const std::optional<int> safe_range_opt =
            use->get_actor_ptr() ? use->get_actor_ptr()->explosion_safe_range() : std::nullopt;
        if( !safe_range_opt ) {
            continue;
        }
        const int safe_range = *safe_range_opt;

        if( rl_dist( pos_abs(), elem.pos_abs() ) >= safe_range ) {
            continue;   // Far enough.
        }

        const int turns_to_evacuate = 2 * safe_range / speed_rating();

        if( elem->charges > turns_to_evacuate ) {
            continue;   // Consider only imminent dangers.
        }

        result.emplace_back( elem.pos_bub( here ).raw(), safe_range );
    }

    return result;
}

float npc::evaluate_monster( const monster &target, int dist ) const
{
    float speed = target.speed_rating();
    float scaled_distance = std::max( 1.0f, dist * dist / ( speed * 250.0f ) );
    float hp_percent = static_cast<float>( target.get_hp() ) / target.get_hp_max();
    float diff = std::max( static_cast<float>( target.type->get_total_difficulty() ),
                           NPC_DANGER_VERY_LOW );
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_yellow>evaluate_monster </color><color_dark_gray>%s thinks %s threat level is <color_light_gray>%1.2f</color><color_dark_gray> before considering situation.  Speed rating: %1.2f; dist: %i; scaled_distance: %1.0f; HP: %1.0f%%</color>",
                   identity_.name, target.type->nname(), diff, speed, dist, scaled_distance, hp_percent * 100 );
    // Note that the danger can pass below "very low" if the monster is weak and far away.
    diff *= ( hp_percent * 0.5f + 0.5f ) / scaled_distance;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s puts final %s threat level at </color>%1.2f<color_light_gray> after counting speed, distance, hp</color>",
                   identity_.name, target.type->nname(), diff );
    return std::min( diff, NPC_MONSTER_DANGER_MAX );
}

float npc::evaluate_character( const Character &candidate, bool my_gun, bool enemy )
{
    float threat = 0.0f;
    bool candidate_gun = candidate.get_wielded_item() && candidate.get_wielded_item()->is_gun();
    const item &candidate_weap = candidate.get_wielded_item() ? *candidate.get_wielded_item() :
                                 null_item_reference();
    double candidate_weap_val = ccb::domains::character::evaluate_weapon( candidate,  candidate_weap );
    float candidate_health =  candidate.hp_percentage() / 100.0f;
    float armour = estimate_armour( candidate );
    float speed = std::max( 0.25f, candidate.get_speed() / 100.0f );
    const npc *companion = dynamic_cast<const npc *>( &candidate );
    const bool is_fleeing = candidate.has_effect( effect_npc_run_away ) &&
                            ( !companion || !companion->mem_combat.repositioning );
    int perception_inverted = std::max( ( 20 - get_per() ), 0 );
    if( candidate.has_effect( effect_bleed ) ) {
        int bleed_intensity = 0;
        for( const bodypart_id &bp : candidate.get_all_body_parts() ) {
            const effect &bleediness = candidate.get_effect( effect_bleed, bp );
            if( !bleediness.is_null() && bleediness.get_intensity() > perception_inverted / 2 ) {
                // unlike in evaluate self, NPCs can't notice bleeding in others unless it's pretty high.
                bleed_intensity += bleediness.get_intensity();
            }
        }
        candidate_health *= std::max( 1.0f - bleed_intensity / 10.0f, 0.25f );
        add_msg_debug( debugmode::DF_NPC_COMBATAI,
                       "<color_red>%s is bleeeeeeding…</color>, intensity %i", candidate.disp_name(), bleed_intensity );
    }
    if( !enemy ) {
        const bool controlled = candidate.world() != nullptr && candidate.world()->controls() != nullptr ?
                                candidate.world()->controls()->controlled( candidate ) :
                                candidate.has_native_player_control();
        if( candidate_gun || ( is_player_ally() && controlled ) ) {
            // later we should evaluate if the NPC trusts the player enough to stick to them so reliably
            int dist = rl_dist( pos_bub(), candidate.pos_bub() );
            if( dist > mem_combat.formation_distance ) {
                mem_combat.formation_distance = std::max( dist, mem_combat.engagement_distance );
            }
        }
    }

    if( !my_gun ) {
        speed = std::max( speed, 0.5f );
    };

    threat += my_gun && enemy ? candidate.get_dodge() / 2.0f : candidate.get_dodge();
    threat += armour;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_cyan>evaluate_character </color><color_light_gray>%s assesses %s defense value as %1.2f.</color>",
                   identity_.name, candidate.disp_name( true ), threat );

    if( enemy && candidate_gun && !my_gun ) {
        add_msg_debug( debugmode::DF_NPC_COMBATAI,
                       "<color_light_gray>%s has a gun and %s doesn't; %s adjusts threat accordingly.</color>",
                       candidate.disp_name(), identity_.name, identity_.name );
        candidate_weap_val *= 1.5f;
    }
    threat += candidate_weap_val;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s assesses %s weapon value as %1.2f.</color>",
                   identity_.name, candidate.disp_name( true ), candidate_weap_val );
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s assesses</color> %s threat: %1.2f <color_light_gray>before personality and situation changes.</color>",
                   identity_.name,
                   candidate.disp_name( true ), threat );
    if( enemy ) {
        threat -= static_cast<float>( personality.aggression );
    } else {
        threat +=  static_cast<float>( personality.bravery );
    }

    threat *= speed;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s scales %s threat by %1.0f%% based on speed.</color>",
                   identity_.name, candidate.disp_name( true ), speed * 100.0f );
    threat *= candidate_health;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s scales %s threat by %1.0f%% based on remaining health.</color>",
                   identity_.name,
                   candidate.disp_name( true ), candidate_health * 100.0f );

    if( is_fleeing ) {
        threat *= 0.5f;
        add_msg_debug( debugmode::DF_NPC_COMBATAI,
                       "<color_light_gray>%s scales %s threat by 50%% because they're running away.</color>",
                       identity_.name,
                       candidate.disp_name( true ) );
    }
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s sets </color>%s threat: %1.2f <color_light_gray>before perception randomization.</color>",
                   identity_.name,
                   candidate.disp_name( true ), threat );
    // the math for perception fuzz is this way to make it more human readable because I kept making silly errors.
    // I hope this helps you too. If not, well, sorry bud.
    // Anyway the higher your perception gets the more accurate and predictable your rating is.
    // this will become more valuable the more skilled we make NPCs at assessing enemies.
    // At time of writing they're bad at it so this is mostly just me patting myself on the back for adding a cool looking feature.
    int perception_factor = ccb::sim::random::range( candidate.world(),  -10,
                            10 ) * perception_inverted;

    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s randomizes %s threat by %1.1f%% based on perception factor %i.</color>  Final threat %1.2f",
                   identity_.name, candidate.disp_name( true ), threat * perception_factor / 1000.0f,
                   perception_factor,
                   threat +  threat * perception_factor / 1000.0f );
    threat += threat * perception_factor / 1000.0f;

    add_msg_debug( debugmode::DF_NPC, "<color_light_gray>%s assesses </color>%s final threat: %1.2f",
                   identity_.name,
                   candidate.disp_name( true ),
                   threat );
    return std::min( threat, NPC_CHARACTER_DANGER_MAX );
}

float npc::evaluate_self( bool my_gun )
{
    float threat = 0.0f;
    const double &my_weap_val = ai_cache.my_weapon_value;
    // the worse pain the NPC is in, the more likely they are to overestimate the severity of their injuries.
    // the more perceptive they are, the more they're able to see how bad it really is.
    // Randomize it such that it becomes more swingy as their emotions and pain grow higher.
    float pain_factor = ccb::sim::random::range( world(),  0.0f,
                        static_cast<float>( get_pain() ) / static_cast<float>( get_per() ) );
    mem_combat.my_health = ( hp_percentage() - pain_factor ) / 100.0f;
    float armour = estimate_armour( *this );
    float speed = std::max( 0.5f, get_speed() / 100.0f );
    if( my_gun ) {
        // Your speed is less important if you can shoot people.  Pew pew.
        speed = std::max( speed, 0.75f );
    }
    if( has_effect( effect_bleed ) ) {
        int bleed_intensity = 0;
        for( const bodypart_id &bp : get_all_body_parts() ) {
            const effect &bleediness = get_effect( effect_bleed, bp );
            if( !bleediness.is_null() ) {
                bleed_intensity += bleediness.get_intensity();
            }
        }
        mem_combat.my_health *= std::max( 1.0f - bleed_intensity / 10.0f, 0.25f );
        add_msg_debug( debugmode::DF_NPC_COMBATAI,
                       "<color_red>%s is bleeeeeeding…</color>, intensity %i", identity_.name, bleed_intensity );
        if( mem_combat.my_health < 0.25f ) {
            mem_combat.panic += 1;
        }
    }

    float personality_factor = ( personality.bravery + personality.aggression ) / 10.0f;

    threat += get_dodge();
    threat += armour;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_green>evaluate_self </color><color_light_gray>%s assesses own defense value as %1.2f.</color>",
                   identity_.name, threat );
    mem_combat.my_defence_assess = threat * mem_combat.my_health;

    threat += my_weap_val;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s assesses own weapon value as %1.2f.",
                   identity_.name, my_weap_val );

    if( personality_factor > 0 ) {
        threat *= 1 + personality_factor;
    } else {
        threat /= 1 + abs( personality_factor );
    }

    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s updates own threat to %1.2f based on personality factor %i.",
                   identity_.name, threat, ( personality.bravery + personality.aggression ) / 10 );

    threat *= speed;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s scales own threat by %1.0f%% based on speed.",
                   identity_.name, speed * 100.0f );
    threat *= mem_combat.my_health;
    add_msg_debug( debugmode::DF_NPC_COMBATAI,
                   "<color_light_gray>%s scales own threat by %1.0f%% based on remaining health (reduced by %1.2f%% due to pain).</color>  Final value: %1.2f",
                   identity_.name,
                   mem_combat.my_health * 100.0f, pain_factor, threat );
    add_msg_debug( debugmode::DF_NPC, "%s assesses own threat as %1.2f", identity_.name, threat );
    return std::min( threat, NPC_CHARACTER_DANGER_MAX );
}

float npc::estimate_armour( const Character &candidate ) const
{
    float armour = 0.0f;
    int armour_step;
    int number_of_parts = 0;

    for( bodypart_id part_id : candidate.get_all_body_parts( get_body_part_flags::only_main ) ) {
        armour_step = 0;
        number_of_parts += 1;
        armour_step += candidate.get_armor_type( damage_bash, part_id );
        armour_step += candidate.get_armor_type( damage_cut, part_id );
        armour_step += candidate.get_armor_type( damage_stab, part_id );
        armour_step += candidate.get_armor_type( damage_bullet, part_id );
        add_msg_debug( debugmode::DF_NPC_ITEMAI,
                       "<color_light_gray>%s: %s armour value for %s rated as %i.</color>", identity_.name,
                       candidate.disp_name( true ), body_part_name( part_id ), armour_step );
        if( part_id == bodypart_id( "head" ) || part_id == bodypart_id( "torso" ) ) {
            armour_step *= 4;
            number_of_parts += 3;
        }
        // obtain an average value of the 4 armour types we checked.
        armour += static_cast<float>( armour_step ) / 4.0f;
    }
    armour /= number_of_parts;

    add_msg_debug( debugmode::DF_NPC_ITEMAI,
                   "<color_light_gray>%s rates </color>%s total armour value: %1.2f.", identity_.name,
                   candidate.disp_name( true ), armour );
    // this is a value we could easily cache.
    // I don't know how to do that, I'm supposed to be a writer.
    return armour;
}

std::optional<int> npc_short_term_cache::closest_enemy_to_friendly_distance() const
{
    int distance = INT_MAX;
    for( const weak_ptr_fast<Creature> &buddy : friends ) {
        if( buddy.expired() ) {
            continue;
        }
        for( const weak_ptr_fast<Creature> &enemy : hostile_guys ) {
            if( enemy.expired() ) {
                continue;
            }
            distance = std::min( distance, rl_dist( buddy.lock()->pos_bub(), enemy.lock()->pos_bub() ) );
        }
    }
    if( distance == INT_MAX ) {
        return std::nullopt;
    }
    return distance;
}

void npc::regen_ai_cache()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    auto i = std::begin( ai_cache.sound_alerts );
    creature_tracker &creatures = *rt->creatures();
    if( has_trait( trait_RETURN_TO_START_POS ) &&
        mission != NPC_MISSION_CAMP_RESIDENT ) {
        if( !guard_pos ) {
            guard_pos = pos_abs();
        }
    }
    // Any NPC with persistent guard_pos gets it re-filled into cache.
    // Covers RETURN_TO_START_POS, dialogue-assigned guards, and any future source.
    if( !ai_cache.guard_pos && guard_pos ) {
        ai_cache.guard_pos = guard_pos;
    }
    while( i != std::end( ai_cache.sound_alerts ) ) {
        if( sees( here,  here.get_bub( tripoint_abs_ms( i->abs_pos ) ) ) ) {
            // if they were responding to a call for guards because of thievery
            npc *const sound_source = creatures.creature_at<npc>( here.get_bub( tripoint_abs_ms(
                                          i->abs_pos ) ) );
            if( sound_source ) {
                if( identity_.my_fac == sound_source->identity().my_fac && sound_source->known_stolen_item ) {
                    sound_source->known_stolen_item = nullptr;
                    set_attitude( NPCATT_RECOVER_GOODS );
                }
            }
            i = ai_cache.sound_alerts.erase( i );
            if( ai_cache.sound_alerts.size() == 1 ) {
                path.clear();
            }
        } else {
            ++i;
        }
    }
    float old_assessment = ai_cache.danger_assessment;
    ai_cache.hostile_guys.clear();
    ai_cache.target = shared_ptr_fast<Creature>();
    ai_cache.ally = shared_ptr_fast<Creature>();
    ai_cache.can_heal.clear_all();
    ai_cache.danger = 0.0f;
    ai_cache.total_danger = 0.0f;
    item &weapon = get_wielded_item() ? *get_wielded_item() : null_item_reference();
    ai_cache.my_weapon_value = ccb::domains::character::evaluate_weapon( *this,  weapon );
    ai_cache.dangerous_explosives = find_dangerous_explosives();
    mem_combat.formation_distance = -1;

    mem_combat.assess_enemy = 0.0f;
    mem_combat.assess_ally = 0.0f;
    mem_combat.swarm_count = 0;
    if( mem_combat.reposition_countdown > 0 ) {
        mem_combat.reposition_countdown --;
    }

    if( mem_combat.repositioning && !has_effect( effect_npc_run_away ) &&
        !has_effect( effect_npc_fire_bad ) ) {
        // if NPC no longer has the run away effect and isn't fleeing in panic,
        // they can stop moving away.
        mem_combat.repositioning = false;
        mem_combat.reposition_countdown = 1;
        path.clear();
    }

    assess_danger();
    if( autonomy.plan.task != npc_autonomy_task::none ) {
        const Character *leader = follower_leader();
        if( attitude != NPCATT_FOLLOW || body_state_.in_vehicle || ( leader &&
                leader->body_state().in_vehicle ) ) {
            autonomy.plan = {};
        }
    }
    if( is_player_ally() && !is_safe() ) {
        // Combat invalidates optional loot reservations immediately.
        fetching_item = false;
        wanted_item = {};
    }
    if( old_assessment > NPC_DANGER_VERY_LOW && ai_cache.danger_assessment <= 0 ) {
        warn_about( "relax", 30_minutes );
    } else if( old_assessment <= 0.0f && ai_cache.danger_assessment > NPC_DANGER_VERY_LOW ) {
        warn_about( "general_danger" );
    }
    // Non-allied NPCs with a completed mission should move to the player
    if( !is_player_ally() && !is_stationary( true ) ) {
        cata_assert( rt->primary_character() != nullptr );
        Character &player_character = rt->player();
        for( ::mission *miss : chatbin.missions_assigned ) {
            if( miss->is_complete( getID() ) ) {
                // unless the player found an item and already told the NPC he wanted to keep it
                const mission_goal &mgoal = miss->get_type().goal;
                if( ( mgoal == MGOAL_FIND_ITEM || mgoal == MGOAL_FIND_ANY_ITEM ||
                      mgoal == MGOAL_FIND_ITEM_GROUP ) &&
                    has_effect( effect_npc_player_still_looking ) ) {
                    continue;
                }
                if( pos_abs_omt() != player_character.pos_abs_omt() ) {
                    goal = player_character.pos_abs_omt();
                }
                set_attitude( NPCATT_TALK );
                break;
            }
        }
    }
}

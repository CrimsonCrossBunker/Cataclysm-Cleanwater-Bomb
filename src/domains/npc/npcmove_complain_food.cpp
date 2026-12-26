#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/npc/npc.h"

static const bionic_id bio_radscrubber( "bio_radscrubber" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_hypovolemia( "hypovolemia" );
static const efftype_id effect_infected( "infected" );
static const trait_id trait_IGNORE_SOUND( "IGNORE_SOUND" );
static constexpr int NPC_THIRST_COMPLAIN = 80;  // "Very thirsty"
static constexpr int NPC_HUNGER_COMPLAIN = 160; // The level at which we refuse to do some tasks.

bool npc::consume_food_from_camp( consume_filter filter )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    Character &player_character = rt->player();
    std::optional<basecamp *> potential_bc;
    overmapbuffer &omb = *rt->overmaps();
    for( const tripoint_abs_omt &camp_pos : player_character.identity().camps ) {
        if( rl_dist( camp_pos.xy(), pos_abs_omt().xy() ) < 3 ) {
            potential_bc = omb.find_camp( camp_pos.xy() );
            if( potential_bc ) {
                break;
            }
        }
    }
    if( !potential_bc ) {
        return false;
    }
    basecamp *bcp = *potential_bc;

    // Handle water -- route through stomach so thirst decreases naturally.
    // Skipped when food_only is set (eat_food executor must not satisfy thirst).
    if( filter != consume_filter::food_only &&
        get_thirst() > 40 && bcp->has_water() && bcp->allowed_access_by( *this, true ) ) {
        const units::volume want = std::max( 0_ml,
                                             units::from_milliliter( get_thirst() * 5 ) );
        const units::volume room = metabolism_.stomach.stomach_remaining( *this );
        const units::volume intake = std::min( want, room );
        if( intake > 0_ml ) {
            metabolism_.stomach.ingest( { intake, 0_ml, {} }, calendar::now( world() ) );
            complain_about( "camp_water_thanks", 1_hours,
                            chat_snippets().snip_camp_water_thanks.translated(), false );
            return true;
        }
    }

    // Handle food (skipped in drink_only mode).
    if( filter == consume_filter::drink_only ) {
        return false;
    }
    int current_kcals = get_stored_kcal() + metabolism_.stomach.get_calories() +
                        metabolism_.guts.get_calories();
    int kcal_threshold = get_healthy_kcal() * 19 / 20;
    if( ( get_hunger() > 0 || ccb::domains::character::has_calorie_deficit( *this ) ) &&
        current_kcals < kcal_threshold && bcp->allowed_access_by( *this ) ) {
        // Try to eat a bit more than the bare minimum so that we're not eating every 5 minutes
        // but also don't try to eat a week's worth of food in one sitting
        int desired_kcals = std::min( static_cast<int>( base_metabolic_rate ), std::max( 0,
                                      kcal_threshold + 100 - current_kcals ) );
        int kcals_to_eat = std::min( desired_kcals,
                                     bcp->fac() != nullptr ? bcp->fac()->food_supply().kcal() : 0 );

        if( kcals_to_eat > 0 ) {
            bcp->feed_workers( *this, kcals_to_eat );

            return true;
        } else {
            // We need food but there's none to eat :(
            complain_about( "camp_larder_empty", 1_hours,
                            chat_snippets().snip_camp_larder_empty.translated(), false );
            return false;
        }
    }

    return false;
}

bool npc::consume_food( consume_filter filter )
{
    float best_weight = 0.0f;
    item_location best_food;
    bool consumed = false;
    int want_hunger = std::max( 0, get_hunger() );
    // When calorically starving but not short-term hungry (just ate but still
    // underweight), force a minimum hunger signal so rate_food scores food > 0.
    if( want_hunger == 0 && ccb::domains::character::has_calorie_deficit( *this ) ) {
        want_hunger = 100;
    }
    // food_only: ignore thirst. drink_only: ignore hunger.
    if( filter == consume_filter::food_only ) {
        want_hunger = std::max( want_hunger, 100 );
    } else if( filter == consume_filter::drink_only ) {
        want_hunger = 0;
    }
    int want_quench = ( filter == consume_filter::food_only ) ? 0 : std::max( 0, get_thirst() );

    std::vector<item_location> inv_food = ccb::domains::character::cache_get_items_with( *this,
                                          "is_food", &item::is_food );
    // Eating consumes the item it names, so per-item predicate is the right one
    inv_food.erase( std::remove_if( inv_food.begin(), inv_food.end(),
    [this]( const item_location & loc ) {
        return !loc || !craft_reservation::usable_by_automation( world(), *loc );
    } ), inv_food.end() );

    if( inv_food.empty() ) {
        if( !ccb::domains::character::needs_food( *this ) ) {
            // When NO_NPC_FOOD is active and NPC has no food, silently reset hunger/thirst
            set_hunger( 0 );
            set_thirst( 0 );
        }
    } else {
        for( const item_location &food_item : inv_food ) {
            // food_only: skip items with no nutritional value (pure drinks).
            // drink_only: skip items with no hydration value (pure food).
            const auto &com = food_item->get_comestible();
            if( filter == consume_filter::food_only ) {
                if( !com || com->get_default_nutr() <= 0 ) {
                    continue;
                }
            } else if( filter == consume_filter::drink_only ) {
                if( !com || com->quench <= 0 ) {
                    continue;
                }
            }
            float cur_weight = ccb::internal::npc_split::rate_food( *this, *food_item, want_hunger,
                               want_quench );
            // Note: will_eat is expensive, avoid calling it if possible
            if( cur_weight > best_weight &&
                ccb::domains::character::will_eat( *this,  *food_item ).success() ) {
                best_weight = cur_weight;
                best_food = food_item;
            }
        }

        // consume doesn't return a meaningful answer, we need to compare moves
        if( best_food ) {
            const time_duration &consume_time = ccb::domains::character::get_consume_time( *this,  *best_food );
            if( best_food->get_comestible()->quench > 0 && want_quench > want_hunger ) {
                autonomous_announce( "drink", _( "I need a drink before we continue." ) );
            } else {
                autonomous_announce( "eat", _( "I'll eat something before we continue." ) );
            }
            consumed = ccb::domains::character::consume( *this,  best_food ) != trinary::NONE;
            if( consumed ) {
                // TODO: Message that "X begins eating Y?" Right now it appears to the player
                //       that "Urist eats a carp roast" and then stands still doing nothing
                //       for a while.
                mod_moves( -to_moves<int>( consume_time ) );
            } else {
                debugmsg( "%s failed to consume %s", get_name(), best_food->tname() );
            }
        }

    }

    return consumed;
}

// Maybe TODO: Move to Character method and use map methods
static bodypart_id bp_affected( npc &who, const efftype_id &effect_type )
{
    bodypart_id ret;
    int highest_intensity = INT_MIN;
    for( const bodypart_id &bp : who.get_all_body_parts() ) {
        const effect &eff = who.get_effect( effect_type, bp );
        if( !eff.is_null() && eff.get_intensity() > highest_intensity ) {
            ret = bp;
            highest_intensity = eff.get_intensity();
        }
    }

    return ret;
}

std::string npc::distance_string( int range ) const
{
    if( range < 6 ) {
        return chat_snippets().snip_danger_close_distance.translated();
    } else if( range < 11 ) {
        return chat_snippets().snip_close_distance.translated();
    } else if( range < 26 ) {
        return chat_snippets().snip_medium_distance.translated();
    } else {
        return chat_snippets().snip_far_distance.translated();
    }
}

void npc::warn_about( const std::string &type, const time_duration &d, const std::string &name,
                      int range, const tripoint_bub_ms &danger_pos )
{
    std::string snip;
    sounds::sound_t spriority = sounds::sound_t::alert;
    if( type == "monster" ) {
        snip = is_enemy() ? chat_snippets().snip_monster_warning_h.translated()
               : chat_snippets().snip_monster_warning.translated();
    } else if( type == "explosion" ) {
        snip = is_enemy() ? chat_snippets().snip_fire_in_the_hole_h.translated()
               : chat_snippets().snip_fire_in_the_hole.translated();
    } else if( type == "general_danger" ) {
        snip = is_enemy() ? chat_snippets().snip_general_danger_h.translated()
               : chat_snippets().snip_general_danger.translated();
        spriority = sounds::sound_t::speech;
    } else if( type == "relax" ) {
        snip = is_enemy() ? chat_snippets().snip_its_safe_h.translated()
               : chat_snippets().snip_its_safe.translated();
        spriority = sounds::sound_t::speech;
    } else if( type == "kill_npc" ) {
        snip = is_enemy() ? chat_snippets().snip_kill_npc_h.translated()
               : chat_snippets().snip_kill_npc.translated();
    } else if( type == "kill_player" ) {
        snip = is_enemy() ? chat_snippets().snip_kill_player_h.translated() : "";
    } else if( type == "run_away" ) {
        snip = chat_snippets().snip_run_away.translated();
    } else if( type == "cant_flee" ) {
        snip = chat_snippets().snip_cant_flee.translated();
    } else if( type == "fire_bad" ) {
        snip = chat_snippets().snip_fire_bad.translated();
    } else if( type == "speech_noise" && !has_trait( trait_IGNORE_SOUND ) ) {
        snip = chat_snippets().snip_speech_warning.translated();
        spriority = sounds::sound_t::speech;
    } else if( type == "combat_noise" && !has_trait( trait_IGNORE_SOUND ) ) {
        snip = chat_snippets().snip_combat_noise_warning.translated();
        spriority = sounds::sound_t::speech;
    } else if( type == "movement_noise" && !has_trait( trait_IGNORE_SOUND ) ) {
        snip = chat_snippets().snip_movement_noise_warning.translated();
        spriority = sounds::sound_t::speech;
    } else if( type == "heal_self" ) {
        snip = chat_snippets().snip_heal_self.translated();
        spriority = sounds::sound_t::speech;
    } else {
        return;
    }
    const std::string warning_name = "warning_" + type + name;
    if( name.empty() ) {
        complain_about( warning_name, d, snip, is_enemy(), spriority );
    } else {
        const std::string range_str = range < 1 ? "<punc>" :
                                      string_format( _( " %s, %s" ),
                                              direction_name( direction_from( pos_bub(), danger_pos ) ),
                                              distance_string( range ) );
        const std::string speech = string_format( _( "%s %s%s" ), snip, _( name ), range_str );
        complain_about( warning_name, d, speech, is_enemy(), spriority );
    }
}

bool npc::complain_about( const std::string &issue, const time_duration &dur,
                          const std::string &speech, const bool force, const sounds::sound_t priority )
{
    // Don't have a default constructor for time_point, so accessing it in the
    // complaints map is a bit difficult, those lambdas should cover it.
    const time_point now = calendar::now( world() );
    const auto complain_since = [this, now]( const std::string & key, const time_duration & d ) {
        const auto iter = complaints.find( key );
        return iter == complaints.end() || iter->second < now - d;
    };
    const auto set_complain_since = [this, now]( const std::string & key ) {
        const auto iter = complaints.find( key );
        if( iter == complaints.end() ) {
            complaints.emplace( key, now );
        } else {
            iter->second = now;
        }
    };

    // Don't wake player up with non-serious complaints
    // Stop complaining while asleep
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    const Character &player_character = rt->player();
    const bool do_complain = force || ( rules.has_flag( ally_rule::allow_complain ) &&
                                        !player_character.in_sleep_state() && !in_sleep_state() );

    if( complain_since( issue, dur ) && do_complain ) {
        say( speech, priority );
        set_complain_since( issue );
        return true;
    }
    return false;
}

bool npc::complain()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();

    static const std::string infected_string = "infected";
    static const std::string sleepiness_string = "sleepiness";
    static const std::string bite_string = "bite";
    static const std::string bleed_string = "bleed";
    static const std::string hypovolemia_string = "hypovolemia";
    static const std::string radiation_string = "radiation";
    static const std::string hunger_string = "hunger";
    static const std::string thirst_string = "thirst";

    if( !is_player_ally() ) {
        return false;
    }
    viewer &player_view = *rt->player_view();
    if( !player_view.sees( here, *this ) ) {
        return false;
    }
    Character &player_character = rt->player();

    // When infected, complain every (4-intensity) hours
    // At intensity 3, ignore player wanting us to shut up
    if( has_effect( effect_infected ) ) {
        const bodypart_id &bp =  bp_affected( *this, effect_infected );
        const effect &eff = get_effect( effect_infected, bp );
        int intensity = eff.get_intensity();
        std::string talktag = chat_snippets().snip_wound_infected.translated();
        parse_tags( talktag, player_character, *this );
        const std::string speech = string_format( talktag, body_part_name( bp ) );
        if( complain_about( infected_string, time_duration::from_hours( 4 - intensity ), speech,
                            intensity >= 3 ) ) {
            // Only one complaint per turn
            return true;
        }
    }

    // When bitten, complain every hour, but respect restrictions
    if( has_effect( effect_bite ) ) {
        const bodypart_id &bp =  bp_affected( *this, effect_bite );
        std::string talktag = chat_snippets().snip_wound_bite.translated();
        parse_tags( talktag, player_character, *this );
        const std::string speech = string_format( talktag, body_part_name( bp ) );
        if( complain_about( bite_string, 1_hours, speech ) ) {
            return true;
        }
    }

    // When tired, complain every 30 minutes
    // If massively tired, ignore restrictions
    if( get_sleepiness() > sleepiness_levels::TIRED &&
        complain_about( sleepiness_string, 30_minutes, chat_snippets().snip_yawn.translated(),
                        get_sleepiness() > sleepiness_levels::MASSIVE_SLEEPINESS - 100 ) )  {
        return true;
    }

    // Radiation every 10 minutes
    if( get_rad() > 90 ) {
        activate_bionic_by_id( bio_radscrubber );
        std::string speech = chat_snippets().snip_radiation_sickness.translated();
        if( complain_about( radiation_string, 10_minutes, speech, get_rad() > 150 ) ) {
            return true;
        }
    } else if( !get_rad() ) {
        deactivate_bionic_by_id( bio_radscrubber );
    }

    // Hunger and thirst complaints only fire when NPC has food needs
    if( ccb::domains::character::needs_food( *this ) ) {
        // Hunger every 3-6 hours
        // Complaint frequency scales with hunger level
        if( get_hunger() > NPC_HUNGER_COMPLAIN &&
            complain_about( hunger_string,
                            std::max( 3_hours, time_duration::from_minutes( 60 * 8 - get_hunger() ) ),
                            chat_snippets().snip_hungry.translated() ) ) {
            return true;
        }

        // Thirst every 2 hours
        if( get_thirst() > NPC_THIRST_COMPLAIN &&
            complain_about( thirst_string, 2_hours, chat_snippets().snip_thirsty.translated() ) ) {
            return true;
        }
    }

    //Bleeding every 5 minutes
    if( has_effect( effect_bleed ) ) {
        const bodypart_id &bp =  bp_affected( *this, effect_bleed );
        std::string speech;
        time_duration often;
        if( get_effect( effect_bleed, bp ).get_intensity() < 10 ) {
            std::string talktag = chat_snippets().snip_bleeding.translated();
            parse_tags( talktag, player_character, *this );
            speech = string_format( talktag, body_part_name( bp ) );
            often = 5_minutes;
        } else {
            std::string talktag = chat_snippets().snip_bleeding_badly.translated();
            parse_tags( talktag, player_character, *this );
            speech = string_format( talktag, body_part_name( bp ) );
            often = 1_minutes;
        }
        if( complain_about( bleed_string, often, speech ) ) {
            return true;
        }
    }

    if( has_effect( effect_hypovolemia ) ) {
        std::string speech = chat_snippets().snip_lost_blood.translated();
        if( complain_about( hypovolemia_string, 10_minutes, speech ) ) {
            return true;
        }
    }

    return false;
}

bool npc::wear_warmest_item()
{
    // Find unworn item with highest warmth that we can wear.
    item *best = nullptr;
    int best_warmth = 0;
    has_item_with( [this, &best, &best_warmth]( const item & candidate ) {
        if( !is_worn( candidate ) && ccb::domains::items::get_warmth( candidate ) > best_warmth &&
            can_wear( candidate ).success() ) {
            best = const_cast<item *>( &candidate );
            best_warmth = ccb::domains::items::get_warmth( candidate );
        }
        return false;
    } );
    if( !best ) {
        return false;
    }
    item_location loc = form_loc_recursive( *this, *best );
    const int cost = std::max( 1, loc.obtain_cost( *this ) + ccb::domains::character::item_wear_cost(
                                   *this,  *best ) );
    autonomous_announce( "warmth", _( "I'm cold; I'll put on something warmer." ) );
    if( !wear( loc, false, false ) ) {
        return false;
    }
    mod_moves( -cost );
    return true;
}

bool npc::take_shelter_nearby()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    const auto shelters = find_nearby_shelters();
    for( const scored_shelter &s : shelters ) {
        if( square_dist( pos_bub(), s.pos ) <= 1 ) {
            move_to( s.pos );
            if( pos_bub() == s.pos ) {
                return true;
            }
        } else {
            if( ccb::internal::npc_split::leaves_moving_vehicle( here, pos_bub(), s.pos ) ) {
                continue;
            }
            update_path( s.pos );
            if( path.empty() ) {
                continue;
            }
            const tripoint_bub_ms before = pos_bub();
            move_to_next();
            if( pos_bub() != before ) {
                return true;
            }
        }
    }
    return false;
}

bool npc::adjust_worn()
{
    bool any_broken = false;
    for( const bodypart_id &bp : get_all_body_parts() ) {
        if( is_limb_broken( bp ) ) {
            any_broken = true;
            break;
        }
    }

    if( !any_broken ) {
        return false;
    }

    return inventory_.worn.adjust_worn( *this );
}

bool outfit::adjust_worn( npc &guy )
{
    const auto covers_broken = [&guy]( const item & it, side s ) {
        const body_part_set covered = ccb::domains::items::get_covered_body_parts( it,  s );
        for( const std::pair<const bodypart_str_id, bodypart> &elem : guy.get_body() ) {
            if( elem.second.get_hp_cur() <= 0 && covered.test( elem.first ) ) {
                return true;
            }
        }
        return false;
    };

    for( item &elem : worn ) {
        if( !elem.has_flag( flag_SPLINT ) ) {
            continue;
        }

        if( !covers_broken( elem, ccb::domains::items::get_side( elem ) ) ) {
            const bool needs_change = covers_broken( elem,
                                      opposite_side( ccb::domains::items::get_side( elem ) ) );
            //create an item_location for takeoff() to handle.
            item_location loc_for_takeoff = item_location( guy, &elem );
            // Try to change side (if it makes sense), or take off.
            std::list<item> temp_list;
            if( ( needs_change && ccb::domains::character::change_side( guy,  elem ) ) ||
                takeoff( loc_for_takeoff, &temp_list, guy ) ) {
                return true;
            }
        }
    }
    return false;
}

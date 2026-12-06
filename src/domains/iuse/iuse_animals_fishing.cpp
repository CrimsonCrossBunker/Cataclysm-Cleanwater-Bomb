#include "domains/vehicles/radio_car_control.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/iuse/iuse.h"
#include "domains/vehicles/vehicle_heating.h"

#include "domains/items/item_activation.h"
#include "activities/remote_vehicle_activity.h"
#include "activities/tool_activity_target.h"

#include "domains/systems/clone_ptr.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/flexbuffer_json.h"
#include "activities/hacksaw_activity.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/speech.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/combat/teleport.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iuse/iuse_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_movement_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

namespace
{
map &target_map( const Character *who )
{
    if( who == nullptr || who->world() == nullptr || who->world()->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse animal/fishing call requires character with active world map" );
    }
    return who->world()->current_map();
}
} // namespace
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"

static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_docile( "docile" );
static const mongroup_id GROUP_FISH( "GROUP_FISH" );
static const mtype_id mon_dog_thing( "mon_dog_thing" );
static const skill_id skill_survival( "survival" );
static const trait_id trait_THRESH_LUPINE( "THRESH_LUPINE" );


std::optional<int> iuse::petfood( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr || world->creatures() == nullptr ) {
        throw std::logic_error( "iuse::petfood requires active creature tracker" );
    }

    if( !it->is_comestible() ) {
        p->add_msg_if_player( _( "You doubt someone would want to eat %1$s." ), it->tname() );
        return std::nullopt;
    }

    const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active(
        world, ccb::protocol::ChoiceSpec::target_coord(
            "iuse::petfood_target", string_format( _( "Tame which animal with %s?" ), it->tname() ) ) );
    if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
        return std::nullopt;
    }

    creature_tracker &creatures = *world->creatures();
    const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
        pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );
    monster *const mon = creatures.creature_at<monster>( pnt, true );

    if( mon != nullptr && !mon->type->petfood.food.empty() ) {
        p->mod_moves( -to_moves<int>( 1_seconds ) );

        bool can_feed = false;
        const pet_food_data &petfood = mon->type->petfood;
        const std::set<std::string> &itemfood = it->get_comestible()->petfood;
        for( const std::string &food : petfood.food ) {
            if( itemfood.find( food ) != itemfood.end() ) {
                can_feed = true;
                break;
            }
        }

        if( !can_feed ) {
            p->add_msg_if_player( _( "The %s doesn't want that kind of food." ), mon->get_name() );
            return std::nullopt;
        }

        bool halluc = mon->is_hallucination();

        if( mon->type->id == mon_dog_thing ) {
            if( !halluc ) {
                p->deal_damage( mon, bodypart_id( "hand_r" ), damage_instance( damage_cut,
                                ccb::sim::random::range( ( p != nullptr ? p->world() : nullptr ),  1, 10 ) ) );
            }
            p->add_msg_if_player( m_bad, _( "You want to feed it the dog food, but it bites your fingers!" ) );
            if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  5 ) ) {
                p->add_msg_if_player(
                    _( "Apparently, it's more interested in your flesh than the dog food in your hand!" ) );
                if( halluc ) {
                    item drop_me = ccb::domains::character::reduce_charges( *(p),  it, 1 );
                    ccb::domains::character::i_drop_at( *(p),  drop_me );
                } else {
                    ccb::domains::character::consume_charges( *(p),  *it, 1 );
                }
            }
            return std::nullopt;
        }

        if( halluc && ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  4 ) ) {
            p->add_msg_if_player( _( "You try to feed the %1$s some %2$s, but it vanishes!" ),
                                  mon->type->nname(), it->tname() );
            mon->die( &here, nullptr );
            return std::nullopt;
        }

        p->add_msg_if_player( _( "You feed your %1$s to the %2$s." ), it->tname(), mon->get_name() );

        if( petfood.feed.empty() ) {
            p->add_msg_if_player( m_good, _( "The %1$s is your pet now!" ), mon->get_name() );
        } else {
            p->add_msg_if_player( m_good, petfood.feed, mon->get_name() );
        }

        mon->make_pet( *p );
        if( halluc ) {
            item drop_me = ccb::domains::character::reduce_charges( *(p),  it, 1 );
            ccb::domains::character::i_drop_at( *(p),  drop_me );
        } else {
            ccb::domains::character::consume_charges( *(p),  *it, 1 );
        }
        return std::nullopt;
    }
    p->add_msg_if_player( _( "There is nothing to be fed here." ) );
    return std::nullopt;
}

static bool good_fishing_spot( const tripoint_bub_ms &pos, Character *p )
{
    map &here = target_map( p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr || world->overmaps() == nullptr ) {
        throw std::logic_error( "good_fishing_spot requires active overmaps" );
    }
    std::unordered_set<tripoint_bub_ms> fishable_locations =
        ccb::domains::game::get_fishable_locations_bub( *world, MAX_VIEW_DISTANCE, pos );
    std::vector<monster *> fishables =
        ccb::domains::game::get_fishable_monsters( *world, fishable_locations );
    overmapbuffer &omb = *world->overmaps();
    // isolated little body of water with no definite fish population
    const oter_id &cur_omt =
        omb.ter( coords::project_to<coords::omt>( here.get_abs( pos ) ) );
    if( fishables.empty() && !here.has_flag( ter_furn_flag::TFLAG_CURRENT, pos ) &&
        // this is a ridiculous way to find a good fishing spot, but I'm just trying
        // to do oceans right now.  Maybe is_water_body() would be better?
        // if you find this comment still here and it's later than 2025, LOL.
        is_ot_match( "river_", cur_omt, ot_match_type::contains ) &&
        !cur_omt->is_lake() && !cur_omt->is_ocean() &&
        !cur_omt->is_lake_shore() && !cur_omt->is_ocean_shore() ) {
        p->add_msg_if_player( m_info, _( "You doubt you will have much luck catching fish here." ) );
        return false;
    }
    return true;
}

std::optional<int> iuse::fishing_rod( Character *p, item *it, const tripoint_bub_ms & )
{
    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        // Long actions - NPCs don't like those yet.
        return std::nullopt;
    }
    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    map &here = target_map( p );
    std::optional<tripoint_bub_ms> found;
    for( const tripoint_bub_ms &pnt : here.points_in_radius( p->pos_bub(), 1 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_FISHABLE, pnt ) && good_fishing_spot( pnt, p ) ) {
            found = pnt;
            break;
        }
    }
    if( !found ) {
        p->add_msg_if_player( m_info, _( "You can't fish there!" ) );
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You try to cast your line, but something with your %s prevents it from reeling out." ),
                              it->tname() );
        return std::nullopt;
    }

    if( p == nullptr || p->world() == nullptr ) {
        throw std::logic_error( "iuse::fishing_rod requires character with active world" );
    }
    p->add_msg_if_player( _( "You cast your line and wait to hook something…" ) );
    p->assign_activity( fish_activity_actor( item_location( *p, it ),
            ccb::domains::game::get_fishable_locations_abs( *p->world(), MAX_VIEW_DISTANCE, *found ), 5_hours ) );
    return 0;
}

std::optional<int> iuse::fish_trap( Character *p, item *it, const tripoint_bub_ms & )
{
    map &here = target_map( p );
    // Handle deploying fish trap.
    if( it->active ) {
        it->active = false;
        return 0;
    }

    if( ccb::domains::character::cant_do_mounted( *(p) ) ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }

    if( it->ammo_remaining( ) == 0 ) {
        p->add_msg_if_player( _( "Fish aren't foolish enough to go in here without bait." ) );
        return std::nullopt;
    }

    const ccb::protocol::ChoiceAnswer *const pnt_ans = ccb::sim::ChoiceSession::query_active(
        here.world(), ccb::protocol::ChoiceSpec::target_coord(
            "iuse::fish_trap_target", _( "Put fish trap where?" ) ) );
    if( !pnt_ans || pnt_ans->cancelled || !pnt_ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_bub_ms pnt = here.get_bub( tripoint_abs_ms(
        pnt_ans->target_coord->x, pnt_ans->target_coord->y, pnt_ans->target_coord->z ) );

    if( !here.has_flag( ter_furn_flag::TFLAG_FISHABLE, pnt ) ) {
        p->add_msg_if_player( m_info, _( "You can't fish there!" ) );
        return std::nullopt;
    }
    if( !good_fishing_spot( pnt, p ) ) {
        return std::nullopt;
    }

    if( !ccb::domains::items::activation_success( *( it ), ( p != nullptr ? p->world() : nullptr ) ) ) {
        p->add_msg_if_player( m_bad,
                              _( "You fail to place your %s such that the holes in it are blocked!" ),
                              it->tname() );
        return std::nullopt;
    }

    it->active = true;
    ccb::domains::items::set_age( *( it ),  0_turns, calendar::now( here.world() ) );
    here.add_item_or_charges( pnt, *it );
    p->i_rem( it );
    p->add_msg_if_player( m_info,
                          _( "You place the fish trap; in three hours or so, you may catch some fish." ) );

    return 0;

}

std::optional<int> iuse::fish_trap_tick( Character *p, item *it, const tripoint_bub_ms &pos )
{
    ccb::sim::WorldRuntime *const world =
        ( p != nullptr && p->world() != nullptr )
        ? p->world()
        : ( it != nullptr ? const_cast<ccb::sim::WorldRuntime *>( it->runtime_state().world ) : nullptr );
    if( world == nullptr || world->active_map_context() == nullptr ) {
        throw std::logic_error( "iuse::fish_trap_tick requires active world map" );
    }
    map &here = world->current_map();
    // Handle processing fish trap over time.
    if( it->ammo_remaining( ) == 0 ) {
        it->active = false;
        return 0;
    }
    if( ccb::domains::items::age( *( it ), calendar::now( world ) ) > 3_hours ) {
        it->active = false;

        if( !here.has_flag( ter_furn_flag::TFLAG_FISHABLE, pos ) ) {
            return 0;
        }

        Character &player = world->u();

        int success = -50;
        const float surv = player.get_skill_level( skill_survival );
        const int attempts = ccb::sim::random::range( world,
                             it->ammo_remaining( ),
                             it->ammo_remaining( ) * it->ammo_remaining( ) );
        for( int i = 0; i < attempts; i++ ) {
            /** @EFFECT_SURVIVAL randomly increases number of fish caught in fishing trap */
            success += ccb::sim::random::range( world, round( surv ),
                                                round( surv * surv ) );
        }

        int bait_consumed = ccb::sim::random::range( world, 0,
                            it->ammo_remaining( ) + 1 );
        if( bait_consumed > it->ammo_remaining( ) ) {
            bait_consumed = it->ammo_remaining( );
        }

        int fishes = 0;

        if( success < 0 ) {
            fishes = 0;
        } else if( success < 300 ) {
            fishes = 1;
        } else if( success < 1500 ) {
            fishes = 2;
        } else {
            fishes = ccb::sim::random::range( world, 3, 5 );
        }

        if( fishes == 0 ) {
            ccb::domains::items::ammo_consume( *it, it->ammo_remaining(), here, pos, nullptr );
            player.practice( skill_survival, ccb::sim::random::range( world,
                             5, 15 ) );

            return 0;
        }

        //get the fishables around the trap's spot
        std::unordered_set<tripoint_bub_ms> fishable_locations =
            ccb::domains::game::get_fishable_locations_bub( *world, MAX_VIEW_DISTANCE, pos );
        std::vector<monster *> fishables =
            ccb::domains::game::get_fishable_monsters( *world, fishable_locations );
        for( int i = 0; i < fishes; i++ ) {
            player.practice( skill_survival, ccb::sim::random::range( world,
                             3, 10 ) );
            if( !fishables.empty() ) {
                monster *chosen_fish = random_entry( world, fishables );
                // reduce the abstract fish_population marker of that fish
                chosen_fish->fish_population -= 1;
                if( chosen_fish->fish_population <= 0 ) {
                    ccb::domains::game::catch_a_monster( *world, chosen_fish, pos, p, 300_hours ); //catch the fish!
                } else {
                    here.add_item_or_charges( pos, item::make_corpse( chosen_fish->type->id,
                                              calendar::now( world ) + ccb::sim::random::range( world,
                                                      0_turns,
                                                      3_hours ) ) );
                }
            } else {
                //there will always be a chance that the player will get lucky and catch a fish
                //not existing in the fishables vector. (maybe it was in range, but wandered off)
                //lets say it is a 5% chance per fish to catch
                if( ccb::sim::random::chance( ( p != nullptr ? p->world() : nullptr ),  20 ) ) {
                    const std::vector<mtype_id> fish_group = MonsterGroupManager::GetMonstersFromGroup(
                            GROUP_FISH, true );
                    const mtype_id &fish_mon = random_entry_ref( ( p != nullptr ? p->world() : nullptr ),  fish_group );
                    //Yes, we can put fishes in the trap like knives in the boot,
                    //and then get fishes via activation of the item,
                    //but it's not as comfortable as if you just put fishes in the same tile with the trap.
                    //Also: corpses and comestibles do not rot in containers like this, but on the ground they will rot.
                    //we don't know when it was caught so use a random turn
                    here.add_item_or_charges( pos, item::make_corpse( fish_mon,
                                              ccb::domains::items::birthday( *( it ) ) + ccb::sim::random::range( ( p != nullptr ? p->world() :
                                                      nullptr ),  0_turns,
                                                      3_hours ) ) );
                    break; //this can happen only once
                }
            }
        }
        ccb::domains::items::ammo_consume( *it, bait_consumed, here, pos, nullptr );
    }
    return 0;
}

std::optional<int> iuse::dog_whistle( Character *p, item *it, const tripoint_bub_ms & )
{
    const map &here = target_map( p );

    if( !( p->world() != nullptr &&
           p->world()->controls() != nullptr ? p->world()->controls()->controlled(
               *p ) : p->has_native_player_control() ) ) {
        return std::nullopt;
    }
    if( p->cant_do_underwater() ) {
        return std::nullopt;
    }
    p->add_msg_if_player( _( "You blow your dog whistle." ) );

    bool success = ccb::domains::items::activation_success( *( it ),
                   ( p != nullptr ? p->world() : nullptr ) );

    // Can the Character hear the dog whistle?
    auto hearing_check = [p, &here]( const Character & who ) -> bool {
        return !who.is_deaf() && p->sees( here, who ) &&
        who.has_trait( trait_THRESH_LUPINE );
    };

    if( !success ) {
        if( hearing_check( *p ) ) {
            p->add_msg_if_player( m_bad, _( "You fail to hear anything from your %s." ), it->tname() );
        }
        return std::nullopt;
    }

    if( p->world() == nullptr || p->world()->creatures() == nullptr ||
        p->world()->player_view() == nullptr ) {
        throw std::logic_error( "iuse::dog_whistle requires character with active world creatures and view" );
    }
    ccb::sim::WorldRuntime *const world = p->world();
    creature_tracker &creatures = *world->creatures();

    for( const npc &subject : creatures.all_npcs() ) {
        if( !( ccb::sim::random::chance( world, 3 ) &&
               hearing_check( subject ) ) ) {
            continue;
        }

        std::optional<translation> npc_message;

        if( p->attitude_to( subject ) == Creature::Attitude::HOSTILE ) {
            npc_message = SNIPPET.random_from_category( "dogwhistle_message_npc_hostile", world );
        } else {
            npc_message = SNIPPET.random_from_category( "dogwhistle_message_npc_not_hostile", world );
        }

        if( npc_message ) {
            subject.say( npc_message.value().translated() );
        }
    }

    if( hearing_check( *p ) && ccb::sim::random::chance( world, 3 ) ) {
        std::optional<translation> your_message = SNIPPET.random_from_category( "dogwhistle_message_you",
                world );
        if( your_message ) {
            p->add_msg_if_player( m_info, your_message.value().translated() );
        }
    }

    const viewer &player_view = *world->player_view();
    for( monster &critter : creatures.all_monsters() ) {
        if( critter.friendly != 0 && critter.has_flag( mon_flag_DOGFOOD ) ) {
            bool u_see = player_view.sees( here, critter );
            if( critter.has_effect( effect_docile ) ) {
                if( u_see ) {
                    p->add_msg_if_player( _( "Your %s looks ready to attack." ), critter.name() );
                }
                critter.remove_effect( effect_docile );
            } else {
                if( u_see ) {
                    p->add_msg_if_player( _( "Your %s goes docile." ), critter.name() );
                }
                critter.add_effect( effect_docile, 1_turns, true );
            }
        }
    }
    return 1;
}

std::optional<int> iuse::seed( Character *p, item *it, const tripoint_bub_ms & )
{
    if( p == nullptr || p->world() == nullptr || p != &p->world()->player() ) {
        return 1; //This eats the seed object.
    }
    const std::string prompt_msg = string_format(
                                       _( "Are you sure you want to eat the %s?  You could plant it in a mound of dirt." ),
                                       colorize( it->tname(), ccb::domains::items::color_in_inventory( *( it ), p ) ) );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
        p->world(), ccb::protocol::ChoiceSpec::confirm( "iuse::seed_eat", prompt_msg ) );
    if( ans && !ans->cancelled && ans->confirmed ) {
        return 1; //This eats the seed object.
    }
    return std::nullopt;
}


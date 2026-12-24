#include "domains/camp/camp_internal.h"
#include "domains/systems/calendar.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/list.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"

static const addiction_id addiction_alcohol( "alcohol" );
static const item_group_id Item_spawn_data_forest( "forest" );
static const itype_id itype_camp_meal_large( "camp_meal_large" );
static const itype_id itype_camp_meal_medium( "camp_meal_medium" );
static const itype_id itype_camp_meal_small( "camp_meal_small" );
static const zone_type_id zone_type_CAMP_FOOD( "CAMP_FOOD" );

using namespace ccb::internal::camp_split;

namespace
{

int feed_worker_portions( basecamp &camp, const std::string &camp_name,
                          const std::vector<std::reference_wrapper<Character>> &workers,
                          nutrients food, bool query_player_flag )
{
    const int num_workers = workers.size();
    food /= num_workers;
    int refused = 0;
    for( const auto &worker_reference : workers ) {
        Character &worker = worker_reference.get();
        if( !camp.allowed_access_by( worker ) ) {
            debugmsg( "Character %s improperly tried to access food stores at camp %s, please report this error.",
                      worker.disp_name(), camp_name );
        }
        item food_item = camp.make_fake_food( food );
        const bool query_player = query_player_flag && worker.world() != nullptr &&
                                  &worker == worker.world()->primary_avatar();
        const ret_val<edible_rating> rating = ccb::domains::character::will_eat( worker, food_item,
                                              query_player );
        bool refund_food = false;
        switch( rating.value() ) {
            case EDIBLE:
                ccb::domains::character::consume( worker, food_item );
                ccb::domains::character::update_stomach( worker, calendar::now( camp.world() ),
                        calendar::now( camp.world() ) );
                break;
            case TOO_FULL:
                worker.add_msg_player_or_npc( m_neutral,
                                              _( "You are too full to eat right now, and put the meal back into storage." ),
                                              _( "<npcname> is too full to eat right now, and puts the meal back into storage." ) );
                refund_food = true;
                break;
            case INEDIBLE:
                debugmsg( "Always-edible food somehow inedible, please report this error." );
                refund_food = true;
                break;
            case INEDIBLE_MUTATION:
                worker.add_msg_if_npc( m_bad,
                                       _( "%s cannot eat the meal due to their mutations." ),
                                       worker.get_name() );
                refund_food = true;
                break;
            case ALLERGY:
                worker.add_msg_if_npc( m_bad,
                                       _( "%s takes one look at the food and declines, explaining they're allergic." ),
                                       worker.get_name() );
                refund_food = true;
                break;
            case ALLERGY_WEAK:
                worker.add_msg_if_npc( m_bad,
                                       _( "%s takes a bite but spits it out.  It seems something in the food disagrees with them." ),
                                       worker.get_name() );
                refund_food = true;
                break;
            case CANNIBALISM:
                worker.add_msg_if_npc( m_bad,
                                       _( "%s thanks you for the meal, but when they see what's in the meal their attitude suddenly changes!" ),
                                       worker.get_name() );
                worker.on_camp_mutiny();
                break;
            case PARASITES:
            case ROTTEN:
            case NAUSEA:
            case NO_TOOL:
                debugmsg( "Unexpected food condition encountered in camp larder" );
                break;
        }
        if( refund_food ) {
            ++refused;
        }
    }
    return refused;
}

nutrients consume_left_behind( nutrients &consumer, const nutrients &source )
{
    nutrients left;
    consumer -= source;
    left = -consumer;
    left.ensure_positive();
    consumer.ensure_positive();
    return left;
}

} // namespace

std::string basecamp::craft_description( const recipe_id &itm )
{
    const recipe &making = itm.obj();

    std::vector<std::string> component_print_buffer;
    int pane = EVEN_MINIMUM_TERM_WIDTH;
    const requirement_data &req = making.simple_requirements();
    auto tools = req.get_folded_tools_list( nullptr, pane, c_white, _inv, 1 );
    auto comps = req.get_folded_components_list( nullptr, pane, c_white, _inv,
                 making.get_component_filter(), 1 );

    component_print_buffer.insert( component_print_buffer.end(), tools.begin(), tools.end() );
    component_print_buffer.insert( component_print_buffer.end(), comps.begin(), comps.end() );

    std::string comp;
    for( auto &elem : component_print_buffer ) {
        str_append( comp, elem, "\n" );
    }
    cata_assert( world() != nullptr );
    Character &who = world()->player();
    const crafting_cost_context camp_ctx = crafting_cost_context::for_recipe( who, making );
    comp = string_format( _( "Skill used: %s\nDifficulty: %d\n%s\nTime: %s\nCalories per craft: %s\n" ),
                          making.skill_used.obj().name(), making.difficulty, comp,
                          to_string( world(), base_camps::to_workdays( making.batch_duration(
                                         who, camp_ctx ) ) ),
                          time_to_food( base_camps::to_workdays( making.batch_duration(
                                            who, camp_ctx ) ),
                                        itm.obj().exertion_level() ) );
    return comp;
}

int basecamp::recruit_evaluation( int &sbase, int &sexpansions, int &sfaction, int &sbonus ) const
{
    auto e = expansions.find( base_camps::base_dir );
    if( e == expansions.end() ) {
        sbase = 0;
        sexpansions = 0;
        sfaction = 0;
        sbonus = 0;
        return 0;
    }
    sbase = e->second.cur_level * 5;
    sexpansions = expansions.size() * 2;

    //How could we ever starve?
    //More than 5 farms at recruiting base
    int farm = 0;
    for( const point_rel_omt &dir : directions ) {
        if( has_provides( "farming", dir ) ) {
            farm++;
        }
    }
    sfaction = std::min( fac()->food_supply().kcal() / 10000, 10 );
    sfaction += std::min( camp_discipline() / 10, 5 );
    sfaction += std::min( camp_morale() / 10, 5 );

    //Secret or Hidden Bonus
    //Please avoid openly discussing so that there is some mystery to the system
    sbonus = 0;
    if( farm >= 5 ) {
        sbonus += 10;
    }
    //More machine than man
    //Bionics count > 10, respect > 75
    if( world() != nullptr && world()->primary_character() != nullptr ) {
        Character &player_character = world()->player();
        if( ccb::domains::character::get_bionics( player_character ).size() > 10 &&
            camp_discipline() > 75 ) {
            sbonus += 10;
        }
        //Survival of the fittest
        if( ccb::domains::character::get_kill_statistics( player_character ).npc_kill_count() > 10 ) {
            sbonus += 10;
        }
    }
    return sbase + sexpansions + sfaction + sbonus;
}
int basecamp::recruit_evaluation() const
{
    int sbase;
    int sexpansions;
    int sfaction;
    int sbonus;
    return recruit_evaluation( sbase, sexpansions, sfaction, sbonus );
}

std::string basecamp::recruit_description( int npc_count ) const
{
    int sbase;
    int sexpansions;
    int sfaction;
    int sbonus;
    int total = recruit_evaluation( sbase, sexpansions, sfaction, sbonus );
    std::string desc = string_format( _( "Notes:\n"
                                         "Recruiting additional followers is very dangerous and "
                                         "expensive.  The outcome is heavily dependent on the "
                                         "skill of the companion you send and the appeal of "
                                         "your base.\n\n"
                                         "Skill used: social\n"
                                         "Difficulty: 2\n"
                                         "Base Score:                   +%3d%%\n"
                                         "> Expansion Bonus:            +%3d%%\n"
                                         "> Faction Bonus:              +%3d%%\n"
                                         "> Special Bonus:              +%3d%%\n\n"
                                         "Total: Skill                  +%3d%%\n\n"
                                         "Risk: High\n"
                                         "Time: 4 Days\n"
                                         "Positions: %d/1\n" ), sbase, sexpansions, sfaction,
                                      sbonus, total, npc_count );
    return desc;
}

std::vector<std::string> basecamp::gathering_description() const
{
    item_group_id itemlist = Item_spawn_data_forest;
    std::vector<std::string> output;

    // Functions like the debug item group tester but only rolls 6 times so the player
    // doesn't have perfect knowledge
    std::map<std::string, int> itemnames;
    for( size_t a = 0; a < 6; a++ ) {
        const std::vector<item> items = item_group::items_from( itemlist, calendar::now( world() ) );
        for( const item &it : items ) {
            itemnames[it.display_name()]++;
        }
    }
    // Invert the map to get sorting!
    std::multimap<int, std::string> itemnames2;
    for( const auto &e : itemnames ) {
        itemnames2.insert( std::pair<int, std::string>( e.second, e.first ) );
    }
    for( const auto &e : itemnames2 ) {
        output.emplace_back( e.second );
    }
    return output;
}



int basecamp::camp_food_supply_days( float exertion_level ) const
{
    return fac()->food_supply().kcal() / time_to_food( 24_hours, exertion_level );
}

nutrients basecamp::camp_food_supply( nutrients change, std::map<time_point, nutrients> *withdrawn )
{
    if( !fac()->consumes_food ) {
        return -change;
    }
    if( change.calories >= 0 ) {
        debugmsg( "camp_food_supply cannot add to stockpile" );
        return change;
    }
    if( change.vitamins().empty() && fac()->food_supply().calories > 0 ) {
        // We've been passed a raw kcal value, we should also consume a proportional amount of vitamins
        // Kcals are used as a proxy to consume vitamins.
        // e.g. if you have a larder with 10k kcal, 100 vitamin A, 200 vitamin B then consuming 1000 kcal will
        // consume 10 vitamin A and *20* vitamin B. In other words, we assume the vitamins are uniformly distributed with the kcals
        // This isn't a perfect assumption but it's a necessary one to abstract away the food items themselves
        double percent_consumed = std::abs( static_cast<double>( change.calories ) ) /
                                  fac()->food_supply().calories;
        change = -fac()->food_supply();
        change *= percent_consumed;
    }

    // change is negative, so flip the sign
    nutrients left = fac()->consume_food_supply( -change, withdrawn );
    if( left.calories > 0 ) {
        //Whoops, we don't have enough food. Empty the larder! No crumb shall go un-eaten!
        faction *yours = ( world() != nullptr && world()->primary_character() != nullptr ) ?
                         world()->player().get_faction() : nullptr;
        if( yours != nullptr && fac()->id == yours->id ) {
            // scaling penalty with faction based on how overrun the larder is
            yours->likes_u -= left.kcal() / 1250;
            yours->respects_u -= left.kcal() / 625;
            yours->trusts_u -= left.kcal() / 625;
        }
    }
    // food consumed
    return ( -change ) - left;
}

nutrients basecamp::camp_food_supply( int change, std::map<time_point, nutrients> *withdrawn )
{
    nutrients added;
    // Kcal to calories
    added.calories = ( change * 1000 );
    return camp_food_supply( added, withdrawn );
}

nutrients basecamp::camp_food_supply( const time_duration &total_time, float exertion_level,
                                      const time_duration &travel_time )
{
    return camp_food_supply( -time_to_food( total_time, exertion_level, travel_time ) );
}

void basecamp::feed_workers( const std::vector<std::reference_wrapper <Character>> &workers,
                             int kcal, bool is_player_meal )
{
    const int num_workers = workers.size();
    if( num_workers == 0 ) {
        debugmsg( "feed_workers called without any workers to feed!" );
        return;
    }
    if( kcal <= 0 ) {
        return;
    }
    std::map<time_point, nutrients> withdrawn;
    nutrients food = camp_food_supply( -kcal, &withdrawn );
    if( !is_player_meal &&
        options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "NO_NPC_FOOD" ) ) {
        return;
    }
    if( food.calories == 0 && food.vitamins().empty() ) {
        return;
    }

    const int refused = feed_worker_portions( *this, name, workers, std::move( food ), true );
    if( refused > 0 && !withdrawn.empty() ) {
        if( refused < num_workers ) {
            const double fraction = static_cast<double>( refused ) / num_workers;
            for( auto &entry : withdrawn ) {
                entry.second *= fraction;
            }
        }
        fac()->add_to_food_supply( withdrawn );
    }
}

void basecamp::feed_workers( Character &worker, int kcal, bool is_player_meal )
{
    std::vector<std::reference_wrapper <Character>> work_party;
    work_party.emplace_back( worker );
    feed_workers( work_party, kcal, is_player_meal );
}

void basecamp::feed_workers( const std::vector<std::reference_wrapper <Character>> &workers,
                             nutrients food, bool is_player_meal )
{
    const int num_workers = workers.size();
    if( num_workers == 0 ) {
        debugmsg( "feed_workers called without any workers to feed!" );
        return;
    }
    if( !is_player_meal &&
        options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "NO_NPC_FOOD" ) ) {
        return;
    }
    const nutrients split_food = food / num_workers;
    const int refused = feed_worker_portions( *this, name, workers, food, true );
    if( refused > 0 && fac()->consumes_food ) {
        for( int i = 0; i < refused; ++i ) {
            fac()->add_to_food_supply( { { calendar::turn_zero, split_food } } );
        }
    }
}

void basecamp::feed_workers( Character &worker, nutrients food, bool is_player_meal )
{
    std::vector<std::reference_wrapper <Character>> work_party;
    work_party.emplace_back( worker );
    feed_workers( work_party, std::move( food ), is_player_meal );
}

int basecamp::time_to_food( time_duration total_time, float work_exertion_level,
                            time_duration travel_time ) const
{
    // logic here reverses base_camps::to_workdays
    const int days = to_days<int>( total_time );
    const time_duration work_and_travel_time = days * work_day_hours * 1_hours + total_time - days *
            24_hours;
    const time_duration work_time = work_and_travel_time - travel_time;

    float effective_hours = work_time * work_exertion_level / 1_hours +
                            travel_time * MODERATE_EXERCISE / 1_hours +
                            days * work_day_rest_hours * NO_EXERCISE +
                            days * work_day_idle_hours * SLEEP_EXERCISE ;
    return base_metabolic_rate * effective_hours / 24;
}

item basecamp::make_fake_food( const nutrients &to_use ) const
{
    //TODO: If we're dynamically deciding its nutrition why not weight + volume and them just append the name like this?
    item food_item = to_use.kcal() > 3000 ?
                     item( itype_camp_meal_large ) : to_use.kcal() > 1000 ?
                     item( itype_camp_meal_medium ) : item( itype_camp_meal_small );
    // Set the default nutritional of the item.
    // This doesn't persist through save/load, but that's ok, we will be eating it immediately.
    food_item.get_comestible()->set_default_nutrition( to_use );
    return food_item;
}

static time_point rot_time( const item &it, item *const container,
                            const float base_spoil_multiplier, const time_point &now )
{
    if( !ccb::domains::items::goes_bad( it ) ) {
        return calendar::turn_zero;
    }
    float spoil_mod = base_spoil_multiplier;
    if( container ) {
        if( item_pocket *const pocket = ccb::domains::items::contained_where( *( container ),  it ) ) {
            spoil_mod *= pocket->spoil_multiplier();
        }
    }
    // Container seals and prevents any spoilage.
    if( spoil_mod == 0 ) {
        return calendar::turn_zero;
    }
    // @TODO: this does not handle fridges or things like root cellar, but maybe it shouldn't.
    const time_duration rots_in = ( ccb::domains::items::get_shelf_life( it ) -
                                    ccb::domains::items::get_rot( it ) ) / spoil_mod;

    // truncate to nearest day (gross)
    return ( ( now + rots_in ) / 1_days ) * 1_days;
}

static std::optional<nutrients> nutrients_if_distributable( const item &it,
        bool distribute_vitamins )
{
    if( !it.is_comestible() ) {
        return std::nullopt;
    }
    // Always reject in-progress craft item
    if( it.is_craft() ) {
        return std::nullopt;
    }
    // Stuff like butchery refuse and other disgusting stuff
    if( ccb::domains::items::get_comestible_fun( it ) < -6 ) {
        return std::nullopt;
    }
    if( it.has_flag( flag_INEDIBLE ) ) {
        return std::nullopt;
    }
    if( ccb::domains::items::rotten( it ) ) {
        return std::nullopt;
    }
    // Alcohol is specifically excluded until it can be turned into a vitamin/tracked by the larder
    if( it.get_comestible()->addictions.count( addiction_alcohol ) ) {
        return std::nullopt;
    }

    // Can distribute COMESTIBLE type items with 0kcal, if they have vitamins and player selected option to do so
    nutrients from_it = default_character_compute_effective_nutrients( it ) * it.count();
    if( from_it.kcal() < 0 && ( !distribute_vitamins  || from_it.vitamins().empty() ) ) {
        return std::nullopt;
    }

    return from_it;
}

// just a helper for this common emplace or add to map operation
static void add_consumed_nutrients( std::map<time_point, nutrients> &into, time_point time,
                                    const nutrients &nutr )
{
    auto ret = into.emplace( time, nutr );
    if( !ret.second ) {
        ret.first->second += nutr;
    }
}

// returns success if the item should be removed
// Checks the contents of the item for nutrients, and removes ones with nutrients
// nutrients gained from this item and it's contents are the value of the ret_val
static ret_val<std::map<time_point, nutrients>> nutrients_from( item &it, item *const container,
        bool distribute_vitamins, const time_point &now, const float base_spoil_multiplier = 1.0f )
{
    // nutrients consumed and when they will rot
    std::map<time_point, nutrients> consumed;
    if( ccb::domains::items::is_food_container( it ) ) {
        std::vector<item *> to_remove;
        it.visit_items( [&]( item * content, item * const container ) {
            std::optional<nutrients> from_item = nutrients_if_distributable( *content, distribute_vitamins );
            if( from_item.has_value() ) {
                // we perform a magic act here and remove the item that's preserving it while keeping it preserved
                to_remove.push_back( content );
                const time_point rot = rot_time( *content, container, base_spoil_multiplier, now );
                add_consumed_nutrients( consumed, rot, *from_item );
                return VisitResponse::SKIP;
            }
            return VisitResponse::NEXT;
        } );
        // no contents that are valid food
        if( to_remove.empty() ) {
            return ret_val<std::map<time_point, nutrients>>::make_failure( consumed );
        }
        for( item *const food : to_remove ) {
            it.remove_item( *food );
        }
        it.on_contents_changed();
        return ret_val<std::map<time_point, nutrients>>::make_failure( consumed );
    }
    std::optional<nutrients> from_this = nutrients_if_distributable( it, distribute_vitamins );
    if( !from_this.has_value() ) {
        return ret_val<std::map<time_point, nutrients>>::make_failure( consumed );
    }
    add_consumed_nutrients( consumed, rot_time( it, container, base_spoil_multiplier, now ),
                            *from_this );
    return ret_val<std::map<time_point, nutrients>>::make_success( consumed );
}

// mission support
bool basecamp::distribute_food( bool player_command )
{
    if( !validate_sort_points() ) {
        const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( world() );
        if( cs != nullptr && cs->has_pending_choice() ) {
            return false;
        }
        if( player_command ) {
            ccb::sim::messages::push( world(), m_info, "%s",
                                      _( "You do not have a camp food zone.  Aborting…" ) );
        } else {
            debugmsg( "NPC-initiated food distribution at %s failed due to lacking zones", name );
        }
        return false;
    }

    bool distribute_vitamins = false; // NPCs only ever distribute food
    if( player_command ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::distribute_food",
                        _( "Do you also wish to distribute comestibles without any calorie value (i.e. multivitamins, mutagens)?" ),
                        true ) );
        if( ans == nullptr || ans->cancelled ) {
            return false;
        }
        distribute_vitamins = ans->confirmed;
    }

    cata_assert( world() != nullptr && world()->zones() != nullptr );
    map &here = world()->current_map();
    zone_manager &mgr = *world()->zones();
    const time_point now = calendar::now( world() );
    if( ccb::domains::maps::check_vehicle_zones( here,  here.get_abs_sub().z() ) ) {
        mgr.cache_vzones();
    }
    const tripoint_abs_ms &abspos = get_dumping_spot();
    const std::unordered_set<tripoint_abs_ms> &z_food =
        mgr.get_near( zone_type_CAMP_FOOD, abspos, MAX_VIEW_DISTANCE, nullptr, get_owner() );

    // @FIXME: items under a vehicle cargo part will get taken even if there's no non-vehicle zone there
    // @FIXME: items in a vehicle cargo part will get taken even if the zone is on the ground underneath
    std::map<time_point, nutrients> all_nutrients;
    int num_skipped = 0;
    for( const tripoint_abs_ms &p_food_stock_abs : z_food ) {
        const tripoint_bub_ms p_food_stock = here.get_bub( p_food_stock_abs );
        map_stack items = here.i_at( p_food_stock );
        for( auto iter = items.begin(); iter != items.end(); ) {
            ret_val<std::map<time_point, nutrients>> ret = nutrients_from( *iter, nullptr,
                                                  distribute_vitamins, now );
            if( ret.success() ) {
                iter = items.erase( iter );
            } else {
                num_skipped++;
                ++iter;
            }
            for( const std::pair<const time_point, nutrients> &entry : ret.value() ) {
                add_consumed_nutrients( all_nutrients, entry.first, entry.second );
            }
        }
        if( const std::optional<vpart_reference> ovp = here.veh_at( p_food_stock ).cargo() ) {
            vehicle_stack items = ovp->items();
            const float cargo_spoil = ovp->info().cargo_spoil_multiplier / 100.0f;
            for( auto iter = items.begin(); iter != items.end(); ) {
                ret_val<std::map<time_point, nutrients>> ret = nutrients_from( *iter, nullptr,
                                                      distribute_vitamins, now, cargo_spoil );
                if( ret.success() ) {
                    iter = items.erase( iter );
                } else {
                    num_skipped++;
                    ++iter;
                }
                for( const std::pair<const time_point, nutrients> &entry : ret.value() ) {
                    add_consumed_nutrients( all_nutrients, entry.first, entry.second );
                }
            }
        }
    }

    if( all_nutrients.empty() ) {
        if( player_command ) {
            std::string fail_msg = _( "No suitable items are located at the drop points…" );
            fail_msg += "\n\n";
            fail_msg += string_format(
                            _( "%d items were skipped for being unsuitable (not food, or too disgusting to eat, or already rotten, etc.  )" ),
                            num_skipped );
            ccb::sim::messages::push( world(), m_info, "%s", fail_msg );
        }
        return false;
    }

    nutrients nutrients_to_add = fac()->add_to_food_supply( all_nutrients );

    if( player_command ) {
        ccb::sim::messages::push( world(), m_info, "%s",
                                  nutrients_to_add.kcal() > 0
                                  ? string_format(
                                      _( "You distribute %d kcal worth of food to your companions." ),
                                      nutrients_to_add.kcal() )
                                  : _( "You distribute vitamins and medicine to your companions." ) );
    }

    return true;
}

void faction_template::add_kcal( int kcal, time_point expires )
{
    prune_food_supply();
    for( auto it = _food_supply.begin(); it != _food_supply.end(); ++it ) {
        if( it->first < expires ) {
            continue;
        }
        if( expires == it->first ) {
            it->second.calories += kcal * 1000;
        }
        if( it->first > expires ) {
            std::pair<time_point, nutrients> add;
            add.first = expires;
            add.second.calories = kcal;
            _food_supply.insert( it, add );
        }
        break;
    }
}

nutrients faction_template::food_supply() const
{
    nutrients ret;
    const time_point now = calendar::now( world() );
    for( const std::pair<time_point, nutrients> &entry : _food_supply ) {
        // Ignore expired entries. We don't prune them because this function is const
        if( entry.first != calendar::turn_zero && entry.first < now ) {
            continue;
        }
        ret += entry.second;
    }
    return ret;
}

nutrients faction_template::add_to_food_supply( const std::map<time_point, nutrients> &added )
{
    prune_food_supply();
    // ensure there is at least one entry (the one for food that is not perishable)
    if( _food_supply.empty() ) {
        _food_supply.emplace( _food_supply.begin(), calendar::turn_zero, nutrients() );
    }
    // track vitamins/calories added
    nutrients accumulator;
    // iteration over a map is lowest key -> highest key, the same direction of the list
    auto list_iter = _food_supply.begin();
    for( const std::pair<const time_point, nutrients> &entry : added ) {
        while( list_iter != _food_supply.end() && list_iter->first < entry.first ) {
            ++list_iter;
        }
        if( list_iter != _food_supply.end() && list_iter->first == entry.first ) {
            list_iter->second += entry.second;
            ++list_iter;
        } else {
            _food_supply.emplace( list_iter, entry.first, entry.second );
        }
        accumulator += entry.second;
    }
    return accumulator;
}

nutrients faction_template::consume_food_supply( const nutrients &consumed,
        std::map<time_point, nutrients> *withdrawn )
{
    prune_food_supply();
    if( _food_supply.empty() ) {
        return consumed;
    }
    nutrients to_supply = consumed;
    const auto consume_batch = [&]( std::pair<time_point, nutrients> &batch ) {
        nutrients remaining = consume_left_behind( to_supply, batch.second );
        if( withdrawn ) {
            nutrients taken = batch.second - remaining;
            taken.ensure_positive();
            if( taken.calories > 0 || !taken.vitamins().empty() ) {
                ( *withdrawn )[batch.first] += taken;
            }
        }
        batch.second = std::move( remaining );
    };

    auto it = _food_supply.begin();
    const bool has_nonperishable = it->first == calendar::turn_zero;
    if( has_nonperishable ) {
        ++it;
        if( it == _food_supply.end() ) {
            consume_batch( _food_supply.front() );
            return to_supply;
        }
    }
    for( ; it != _food_supply.end(); ) {
        consume_batch( *it );
        // remove consumed entries
        if( it->second.calories == 0 && it->second.vitamins().empty() ) {
            it = _food_supply.erase( it );
        } else {
            ++it;
        }
        if( to_supply.calories == 0 && to_supply.vitamins().empty() ) {
            break;
        }
    }
    // Fall back to non-perishable food only after drawing from dated stock.
    if( has_nonperishable && to_supply.calories > 0 ) {
        consume_batch( _food_supply.front() );
    }
    return to_supply;
}

void faction_template::empty_food_supply()
{
    _food_supply.clear();
}

void faction_template::prune_food_supply()
{
    const time_point now = calendar::now( world() );
    for( auto it = _food_supply.begin(); it != _food_supply.end(); ) {
        if( it->first != calendar::turn_zero && it->first < now ) {
            it = _food_supply.erase( it );
        } else {
            ++it;
        }
    }
}

cata::list<std::pair<time_point, nutrients>> &faction_template::debug_food_supply()
{
    return _food_supply;
}




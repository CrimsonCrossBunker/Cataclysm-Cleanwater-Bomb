#include "domains/camp/basecamp.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/debug.h"
#include "domains/camp/camp_internal.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/camp/faction_camp.h"
#include "domains/game/sim_world.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_location.h"
#include "domains/items/visitable.h"
#include "domains/systems/localized_comparator.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/character/char_crafting_ops.h"
#include "protocol/command.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/choice_session.h"

namespace
{

std::atomic<std::uint64_t> next_platform_camp_id { 1 };
std::atomic<std::uint64_t> next_platform_task_id { 1 };
std::atomic<std::uint64_t> next_platform_expansion_id { 1 };

std::uint64_t allocate_platform_camp_id()
{
    const std::uint64_t result = next_platform_camp_id.fetch_add(
                                     1, std::memory_order_relaxed );
    if( result == 0 || result == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    return result;
}

void reserve_platform_camp_id( const std::uint64_t id )
{
    if( id == 0 ) {
        return;
    }
    std::uint64_t next = next_platform_camp_id.load( std::memory_order_relaxed );
    while( next <= id && next != std::numeric_limits<std::uint64_t>::max() ) {
        if( next_platform_camp_id.compare_exchange_weak(
                next, id + 1, std::memory_order_relaxed ) ) {
            return;
        }
    }
}


} // namespace

faction *basecamp::fac() const
{
    ccb::sim::WorldRuntime *const wr = world();
    return ( wr != nullptr && wr->factions() != nullptr ) ? wr->factions()->get( owner ) : nullptr;
}


const std::map<point_rel_omt, base_camps::direction_data> base_camps::all_directions = {
    // direction, direction id, tab order, direction abbreviation with bracket, direction tab title
    { base_camps::base_dir, { "[B]", base_camps::TAB_MAIN, to_translation( "base camp: base", "[B]" ), to_translation( "base camp: base", " MAIN " ) } },
    { point_rel_omt::north, { "[N]", base_camps::TAB_N, to_translation( "base camp: north", "[N]" ), to_translation( "base camp: north", "  [N] " ) } },
    { point_rel_omt::north_east, { "[NE]", base_camps::TAB_NE, to_translation( "base camp: northeast", "[NE]" ), to_translation( "base camp: northeast", " [NE] " ) } },
    { point_rel_omt::east, { "[E]", base_camps::TAB_E, to_translation( "base camp: east", "[E]" ), to_translation( "base camp: east", "  [E] " ) } },
    { point_rel_omt::south_east, { "[SE]", base_camps::TAB_SE, to_translation( "base camp: southeast", "[SE]" ), to_translation( "base camp: southeast", " [SE] " ) } },
    { point_rel_omt::south, { "[S]", base_camps::TAB_S, to_translation( "base camp: south", "[S]" ), to_translation( "base camp: south", "  [S] " ) } },
    { point_rel_omt::south_west, { "[SW]", base_camps::TAB_SW, to_translation( "base camp: southwest", "[SW]" ), to_translation( "base camp: southwest", " [SW] " ) } },
    { point_rel_omt::west, { "[W]", base_camps::TAB_W, to_translation( "base camp: west", "[W]" ), to_translation( "base camp: west", "  [W] " ) } },
    { point_rel_omt::north_west, { "[NW]", base_camps::TAB_NW, to_translation( "base camp: northwest", "[NW]" ), to_translation( "base camp: northwest", " [NW] " ) } },
};

point_rel_omt base_camps::direction_from_id( const std::string &id )
{
    for( const auto &dir : all_directions ) {
        if( dir.second.id == id ) {
            return dir.first;
        }
    }
    return base_dir;
}

std::string base_camps::faction_encode_short( const std::string &type )
{
    return prefix + type + "_";
}

std::string base_camps::faction_encode_abs( const expansion_data &e, int number )
{
    return faction_encode_short( e.type ) + std::to_string( number );
}

std::string base_camps::faction_decode( std::string_view full_type )
{
    if( full_type.size() < ( prefix_len + 2 ) ) {
        return "camp";
    }
    int last_bar = full_type.find_last_of( '_' );

    return std::string{ full_type.substr( prefix_len, size_t( last_bar - prefix_len ) ) };
}

static const time_duration work_day_hours_time = work_day_hours * 1_hours;

time_duration base_camps::to_workdays( const time_duration &work_time )
{
    // logic here is duplicated in reverse in basecamp::time_to_food
    if( work_time < ( work_day_hours + 1 ) * 1_hours ) {
        return work_time;
    }
    int work_days = work_time / work_day_hours_time;
    time_duration excess_time = work_time - work_days * work_day_hours_time;
    return excess_time + 24_hours * work_days;
}

static std::map<std::string, int> max_upgrade_cache;

int base_camps::max_upgrade_by_type( const std::string &type )
{
    if( max_upgrade_cache.find( type ) == max_upgrade_cache.end() ) {
        int max = -1;
        const std::string faction_base = faction_encode_short( type );
        while( recipe_id( faction_base + std::to_string( max + 1 ) ).is_valid() ) {
            max += 1;
        }
        max_upgrade_cache[type] = max;
    }
    return max_upgrade_cache[type];
}

basecamp::basecamp() : platform_id_( allocate_platform_camp_id() ) {}

basecamp_map::~basecamp_map() = default;

basecamp_map::basecamp_map( const basecamp_map & ) {}

// rhs is intentionally ignored; assignment resets the cached map.
// NOLINTNEXTLINE(bugprone-unhandled-self-assignment,cert-oop54-cpp)
basecamp_map &basecamp_map::operator=( const basecamp_map & )
{
    map_.reset();
    return *this;
}

basecamp::basecamp( const std::string &name_, const tripoint_abs_omt &omt_pos_,
                    ccb::sim::WorldRuntime *const world_arg ):
    name( name_ ), omt_pos( omt_pos_ ), platform_id_( allocate_platform_camp_id() )
{
    bind_world( world_arg );
    if( world() != nullptr && world()->primary_character() != nullptr ) {
        Character &who = world()->player();
        parse_tags( name, who, who );
    }
}

std::string basecamp::board_name() const
{
    //~ Name of a basecamp
    return string_format( _( "%s Board" ), name );
}

void basecamp::set_by_radio( bool access_by_radio )
{
    by_radio = access_by_radio;
}

std::uint64_t basecamp::platform_id() const noexcept
{
    return platform_id_;
}

std::uint64_t basecamp::platform_core_upgrade_generation() const noexcept
{
    return platform_core_upgrade_generation_;
}

void basecamp::set_platform_id( const std::uint64_t id )
{
    const std::uint64_t requested = id == 0 ? allocate_platform_camp_id() : id;
    // A freshly constructed deserialization target has its generated id but
    // has not read name/omt_pos yet.  It is not a live camp and must not be
    // rejected by the removal gate while its durable identity is restored.
    if( is_valid() && platform_id_ != 0 && platform_id_ != requested ) {
        std::string removal_error;
        if( !platform_can_remove( removal_error ) ) {
            return;
        }
        if( !platform_retire_tasks_for_camp() ) {
            return;
        }
    }
    if( platform_id_ != 0 && platform_id_ != requested ) {
        ccb::sim::scripting::domain_script_port( world() ).retire_camp_handle_identity( *this );
    }
    platform_id_ = requested;
    reserve_platform_camp_id( platform_id_ );
    for( auto &[expansion_id, expansion] : platform_expansions_ ) {
        static_cast<void>( expansion_id );
        expansion.camp_id = platform_id_;
    }
}

safe_reference<basecamp> basecamp::get_safe_reference()
{
    return platform_anchor.reference_to( this );
}


void basecamp::query_new_name( bool force )
{
    ccb::sim::WorldRuntime *const wr = world();
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::text_input(
                    "basecamp::query_new_name", _( "Name this camp" ), !( name.empty() || force ), name ) );
    if( ans == nullptr ) {
        return;
    }
    if( ans->cancelled || ans->text_value.empty() ) {
        if( name.empty() || force ) {
            ccb::sim::messages::push( wr, m_info, "%s",
                                      _( "You need to input the base camp name." ) );
        }
        return;
    }
    name = ans->text_value;
}

void basecamp::set_name( const std::string &new_name )
{
    name = new_name;
    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->primary_character() != nullptr ) {
        Character &who = wr->player();
        parse_tags( name, who, who );
    }
}


void basecamp::set_owner( faction_id new_owner )
{
    static_cast<void>( platform_transition_owner( new_owner, {} ) );
}

faction_id basecamp::get_owner()
{
    return owner;
}

void basecamp::handle_takeover_by( faction_id new_owner, bool violent_takeover )
{
    if( owner == new_owner ) {
        return;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_character() == nullptr ) {
        return;
    }
    Character &pc = wr->player();
    faction *const new_fac = wr->factions() != nullptr ? wr->factions()->get( new_owner ) : nullptr;
    nutrients captured_with_camp;
    bool captured_food = false;
    const bool transitioned = platform_transition_owner( new_owner, [&]() {
        if( wr->events() != nullptr ) {
            wr->events()->send<event_type::camp_taken_over>( get_owner(), new_owner, name, violent_takeover );
        }
        assigned_npcs.clear();
        camp_workers.clear();
        faction *const old_fac = fac();
        add_msg_debug( debugmode::DF_CAMPS,
                       "Camp %s owned by %s is being taken over by %s!", name,
                       old_fac != nullptr ? old_fac->id.c_str() : owner.c_str(),
                       new_fac != nullptr ? new_fac->id.c_str() : new_owner.c_str() );
        if( !violent_takeover ) {
            return;
        }

        // Since it was violent, the old owner is going to be upset.
        if( old_fac != nullptr && pc.get_faction() != nullptr && new_owner == pc.get_faction()->id ) {
            old_fac->likes_u -= 100;
            old_fac->trusts_u -= 100;
        }

        int num_of_owned_camps = 0;
        // Go over all camps in existence and count the ones belonging to current owner
        // TODO: Remove this when camps stop being stored on the player
        if( wr->overmaps() != nullptr ) {
            overmapbuffer &omb = *wr->overmaps();
            for( tripoint_abs_omt camp_loc : pc.identity().camps ) {
                std::optional<basecamp *> bcp = omb.find_camp( camp_loc.xy() );
                if( !bcp ) {
                    continue;
                }
                basecamp *checked_camp = *bcp;
                // Note: Will count current basecamp object as well
                if( checked_camp->get_owner() == get_owner() ) {
                    add_msg_debug( debugmode::DF_CAMPS,
                                   "Camp %s at %s is owned by %s, adding it to plunder calculations.",
                                   checked_camp->camp_name(),
                                   checked_camp->camp_omt_pos().to_string_writable(),
                                   old_fac != nullptr ? old_fac->id.c_str() : owner.c_str() );
                    num_of_owned_camps++;
                }
            }
        }

        if( num_of_owned_camps < 1 ) {
            debugmsg( "Tried to take over a camp owned by %s, but they somehow own no camps!  Is the owner's faction id no longer valid?",
                      get_owner().c_str() );
            return;
        }

        // Keep all old-owner-dependent food operations before the orchestrator
        // publishes the new owner.
        if( old_fac != nullptr ) {
            captured_with_camp = old_fac->food_supply() / num_of_owned_camps;
            nutrients taken_from_camp = -captured_with_camp;
            camp_food_supply( taken_from_camp );
            add_msg_debug( debugmode::DF_CAMPS,
                           "Food supplies of %s plundered by %d kilocalories!  Total food supply reduced to %d kilocalories after losing %.1f%% of their camps.",
                           old_fac->id.c_str(), captured_with_camp.kcal(),
                           old_fac->food_supply().kcal(),
                           1.0 / static_cast<double>( num_of_owned_camps ) * 100.0 );
        }
        captured_food = true;
    } );
    if( !transitioned ) {
        return;
    }
    if( !violent_takeover || !captured_food ) {
        return;
    }
    const int previous_days_of_food = camp_food_supply_days( MODERATE_EXERCISE );
    // Kcal captured from the old owner is added to the new owner after the
    // single publish point above.
    std::map<time_point, nutrients> added;
    added[calendar::turn_zero] = captured_with_camp;
    faction *const owner_fac = fac();
    if( owner_fac != nullptr ) {
        owner_fac->add_to_food_supply( added );
        add_msg_debug( debugmode::DF_CAMPS,
                       "Food supply of new owner %s has increased to %d kilocalories due to takeover of camp %s!",
                       owner_fac->id.c_str(),
                       new_fac != nullptr ? new_fac->food_supply().kcal() : owner_fac->food_supply().kcal(),
                       name );
    }
    if( pc.get_faction() != nullptr && new_owner == pc.get_faction()->id ) {
        ccb::sim::messages::push( wr, m_info, "%s",
                                  string_format(
                                      _( "Through your looting of %s you found %d days worth of food and other resources." ),
                                      name, camp_food_supply_days( MODERATE_EXERCISE ) - previous_days_of_food ) );
    }
}

void basecamp::form_crafting_inventory()
{
    map &here = get_camp_map();
    form_crafting_inventory( here );
    here.save();
}

// display names
std::string basecamp::expansion_tab( const point_rel_omt &dir ) const
{
    if( dir == base_camps::base_dir ) {
        return _( "Base Missions" );
    }
    const auto &expansion_types = recipe_group::get_recipes_by_id( "all_faction_base_expansions" );

    const auto &e = expansions.find( dir );
    if( e != expansions.end() ) {
        recipe_id id( base_camps::faction_encode_abs( e->second, 0 ) );
        const auto e_type = expansion_types.find( id );
        if( e_type != expansion_types.end() ) {
            //~ A particular faction camp / basecamp expansion
            return string_format( _( "%s Expansion" ), e_type->second );
        }
    }
    return _( "Empty Expansion" );
}

bool basecamp::point_within_camp( const tripoint_abs_omt &p ) const
{
    return std::any_of( expansions.begin(), expansions.end(), [ p ]( auto & e ) {
        return p == e.second.pos;
    } );
}

// legacy load and save
void basecamp::load_data( const std::string &data )
{
    std::stringstream stream( data );
    stream >> name >> bb_pos.x() >> bb_pos.y();
    // add space to name
    replace( name.begin(), name.end(), '_', ' ' );
}

basecamp_action_components::basecamp_action_components(
    const recipe &making, const mapgen_arguments &args, int batch_size, basecamp &base ) :
    making_( making ),
    args_( args ),
    batch_size_( batch_size ),
    base_( base )
{
}

bool basecamp_action_components::choose_components()
{
    // Basecamp crafting selects and consumes tools whole-recipe; the per-step
    // tool model is not wired through this path, so step recipes are excluded
    // here rather than risk mis-metering their tools.
    if( making_.has_steps() ) {
        debugmsg( "step recipe %s cannot be crafted at a basecamp yet", making_.ident().str() );
        return false;
    }
    const auto filter = is_crafting_component;
    ccb::sim::WorldRuntime *const wr = base_.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return false;
    }
    Character &player_character = wr->u();
    const requirement_data *req;
    if( making_.is_blueprint() ) {
        const std::unordered_map<mapgen_arguments, build_reqs> &reqs_map =
            making_.blueprint_build_reqs().reqs_by_parameters;
        auto req_it = reqs_map.find( args_ );
        if( req_it == reqs_map.end() ) {
            debugmsg( "invalid argument selection for recipe" );
            return false;
        }
        req = &req_it->second.consolidated_reqs;
    } else {
        req = making_.deduped_requirements().select_alternative(
                  player_character, base_._inv, filter, batch_size_ );
    }
    if( !req ) {
        return false;
    }
    if( !item_selections_.empty() || !tool_selections_.empty() ) {
        debugmsg( "Reused basecamp_action_components" );
        return false;
    }
    for( const auto &it : req->get_components() ) {
        comp_selection<item_comp> is =
            ccb::domains::character::select_item_component( player_character,  it, batch_size_, base_._inv, true, filter,
                !base_.by_radio );
        if( is.use_from == usage_from::cancel ) {
            return false;
        }
        item_selections_.push_back( is );
    }
    // this may consume pseudo-resources from fake items
    for( const auto &it : req->get_tools() ) {
        comp_selection<tool_comp> ts =
            ccb::domains::character::select_tool_component( player_character,  it, batch_size_, base_._inv, true,
                !base_.by_radio );
        if( ts.use_from == usage_from::cancel ) {
            return false;
        }
        tool_selections_.push_back( ts );
    }
    return true;
}

void basecamp_action_components::consume_components()
{
    ccb::sim::WorldRuntime *const wr = base_.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return;
    }
    map &target_map = base_.get_camp_map();
    Character &player_character = wr->u();
    std::vector<tripoint_bub_ms> src;
    src.reserve( base_.src_set.size() );
    for( const tripoint_abs_ms &p : base_.src_set ) {
        src.emplace_back( target_map.get_bub( p ) );
    }
    for( const comp_selection<item_comp> &sel : item_selections_ ) {
        std::list<item> consumed = player_character.consume_items( target_map, sel, batch_size_,
            is_crafting_component, src );
        for( item &comp : consumed ) {
            consumed_components_.add( comp );
        }
    }
    // this may consume pseudo-resources from fake items
    for( const comp_selection<tool_comp> &sel : tool_selections_ ) {
        ccb::domains::character::consume_tools( player_character,  target_map, sel, batch_size_, src, &base_ );
    }
    // go back and consume the actual resources
    for( basecamp_resource &bcp_r : base_.resources ) {
        if( bcp_r.consumed > 0 ) {
            target_map.use_charges( src, bcp_r.ammo_id, bcp_r.consumed );
        }
    }
    target_map.save();
}

namespace ccb::internal::camp_split
{

std::string select_camp_option_choice(
    ccb::sim::WorldRuntime *const world,
    const std::vector<std::pair<std::string, std::string>> &id_and_labels,
    const std::string &option,
    const std::string &choice_id,
    bool *const out_pending )
{
    if( out_pending != nullptr ) {
        *out_pending = false;
    }
    std::vector<std::pair<std::string, std::string>> sorted = id_and_labels;
    std::sort( sorted.begin(), sorted.end(),
    []( const std::pair<std::string, std::string> &lhs,
    const std::pair<std::string, std::string> &rhs ) {
        return localized_compare( lhs.second, rhs.second );
    } );
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( sorted.size() );
    for( const auto &entry : sorted ) {
        const size_t p = entry.second.find( "  " );
        const std::string label = p == std::string::npos ? entry.second : entry.second.substr( 0, p );
        options.push_back( { entry.first, label, true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world, ccb::protocol::ChoiceSpec::select_one( choice_id, option, std::move( options ) ) );
    if( ans == nullptr ) {
        if( out_pending != nullptr ) {
            *out_pending = true;
        }
        return std::string();
    }
    if( !ans->cancelled ) {
        if( !ans->selected_id.empty() ) {
            for( const auto &entry : sorted ) {
                if( entry.first == ans->selected_id ) {
                    return entry.first;
                }
            }
        }
        if( ans->selected_index && *ans->selected_index >= 0 &&
            static_cast<size_t>( *ans->selected_index ) < sorted.size() ) {
            return sorted[static_cast<size_t>( *ans->selected_index )].first;
        }
    }
    ccb::sim::messages::push( world, m_info, "%s", _( "You choose to wait…" ) );
    return std::string();
}

const recipe *select_camp_recipe_choice(
    basecamp &camp, int &batch_size_out, Character &dummy, temp_crafting_inventory &inv )
{
    struct candidate_recipe {
        const recipe *rec;
        bool can_craft;
    };
    std::vector<candidate_recipe> candidates;
    for( const recipe *const rec : dummy.get_learned_recipes() ) {
        if( rec == nullptr || rec->is_null() || rec->obsolete || rec->is_nested() ||
            rec->has_steps() ) {
            continue;
        }
        const bool has_skills = rec->skill_used.is_null() ||
                                dummy.get_skill_level( rec->skill_used ) >= rec->get_difficulty( dummy );
        const bool can_craft = ( !rec->is_practice() || has_skills ) &&
                               rec->character_has_required_proficiencies( dummy ) &&
                               rec->character_meets_requirements( dummy ) &&
                               rec->deduped_requirements().can_make_with_inventory(
                                   &dummy, inv, rec->get_component_filter( recipe_filter_flags::none ),
                                   1, craft_flags::none );
        candidates.push_back( { rec, can_craft } );
    }
    std::sort( candidates.begin(), candidates.end(),
    []( const candidate_recipe &lhs, const candidate_recipe &rhs ) {
        if( lhs.can_craft != rhs.can_craft ) {
            return lhs.can_craft > rhs.can_craft;
        }
        return localized_compare( lhs.rec->result_name(), rhs.rec->result_name() );
    } );
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( const candidate_recipe &cand : candidates ) {
        opts.push_back( { cand.rec->ident().str(), cand.rec->result_name(), cand.can_craft } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                camp.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "basecamp::start_crafting::recipe", _( "Choose recipe" ), std::move( opts ) ) );
    if( ans == nullptr || ans->cancelled ) {
        return nullptr;
    }
    batch_size_out = std::max( 1, ans->int_value.value_or( 1 ) );
    if( !ans->selected_id.empty() ) {
        const recipe &by_id = recipe_id( ans->selected_id ).obj();
        if( !by_id.is_null() ) {
            return &by_id;
        }
    }
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < candidates.size() ) {
        return candidates[static_cast<size_t>( *ans->selected_index )].rec;
    }
    return nullptr;
}

int choose_camp_crafter_choice(
    ccb::sim::WorldRuntime *const world,
    const std::vector<const npc *> &assigned_npcs,
    const recipe &making )
{
    std::vector<ccb::protocol::ChoiceOption> options;
    std::vector<size_t> orig_indices;
    std::vector<bool> can_pick_list;
    options.reserve( assigned_npcs.size() );
    orig_indices.reserve( assigned_npcs.size() );
    can_pick_list.reserve( assigned_npcs.size() );
    for( size_t idx = 0; idx < assigned_npcs.size(); ++idx ) {
        const npc *const guy = assigned_npcs[idx];
        if( guy == nullptr ) {
            continue;
        }
        const bool has_skills = making.skill_used.is_null() ||
                                guy->get_skill_level( making.skill_used ) >= making.get_difficulty( *guy );
        const bool has_profs = making.character_has_required_proficiencies( *guy );
        const bool is_available_for_work = !guy->has_companion_mission();
        const bool can_be_picked = has_skills && has_profs && is_available_for_work;
        std::string label = guy->disp_name();
        if( !has_skills ) {
            label += string_format( " (%s)", _( "lacks necessary skills" ) );
        } else if( !has_profs ) {
            label += string_format( " (%s)", _( "lacks necessary proficiencies" ) );
        } else if( !is_available_for_work ) {
            label += string_format( " (%s)", _( "already working on something else" ) );
        }
        options.push_back( { std::to_string( idx ), label, can_be_picked } );
        orig_indices.push_back( idx );
        can_pick_list.push_back( can_be_picked );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_one(
                    "basecamp::start_crafting::crafter",
                    _( "Choose a companion to craft" ), std::move( options ) ) );
    if( ans == nullptr || ans->cancelled ) {
        return -1;
    }
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < orig_indices.size() &&
        can_pick_list[static_cast<size_t>( *ans->selected_index )] ) {
        return static_cast<int>( orig_indices[static_cast<size_t>( *ans->selected_index )] );
    }
    if( !ans->selected_id.empty() ) {
        for( size_t opt_idx = 0; opt_idx < orig_indices.size(); ++opt_idx ) {
            if( std::to_string( orig_indices[opt_idx] ) == ans->selected_id &&
                can_pick_list[opt_idx] ) {
                return static_cast<int>( orig_indices[opt_idx] );
            }
        }
    }
    return -1;
}

void collect_item_tree_choice(
    const item_location &loc,
    const std::function<bool( const item_location & )> &filter,
    std::unordered_set<const item *> &seen,
    std::vector<item_location> &out )
{
    if( !loc ) {
        return;
    }
    if( filter( loc ) && seen.insert( loc.get_item() ).second ) {
        out.push_back( loc );
    }
    loc->visit_items( [&]( item *content, item *parent ) {
        if( parent == nullptr ) {
            return VisitResponse::NEXT;
        }
        collect_item_tree_choice( item_location( loc, content ), filter, seen, out );
        return VisitResponse::SKIP;
    } );
}

} // namespace ccb::internal::camp_split

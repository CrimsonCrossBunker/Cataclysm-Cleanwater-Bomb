#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/character/player_control.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/vehicles/vehicle.h"

static const furn_str_id furn_f_fake_bench_hands( "f_fake_bench_hands" );
static const furn_str_id furn_f_ground_crafting_spot( "f_ground_crafting_spot" );
static const json_character_flag json_flag_CRAFT_IN_DARKNESS( "CRAFT_IN_DARKNESS" );
static const limb_score_id limb_score_manip( "manip" );
static const std::string flag_AFFECTED_BY_PAIN( "AFFECTED_BY_PAIN" );
static const std::string flag_BLIND_EASY( "BLIND_EASY" );
static const std::string flag_BLIND_HARD( "BLIND_HARD" );
static const std::string flag_NO_BENCH( "NO_BENCH" );
static const std::string flag_NO_ENCHANTMENT( "NO_ENCHANTMENT" );
static const std::string flag_NO_MANIP( "NO_MANIP" );

bool crafting_allowed( const Character &p, const recipe &rec )
{
    if( ccb::domains::character::morale_crafting_speed_multiplier( p,  rec ) <= 0.0f ) {
        if( ( p.world() != nullptr &&
              p.world()->controls() != nullptr ? p.world()->controls()->controlled( p ) :
              p.has_native_player_control() ) ) {
            p.add_msg_if_player( m_info, _( "Your morale is too low to craft such a difficult thing…" ) );
        } else {
            add_msg_if_player_sees( p.world(), p.pos_bub(), m_info,
                                    _( "%s's morale is too low to craft such a difficult thing…" ),
                                    p.get_name() );
        }
        return false;
    }

    if( ccb::domains::character::lighting_craft_speed_multiplier( p,  rec ) <= 0.0f ) {
        if( ( p.world() != nullptr &&
              p.world()->controls() != nullptr ? p.world()->controls()->controlled( p ) :
              p.has_native_player_control() ) ) {
            p.add_msg_if_player( m_info, _( "You can't see to craft!" ) );
        } else {
            add_msg_if_player_sees( p.world(), p.pos_bub(), m_info, _( "%s can't see to craft!" ),
                                    p.get_name() );
        }
        return false;
    }

    if( ccb::domains::character::is_driving( p ) ) {
        // One day, NPCs may be able to drive.
        p.add_msg_player_or_npc( m_info,
                                 _( "You can't craft while driving!" ),
                                 _( "<npcname> refuses to violate road safety guidelines by crafting while driving!" ) );
        return false;
    }

    if( rec.category->is_building ) {
        ccb::sim::messages::push( p.world(),  m_info,
                                  _( "Overmap terrain building recipes are not implemented yet!" ) );
        return false;
    }
    return true;
}

float ccb::domains::character::lighting_craft_speed_multiplier( const Character &char_self,
        const recipe &rec,
        const tripoint_bub_ms &p )
{
    // negative is bright, 0 is just bright enough, positive is dark, +7.0f is pitch black
    float darkness = char_self.fine_detail_vision_mod( p ) - 4.0f;
    if( darkness <= 0.0f ) {
        return 1.0f; // it's bright, go for it
    }
    if( char_self.has_flag( json_flag_CRAFT_IN_DARKNESS ) ) {
        return 1.0f; // through supernatural means, you can see in the dark and craft without a problem
    }
    bool rec_blind = rec.has_flag( flag_BLIND_HARD ) || rec.has_flag( flag_BLIND_EASY );
    if( darkness > 0 && !rec_blind ) {
        return 0.0f; // it's dark and this recipe can't be crafted in the dark
    }
    if( rec.has_flag( flag_BLIND_EASY ) ) {
        // 100% speed in well lit area at skill+0
        // 25% speed in pitch black at skill+0
        // skill+2 removes speed penalty
        if( rec.skill_used ) {
            return 1.0f - ( darkness / ( 7.0f / 0.75f ) ) * std::max( 0,
                    2 - ccb::domains::character::exceeds_recipe_requirements( char_self,  rec ) ) / 2.0f;
        } else { // If there's no skill involved there shouldn't be any speed reduction due to not having levels in a non existent skill.
            return 1.0f;
        }
    }
    if( rec.has_flag( flag_BLIND_HARD ) && ( !rec.skill_used ||
            ccb::domains::character::exceeds_recipe_requirements( char_self,  rec ) >= 2 ) ) {
        // 100% speed in well lit area at skill+2
        // 25% speed in pitch black at skill+2
        // skill+8 removes speed penalty
        if( rec.skill_used ) {
            return 1.0f - ( darkness / ( 7.0f / 0.75f ) ) * std::max( 0,
                    8 - ccb::domains::character::exceeds_recipe_requirements( char_self,  rec ) ) / 6.0f;
        } else { // No skill involved, so apply arbitrary penalty.
            return 0.5f;
        }
    }
    return 0.0f; // it's dark and you could craft this if you had more skill
}

float ccb::domains::character::morale_crafting_speed_multiplier( const Character &char_self,
        const recipe &rec )
{
    int morale = char_self.get_morale_level();
    if( morale >= 0 ) {
        // No bonus for being happy yet
        return 1.0f;
    }

    // Harder jobs are more frustrating, even when skilled
    // For each skill where skill=difficulty, multiply effective morale by 200%
    float morale_mult = std::max( 1.0f, 2.0f * rec.difficulty / std::max( 1.0f,
                                  char_self.get_skill_level( rec.skill_used ) ) );
    for( const auto &pr : rec.required_skills ) {
        morale_mult *= std::max( 1.0f, 2.0f * pr.second / std::max( 1.0f,
                                 char_self.get_skill_level( pr.first ) ) );
    }

    // Halve speed at -50 effective morale, quarter at -150
    float morale_effect = 1.0f + ( morale_mult * morale ) / -50.0f;

    add_msg_debug( debugmode::DF_CHARACTER, "Morale multiplier %.1f", 1.0f / morale_effect );
    return 1.0f / morale_effect;
}

float ccb::domains::character::limb_score_crafting_speed_multiplier( const Character &char_self,
        const recipe &rec )
{
    return rec.has_flag( flag_NO_MANIP ) ? 1.0f : char_self.get_limb_score( limb_score_manip );
}

float ccb::domains::character::pain_crafting_speed_multiplier( const Character &char_self,
        const recipe &rec )
{
    return rec.has_flag( flag_AFFECTED_BY_PAIN ) ? std::max( 0.0f,
            1.0f - ( char_self.get_perceived_pain() / 100.0f ) ) : 1.0f;
}

float ccb::domains::character::mut_crafting_speed_multiplier( const Character &char_self,
        const recipe &rec )
{
    return rec.has_flag( flag_NO_ENCHANTMENT ) ? 1.0f : 1.0 +
           char_self.enchantment_cache->get_value_multiply(
               enchant_vals::mod::CRAFTING_SPEED_MULTIPLIER );
}

template<typename T>
static float lerped_multiplier( const T &value, const T &low, const T &high )
{
    // No effect if less than allowed value
    if( value <= low ) {
        return 1.0f;
    }
    // Bottom out at 25% speed
    if( value >= high ) {
        return 0.25f;
    }
    // Linear interpolation between high and low
    // y = y0 + ( x - x0 ) * ( y1 - y0 ) / ( x1 - x0 )
    return 1.0f + ( value - low ) * ( 0.25f - 1.0f ) / ( high - low );
}

float ccb::domains::character::workbench_crafting_speed_multiplier( const Character &char_self,
        const item &craft,
        const std::optional<tripoint_bub_ms> &loc )
{
    float multiplier;
    units::mass allowed_mass;
    units::volume allowed_volume;

    ccb::sim::WorldRuntime *const wr = char_self.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( !loc ) {
        // std::nullopt indicates crafting from inventory
        // Use values from f_fake_bench_hands
        const furn_t &f = furn_f_fake_bench_hands.obj();
        multiplier = f.workbench->multiplier;
        allowed_mass = f.workbench->allowed_mass;
        allowed_volume = f.workbench->allowed_volume;
    } else if( const std::optional<vpart_reference> vp = ccb::domains::maps::veh_at( here,
               *loc ).part_with_feature( "WORKBENCH", true ) ) {
        // Vehicle workbench
        const vpart_info &vp_info = vp->part().info();
        if( const std::optional<vpslot_workbench> &wb_info = vp_info.workbench_info ) {
            multiplier = wb_info->multiplier;
            allowed_mass = wb_info->allowed_mass;
            allowed_volume = wb_info->allowed_volume;
        } else {
            debugmsg( "part '%S' with WORKBENCH flag has no workbench info", vp->part().name() );
            return 0.0f;
        }
    } else if( const auto &fw = ccb::domains::maps::furn( here, *loc ).obj().workbench ) {
        // Furniture workbench
        multiplier = fw->multiplier;
        allowed_mass = fw->allowed_mass;
        allowed_volume = fw->allowed_volume;
    } else {
        // Ground
        const auto &fg = furn_f_ground_crafting_spot.obj().workbench;
        multiplier = fg->multiplier;
        allowed_mass = fg->allowed_mass;
        allowed_volume = fg->allowed_volume;
    }

    const units::mass &craft_mass = craft.weight();
    const units::volume &craft_volume = craft.volume();

    units::mass lifting_mass = ccb::domains::character::best_nearby_lifting_assist( char_self );

    if( lifting_mass > craft_mass ) {
        return multiplier;
    }

    multiplier *= lerped_multiplier( craft_mass, allowed_mass, 1000_kilogram );
    multiplier *= lerped_multiplier( craft_volume, allowed_volume, default_tile_volume );

    return multiplier;
}

float ccb::domains::character::crafting_speed_multiplier( const Character &char_self,
        const recipe &rec )
{

    const float limb_score_multi = ccb::domains::character::limb_score_crafting_speed_multiplier(
                                       char_self,  rec );
    const float pain_multi = ccb::domains::character::pain_crafting_speed_multiplier( char_self,  rec );

    const float crafting_speed = ccb::domains::character::morale_crafting_speed_multiplier( char_self,
                                 rec ) *
                                 ccb::domains::character::lighting_craft_speed_multiplier( char_self,  rec ) *
                                 limb_score_multi * pain_multi;

    const float result = char_self.enchantment_cache->modify_value(
                             enchant_vals::mod::CRAFTING_SPEED_MULTIPLIER,
                             crafting_speed );

    add_msg_debug( debugmode::DF_CHARACTER, "Limb score multiplier %.1f, crafting speed multiplier %1f",
                   char_self.get_limb_score( limb_score_manip ), result );

    return std::max( result, 0.0f );
}

float ccb::domains::character::crafting_speed_multiplier( const Character &char_self,
        const item &craft,
        const std::optional<tripoint_bub_ms> &loc, bool use_cached_workbench_multiplier,
        float cached_workbench_multiplier )
{
    if( !craft.is_craft() ) {
        debugmsg( "Can't calculate crafting speed multiplier of non-craft '%s'", craft.tname() );
        return 1.0f;
    }

    const recipe &rec = ccb::domains::items::get_making( craft );

    const float light_multi = ccb::domains::character::lighting_craft_speed_multiplier( char_self,
                              rec );
    const float bench_multi = rec.has_flag( flag_NO_BENCH ) ?
                              1.0f :
                              ( use_cached_workbench_multiplier || cached_workbench_multiplier > 0.0f ) ?
                              cached_workbench_multiplier :
                              ccb::domains::character::workbench_crafting_speed_multiplier( char_self,  craft, loc );
    const float morale_multi = ccb::domains::character::morale_crafting_speed_multiplier( char_self,
                               rec );
    const float mut_multi = ccb::domains::character::mut_crafting_speed_multiplier( char_self,  rec );
    const float limb_score_multi = ccb::domains::character::limb_score_crafting_speed_multiplier(
                                       char_self,  rec );
    const float pain_multi = ccb::domains::character::pain_crafting_speed_multiplier( char_self,  rec );

    const float total_multi = light_multi * bench_multi * morale_multi * mut_multi * limb_score_multi *
                              pain_multi;

    if( light_multi <= 0.0f ) {
        char_self.add_msg_if_player( m_bad, _( "You can no longer see well enough to keep crafting." ) );
        return 0.0f;
    }
    if( bench_multi <= 0.1f || ( bench_multi <= 0.33f && total_multi <= 0.2f ) ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "The %s is too large and/or heavy to work on.  You may want to"
                                        " use a workbench or a lifting tool." ), craft.tname() );
        return 0.0f;
    }
    if( morale_multi <= 0.2f || ( morale_multi <= 0.33f && total_multi <= 0.2f ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your morale is too low to continue crafting." ) );
        return 0.0f;
    }

    if( pain_multi <= 0.1f ) {
        char_self.add_msg_if_player( m_bad, _( "You can't continue due the immense pain in your body." ) );
        return 0.0f;
    }

    if( total_multi <= 0.2f ) {
        char_self.add_msg_if_player( m_bad,
                                     _( "Your progress is so slow that you give up in frustration." ) );
        return 0.0f;
    }

    if( calendar::once_every( char_self.world(), 1_hours ) && total_multi < 0.75f ) {
        if( light_multi <= 0.5f ) {
            char_self.add_msg_if_player( m_bad, _( "You can't see well and are working slowly." ) );
        }
        if( bench_multi <= 0.5f ) {
            char_self.add_msg_if_player( m_bad,
                                         _( "The %s is too large and/or heavy to work on comfortably.  You are"
                                            " working slowly." ), craft.tname() );
        }
        if( morale_multi <= 0.5f ) {
            char_self.add_msg_if_player( m_bad, _( "You can't focus and are working slowly." ) );
        }
    }

    return total_multi;
}

bool ccb::domains::character::has_morale_to_craft( const Character &char_self )
{
    return char_self.get_morale_level() >= -50;
}

namespace
{
bool has_prebuilt_recipe_id_answer( const ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr || rt->choice_session() == nullptr ) {
        return false;
    }
    const ccb::protocol::ChoiceAnswer *const existing =
        rt->choice_session()->find_answer( "crafting::select_recipe" );
    return existing != nullptr && ( existing->cancelled || !existing->selected_id.empty() );
}

bool should_defer_craft_options_to_rich_ui( const ccb::sim::WorldRuntime *const rt )
{
    if( rt == nullptr || !rt->can_invoke_interactive_choice() || !rt->has_rich_interactive_ui() ) {
        return false;
    }
    return rt->choice_session() == nullptr ||
           rt->choice_session()->find_answer( "crafting::select_recipe" ) == nullptr;
}

std::vector<ccb::protocol::ChoiceOption> build_craft_recipe_options(
    const Character &char_self, const std::vector<const recipe *> &candidates )
{
    const temp_crafting_inventory &crafting_inv = char_self.crafting_inventory();
    scoped_crafting_inventory_cache inv_cache( crafting_inv );
    scoped_provider_quality_cache qual_cache( crafting_inv );

    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( const recipe *rec : candidates ) {
        const bool craftable =
            rec->character_has_required_proficiencies( char_self ) &&
            rec->character_meets_requirements( char_self ) &&
            rec->deduped_requirements().can_make_with_inventory(
                &char_self, crafting_inv, rec->get_component_filter(), 1,
                craft_flags::stop_on_failure );
        opts.push_back( { rec->ident().str(), rec->result_name(), craftable } );
    }
    return opts;
}

std::pair<const recipe *, int> select_craft_recipe_choice(
    const Character &char_self, const recipe_id &goto_recipe, const std::string &filterstring )
{
    ccb::sim::WorldRuntime *const rt = char_self.world();
    std::vector<const recipe *> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    if( !has_prebuilt_recipe_id_answer( rt ) && !should_defer_craft_options_to_rich_ui( rt ) ) {
        const recipe_subset &available =
            ccb::domains::character::get_group_available_recipes( char_self );
        candidates.reserve( available.size() );
        for( const recipe *rec : available ) {
            if( rec == nullptr || rec->is_null() || rec->obsolete ) {
                continue;
            }
            if( !goto_recipe.is_empty() && !goto_recipe.is_null() && rec->ident() != goto_recipe ) {
                continue;
            }
            if( !filterstring.empty() &&
                rec->result_name().find( filterstring ) == std::string::npos &&
                rec->ident().str().find( filterstring ) == std::string::npos ) {
                continue;
            }
            candidates.push_back( rec );
        }
        opts = build_craft_recipe_options( char_self, candidates );
    }
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
                                         "crafting::select_recipe", _( "Choose recipe" ), std::move( opts ) );
    spec.prompt_key = filterstring;
    if( !goto_recipe.is_empty() && !goto_recipe.is_null() ) {
        spec.default_text = goto_recipe.str();
    }
    const ccb::protocol::ChoiceAnswer *ans =
        ccb::sim::ChoiceSession::query_active( rt, std::move( spec ) );
    if( ans == nullptr || ans->cancelled ) {
        return { nullptr, 0 };
    }
    const int batch = std::max( 1, ans->int_value.value_or( 1 ) );
    if( !ans->selected_id.empty() ) {
        const recipe &by_id = recipe_id( ans->selected_id ).obj();
        if( !by_id.is_null() ) {
            return { &by_id, batch };
        }
    }
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < candidates.size() ) {
        return { candidates[*ans->selected_index], batch };
    }
    return { nullptr, 0 };
}
} // namespace

void ccb::domains::character::craft( Character &char_self,
                                     const std::optional<tripoint_bub_ms> &loc, const recipe_id &goto_recipe,
                                     const std::string &filterstring )
{
    const auto [rec, batch_size] = select_craft_recipe_choice( char_self, goto_recipe, filterstring );
    if( rec ) {
        std::string reason;
        if( !( char_self.world() != nullptr &&
               char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                   char_self ) : char_self.has_native_player_control() ) && !rec->npc_can_craft( reason ) ) {
            ccb::sim::messages::push( char_self.world(),  m_info, reason );
            return;
        }
        if( crafting_allowed( char_self, *rec ) ) {
            ccb::domains::character::make_craft( char_self,  rec->ident(), batch_size, loc );
        }
    }
}

void ccb::domains::character::recraft( Character &char_self,
                                       const std::optional<tripoint_bub_ms> &loc )
{
    if( char_self.inventory_state().lastrecipe.str().empty() ) {
        char_self.add_msg_if_player( m_info, _( "Craft something first" ) );
    } else if( ccb::domains::character::making_would_work( char_self,
               char_self.inventory_state().lastrecipe, char_self.inventory_state().last_batch ) ) {
        char_self.inventory_state().last_craft->execute( loc );
    }
}

void ccb::domains::character::long_craft( Character &char_self,
        const std::optional<tripoint_bub_ms> &loc,
        const recipe_id &goto_recipe )
{
    const auto [rec, batch_size] = select_craft_recipe_choice( char_self, goto_recipe, std::string() );
    if( rec ) {
        if( crafting_allowed( char_self, *rec ) ) {
            ccb::domains::character::make_all_craft( char_self,  rec->ident(), batch_size, loc );
        }
    }
}

bool ccb::domains::character::making_would_work( const Character &char_self,
        const recipe_id &id_to_make, int batch_size )
{
    const recipe &making = *id_to_make;
    if( !making || !crafting_allowed( char_self, making ) ) {
        return false;
    }

    if( !char_self.can_make( &making, batch_size ) ) {
        if( ( char_self.world() != nullptr &&
              char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                  char_self ) : char_self.has_native_player_control() ) ) {
            std::string buffer = _( "You can no longer make that craft!" );
            buffer += "\n";
            buffer += making.simple_requirements().list_missing();
            char_self.add_msg_if_player( m_info, "%s", buffer );
        } else {
            char_self.add_msg_if_npc( _( "<npcname> can no longer make that craft!" ) );
        }
        return false;
    }

    return ccb::domains::character::check_eligible_containers_for_crafting( char_self,  making,
            batch_size );
}

int ccb::domains::character::available_assistant_count( const Character &char_self,
        const recipe &rec )
// Characters around you should assist in batch production if they have the skills
{
    if( rec.is_practice() ) {
        return 0;
    }
    // TODO: Cache them in activity, include them in modifier calculations
    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( char_self );
    return std::count_if( helpers.begin(), helpers.end(),
    [&]( const Character * guy ) {
        return guy->get_skill_level( rec.skill_used ) >= rec.difficulty;
    } );
}

int64_t ccb::domains::character::expected_time_to_craft( const Character &char_self,
        const recipe &rec, int batch_size )
{
    const size_t assistants = ccb::domains::character::available_assistant_count( char_self,  rec );
    float modifier = ccb::domains::character::crafting_speed_multiplier( char_self,  rec );
    return rec.batch_time( char_self, batch_size, modifier, assistants,
                           crafting_cost_context::for_recipe( char_self, rec ) );
}

inflight_alarm_choices compute_inflight_alarm_choices(
    time_point passive_started_at, time_point live_ready_at, time_point now )
{
    inflight_alarm_choices result;
    result.remaining = live_ready_at - now;
    if( result.remaining <= 0_seconds ) {
        return result;
    }
    result.finish_enabled = true;
    result.finish_offset = live_ready_at - passive_started_at;
    if( result.remaining > 5_minutes ) {
        result.five_before_enabled = true;
        result.five_before_offset = live_ready_at - passive_started_at - 5_minutes;
    }
    return result;
}

namespace
{

std::optional<int> query_step_attention_choice( const Character &crafter, const size_t step_idx,
        const recipe_step &step, const time_duration &step_dur, const bool has_timepiece )
{
    const std::string menu_text = string_format(
                                      _( "Step: %s (%s)\nWhat do you want to do?" ),
                                      step.name.translated(),
                                      to_string_approx( crafter.world(), step_dur ) );
    std::vector<ccb::protocol::ChoiceOption> menu_opts;
    menu_opts.reserve( has_timepiece ? 3 : 2 );
    menu_opts.push_back( { "wait", _( "Wait for it to finish" ), true } );
    menu_opts.push_back( { "do_something", _( "Do something else" ), true } );
    if( has_timepiece ) {
        menu_opts.push_back( { "set_timer", _( "Set a timer" ), true } );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                crafter.world(), ccb::protocol::ChoiceSpec::select_one(
                    "crafting::plan_attention_" + std::to_string( step_idx ), menu_text,
                    std::move( menu_opts ) ) );
    if( ans == nullptr ) {
        if( ccb::sim::active_choice_session( crafter.world() ) == nullptr ) {
            return 0; // headless fallback: wait
        }
        return std::nullopt;
    }
    if( !ans->cancelled && ans->selected_index ) {
        return *ans->selected_index;
    }
    return std::nullopt;
}

bool query_step_alarm_plan( const Character &crafter, const size_t step_idx,
                            const bool is_inflight, const inflight_alarm_choices &inflight,
                            const time_duration &step_dur, attention_plan &plan_out )
{
    const bool finish_enabled = is_inflight ? inflight.finish_enabled : true;
    const bool five_before_enabled = is_inflight
                                     ? inflight.five_before_enabled
                                     : step_dur > 5_minutes;
    std::vector<ccb::protocol::ChoiceOption> alarm_opts;
    alarm_opts.reserve( 2 );
    alarm_opts.push_back( {
        "finish",
        string_format( _( "When the step finishes (%s)" ), to_string( crafter.world(), step_dur ) ),
        finish_enabled
    } );
    alarm_opts.push_back( {
        "five_before",
        string_format( _( "5 minutes before (%s in)" ),
                       to_string( crafter.world(), step_dur - 5_minutes ) ),
        five_before_enabled
    } );
    const ccb::protocol::ChoiceAnswer *alarm_ans = ccb::sim::ChoiceSession::query_active(
                crafter.world(), ccb::protocol::ChoiceSpec::select_one(
                    "crafting::plan_alarm_" + std::to_string( step_idx ),
                    _( "Set an alarm for when?" ), alarm_opts ) );
    if( alarm_ans == nullptr || alarm_ans->cancelled ||
        ( alarm_ans->selected_id != "finish" && alarm_ans->selected_id != "five_before" ) ) {
        return false;
    }
    const bool five_before = alarm_ans->selected_id == "five_before";
    plan_out.choice = step_choice::set_timer;
    if( is_inflight ) {
        plan_out.alarm_offset = five_before ? inflight.five_before_offset : inflight.finish_offset;
    } else if( five_before ) {
        plan_out.alarm_offset = step_dur - 5_minutes;
    } else {
        plan_out.alarm_offset = step_dur;
    }
    return true;
}

} // namespace

std::optional<std::vector<attention_plan>> show_craft_planning_modal(
        const recipe &rec, const Character &crafter, int batch, int from_step,
        const std::vector<attention_plan> &existing, const item *current_craft )
{
    if( test_mode ) {
        return std::vector<attention_plan> {};
    }
    const std::vector<recipe_step> &steps = rec.steps();
    std::vector<attention_plan> plans( steps.size() );
    for( size_t i = 0; i < std::min( existing.size(), plans.size() ); ++i ) {
        plans[i] = existing[i];
    }

    const bool has_timepiece = ccb::domains::character::has_watch( crafter ) ||
                               ccb::domains::character::has_alarm_clock( crafter );
    const crafting_cost_context ctx{ ccb::domains::character::book_bonuses_nearby( crafter ),
                                     compute_tool_speeds( rec, crafter ) };

    const size_t start_idx = from_step < 0 ? 0 : static_cast<size_t>( from_step );
    for( size_t i = start_idx; i < steps.size(); ++i ) {
        const recipe_step &step = steps[i];
        if( step.attention != step_attention::unattended ) {
            continue;
        }

        const bool is_inflight = current_craft != nullptr
                                 && ccb::domains::items::get_passive_started_at( *( current_craft ) ) != calendar::before_time_starts
                                 && ccb::domains::items::get_current_step( *( current_craft ) ) == static_cast<int>( i );
        inflight_alarm_choices inflight;
        time_duration step_dur;
        if( is_inflight ) {
            const bool paused =
                ccb::domains::items::get_saved_ready_at( *( current_craft ) ) != calendar::before_time_starts;
            const time_point live_ready_at = paused
                                             ? ccb::domains::items::get_saved_ready_at( *( current_craft ) )
                                             : ccb::domains::items::get_ready_at( *( current_craft ) );
            const time_point eval_now = paused
                                        ? ccb::domains::items::get_pause_started_at( *( current_craft ) )
                                        : calendar::now( crafter.world() );
            inflight = compute_inflight_alarm_choices(
                           ccb::domains::items::get_passive_started_at( *( current_craft ) ), live_ready_at,
                           eval_now );
            if( inflight.remaining <= 0_seconds ) {
                continue;
            }
            step_dur = inflight.remaining;
        } else {
            step_dur = time_duration::from_moves(
                           rec.step_budget_moves( crafter, i, batch, ctx,
                                                  recipe_time_flag::ignore_proficiencies ) );
        }

        const std::optional<int> menu_ret = query_step_attention_choice(
                                                crafter, i, step, step_dur, has_timepiece );
        if( !menu_ret ) {
            return std::nullopt;
        }
        if( *menu_ret == 0 ) {
            plans[i].choice = step_choice::do_wait;
            plans[i].alarm_offset.reset();
        } else if( *menu_ret == 1 ) {
            plans[i].choice = step_choice::do_something;
            plans[i].alarm_offset.reset();
        } else if( *menu_ret == 2 &&
                   !query_step_alarm_plan( crafter, i, is_inflight, inflight, step_dur, plans[i] ) ) {
            return std::nullopt;
        }
    }

    return plans;
}

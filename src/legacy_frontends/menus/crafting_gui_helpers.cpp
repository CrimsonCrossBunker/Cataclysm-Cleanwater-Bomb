#include "legacy_frontends/menus/crafting_gui_helpers.h"

#include "domains/systems/color.h"
#include "domains/character/proficiency.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <bitset>
#include <climits>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/character/character_id.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/display.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_factory.h"
#include "domains/items/iteminfo_query.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/output_text.h"
#include "domains/character/player_control.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"

crafting_component_groups build_component_display( const recipe &rec, const Character &crafter,
        const temp_crafting_inventory &inv, int batch_size )
{
    crafting_component_groups result;
    const requirement_data &req = rec.simple_requirements();
    const auto filter = rec.get_component_filter();
    req.can_make_with_inventory( &crafter, inv, filter, batch_size );
    for( const auto &alternatives : req.get_components() ) {
        auto &group = result.emplace_back();
        bool any_available = false;
        for( const item_comp &comp : alternatives ) {
            const bool enough = comp.has( &crafter, inv, filter, batch_size );
            const int count = item::count_by_charges( comp.type ) ?
                              inv.charges_of( comp.type, INT_MAX, filter ) :
                              inv.amount_of( comp.type, false, INT_MAX, filter );
            any_available |= enough;
            group.push_back( { &comp, count, enough ? 0 : count > 0 ? 1 : 2, c_red } );
        }
        for( crafting_component_display &entry : group ) {
            entry.color = entry.component->get_color( &crafter, any_available, inv, filter,
                          batch_size );
        }
        std::stable_sort( group.begin(), group.end(),
        []( const crafting_component_display & a, const crafting_component_display & b ) {
            return a.rank < b.rank;
        } );
    }
    return result;
}

bool cannot_gain_skill_or_prof( const Character &crafter, const recipe &recp )
{
    if( recp.skill_used &&
        static_cast<int>( crafter.get_skill_level( recp.skill_used ) ) <= recp.get_skill_cap() ) {
        return false;
    }
    for( const proficiency_id &prof : recp.used_proficiencies() ) {
        if( !crafter.has_proficiency( prof ) ) {
            return false;
        }
    }
    return true;
}

const book_proficiency_bonuses &availability::get_book_bonuses() const
{
    if( !cached_book_bonuses ) {
        cached_book_bonuses = ccb::domains::character::book_bonuses_nearby( crafter );
    }
    return *cached_book_bonuses;
}

float availability::get_proficiency_time_maluses() const
{
    if( proficiency_time_maluses < 0 ) {
        proficiency_time_maluses = rec->proficiency_time_maluses(
                                       crafter, get_book_bonuses() );
    }

    return proficiency_time_maluses;
}

float availability::get_max_proficiency_time_maluses() const
{
    if( max_proficiency_time_maluses < 0 ) {
        max_proficiency_time_maluses = rec->max_proficiency_time_maluses( crafter );
    }

    return max_proficiency_time_maluses;
}

float availability::get_proficiency_skill_maluses() const
{
    if( proficiency_skill_maluses < 0 ) {
        proficiency_skill_maluses = rec->proficiency_skill_maluses(
                                        crafter, get_book_bonuses() );
    }

    return proficiency_skill_maluses;
}

float availability::get_max_proficiency_skill_maluses() const
{
    if( max_proficiency_skill_maluses < 0 ) {
        max_proficiency_skill_maluses = rec->max_proficiency_skill_maluses( crafter );
    }

    return max_proficiency_skill_maluses;
}

availability::availability( Character &_crafter, const recipe *r, int batch_size,
                            bool camp_crafting, temp_crafting_inventory *inventory_override ) :
    crafter( _crafter )
{
    rec = r;
    inv_override = inventory_override;
    const temp_crafting_inventory &inv = camp_crafting ? *inv_override : crafter.crafting_inventory();
    auto all_items_filter = r->get_component_filter( recipe_filter_flags::none );
    const deduped_requirement_data &req = r->deduped_requirements();
    has_all_skills = r->skill_used.is_null() ||
                     crafter.get_skill_level( r->skill_used ) >= r->get_difficulty( crafter );
    crafter_has_primary_skill = r->skill_used.is_null()
                                || crafter.get_knowledge_level( rec->skill_used )
                                >= static_cast<int>( rec->get_difficulty( crafter ) * 0.8f );
    has_proficiencies = r->character_has_required_proficiencies( crafter );
    const bool meets_character_requirements = r->character_meets_requirements( crafter );
    std::string reason;
    craft_flags flag = ( camp_crafting ? craft_flags::none : craft_flags::start_only ) |
                       craft_flags::stop_on_failure;

    if( !( crafter.world() != nullptr && crafter.world()->controls() != nullptr ?
           crafter.world()->controls()->controlled( crafter ) : crafter.has_native_player_control() ) &&
        !r->npc_can_craft( reason ) && !camp_crafting ) {
        can_craft = false;
    } else if( r->is_nested() ) {
        can_craft = check_can_craft_nested( _crafter, *r, camp_crafting, inventory_override );
    } else {
        can_craft = ( !r->is_practice() || has_all_skills ) && has_proficiencies &&
                    meets_character_requirements &&
                    req.can_make_with_inventory( &crafter, inv, all_items_filter, batch_size, flag );
    }
    would_use_rotten = false;
    would_use_favorite = false;
    if( can_craft && !r->is_nested() ) {
        const auto no_rotten_filter = r->get_component_filter( recipe_filter_flags::no_rotten );
        const auto no_favorite_filter = r->get_component_filter( recipe_filter_flags::no_favorite );
        would_use_rotten = !req.can_make_with_inventory( &crafter, inv, no_rotten_filter, batch_size,
                           flag );
        would_use_favorite = !req.can_make_with_inventory( &crafter, inv, no_favorite_filter, batch_size,
                             flag );
    }
    useless_practice = r->is_practice() && cannot_gain_skill_or_prof( crafter, *r );
    is_nested_category = r->is_nested();
    apparently_craftable = can_craft;
    if( !can_craft && !r->is_nested() && req.has_overlapping_components() &&
        ( !r->is_practice() || has_all_skills ) && has_proficiencies &&
        meets_character_requirements &&
        !( !( crafter.world() != nullptr && crafter.world()->controls() != nullptr ?
              crafter.world()->controls()->controlled( crafter ) : crafter.has_native_player_control() ) &&
           !camp_crafting && !r->npc_can_craft( reason ) ) ) {
        apparently_craftable = r->simple_requirements().can_make_with_inventory(
                                   &crafter, inv, all_items_filter, batch_size, flag );
    }
    for( const auto &[skill, skill_lvl] : r->required_skills ) {
        if( crafter.get_skill_level( skill ) < skill_lvl ) {
            has_all_skills = false;
            break;
        }
    }
}

nc_color availability::selected_color() const
{
    if( !can_craft && is_nested_category ) {
        return h_blue;
    } else if( !can_craft ) {
        return h_dark_gray;
    } else if( !crafter_has_primary_skill && is_nested_category ) {
        return h_magenta;
    } else if( !crafter_has_primary_skill ) {
        return h_light_red;
    } else if( is_nested_category ) {
        return h_light_blue;
    } else if( would_use_rotten || useless_practice ) {
        return has_all_skills ? h_brown : h_red;
    } else if( would_use_favorite ) {
        return has_all_skills ? h_pink : h_red;
    } else {
        return has_all_skills ? h_white : h_yellow;
    }
}

nc_color availability::color( bool ignore_missing_skills ) const
{
    if( !can_craft && is_nested_category ) {
        return c_blue;
    } else if( !can_craft ) {
        return c_dark_gray;
    } else if( !crafter_has_primary_skill && is_nested_category ) {
        return c_magenta;
    } else if( !crafter_has_primary_skill ) {
        return c_light_red;
    } else if( is_nested_category ) {
        return c_light_blue;
    } else if( would_use_rotten || useless_practice ) {
        return has_all_skills || ignore_missing_skills ? c_brown : c_red;
    } else if( would_use_favorite ) {
        return has_all_skills ? c_pink : c_red;
    } else {
        return has_all_skills || ignore_missing_skills ? c_white : c_yellow;
    }
}

// Adapted from CDDA #88781: nested categories only need a craftability answer,
// not the rotten/favorite checks and display metadata for every descendant.
bool availability::check_can_craft_nested( Character &crafter, const recipe &r,
        bool camp_crafting, temp_crafting_inventory *inventory_override )
{
    for( const recipe_id &nested_r : r.nested_category_data ) {
        const recipe &child = nested_r.obj();
        std::string reason;
        if( !camp_crafting &&
            !( crafter.world() != nullptr && crafter.world()->controls() != nullptr ?
               crafter.world()->controls()->controlled( crafter ) : crafter.has_native_player_control() ) &&
            !child.npc_can_craft( reason ) ) {
            continue;
        }
        if( child.is_nested() ) {
            if( check_can_craft_nested( crafter, child, camp_crafting, inventory_override ) ) {
                return true;
            }
            continue;
        }
        const bool has_skill = child.skill_used.is_null() ||
                               crafter.get_skill_level( child.skill_used ) >= child.get_difficulty( crafter );
        if( ( child.is_practice() && !has_skill ) ||
            !child.character_has_required_proficiencies( crafter ) ||
            !child.character_meets_requirements( crafter ) ) {
            continue;
        }
        const temp_crafting_inventory &inv = camp_crafting ? *inventory_override :
                                             crafter.crafting_inventory();
        if( child.deduped_requirements().can_make_with_inventory(
                &crafter, inv, child.get_component_filter( recipe_filter_flags::none ), 1,
                ( camp_crafting ? craft_flags::none : craft_flags::start_only ) |
                craft_flags::stop_on_failure ) ) {
            return true;
        }
    }
    return false;
}

const availability &cached_availability( std::map<const recipe *, availability> &cache,
        Character &crafter, const recipe &rec, bool camp_crafting,
        temp_crafting_inventory *inventory_override )
{
    return cache.try_emplace( &rec, crafter, &rec, 1, camp_crafting,
                              inventory_override ).first->second;
}

craft_confirm_result can_start_craft(
    const recipe &rec,
    const availability &avail,
    const Character &crafter )
{
    if( !avail.can_craft || !avail.crafter_has_primary_skill ) {
        return craft_confirm_result::cannot_craft;
    }
    if( ccb::domains::character::lighting_craft_speed_multiplier( crafter,  rec ) <= 0.0f ) {
        return craft_confirm_result::too_dark;
    }
    return craft_confirm_result::ok;
}

bool recipe_sort_compare(
    const recipe *a, const recipe *b,
    const availability &avail_a, const availability &avail_b,
    const Character &crafter, const crafting_cost_context &ctx,
    bool a_read, bool b_read,
    bool unread_first,
    std::unordered_map<const recipe *, std::string> &name_cache )
{
    const auto cached_name = [&name_cache]( const recipe * r ) -> const std::string & {
        auto it = name_cache.find( r );
        if( it == name_cache.end() )
        {
            it = name_cache.emplace( r, r->result_name() ).first;
        }
        return it->second;
    };
    if( unread_first ) {
        if( a_read != b_read ) {
            return !a_read;
        }
    }
    if( avail_a.can_craft != avail_b.can_craft ) {
        return avail_a.can_craft;
    }
    if( b->difficulty != a->difficulty ) {
        return b->difficulty < a->difficulty;
    }
    const std::string &a_name = cached_name( a );
    const std::string &b_name = cached_name( b );
    if( a_name != b_name ) {
        return localized_compare( a_name, b_name );
    }
    return b->time_to_craft( crafter, ctx ) < a->time_to_craft( crafter, ctx );
}

static std::string craft_success_chance_string( const recipe &recp, const Character &guy )
{
    float chance = 100.f * ( 1.f - ccb::domains::character::recipe_success_chance( guy,  recp ) );
    std::string color;
    if( chance > 75 ) {
        color = "yellow";
    } else if( chance > 50 ) {
        color = "light_gray";
    } else if( chance > 25 ) {
        color = "green";
    } else {
        color = "cyan";
    }

    return string_format( _( "Minor Failure Chance: <color_%s>%2.2f%%</color>" ), color, chance );
}

static std::string cata_fail_chance_string( const recipe &recp, const Character &guy )
{
    float chance = 100.f * ccb::domains::character::item_destruction_chance( guy,  recp );
    std::string color;
    if( chance > 50 ) {
        color = "i_red";
    } else if( chance > 20 ) {
        color = "red";
    } else if( chance > 5 ) {
        color = "yellow";
    } else {
        color = "light_gray";
    }

    return string_format( _( "Catastrophic Failure Chance: <color_%s>%2.2f%%</color>" ), color,
                          chance );
}

namespace
{

void append_recipe_availability_warnings( std::ostringstream &oss, const recipe &recp,
        const availability &avail )
{
    const bool can_craft_this = avail.can_craft;
    if( can_craft_this && avail.would_use_rotten ) {
        oss << _( "<color_red>Will use rotten ingredients</color>\n" );
    }
    if( can_craft_this && avail.would_use_favorite ) {
        oss << _( "<color_red>Will use favorited ingredients</color>\n" );
    }
    const bool too_complex = recp.deduped_requirements().is_too_complex();
    if( can_craft_this && too_complex ) {
        oss << _( "Due to the complex overlapping requirements, this "
                  "recipe <color_yellow>may appear to be craftable "
                  "when it is not</color>.\n" );
    }
    std::string reason;
    const bool npc_cant = !( avail.crafter.world() != nullptr &&
                             avail.crafter.world()->controls() != nullptr ?
                             avail.crafter.world()->controls()->controlled( avail.crafter ) :
                             avail.crafter.has_native_player_control() ) &&
                          !recp.npc_can_craft( reason ) && !avail.inv_override;
    if( !can_craft_this && avail.apparently_craftable && !recp.is_nested() && !npc_cant ) {
        oss << _( "<color_red>Cannot be crafted because the same item is needed "
                  "for multiple components.</color>\n" );
    }
    if( !can_craft_this && npc_cant ) {
        oss << colorize( reason, c_red ) << "\n";
    }

    const bool disp_prof_msg = avail.has_proficiencies && !recp.is_nested();
    const float time_maluses = avail.get_proficiency_time_maluses();
    const float max_time_malus = avail.get_max_proficiency_time_maluses();
    const float skill_maluses = avail.get_proficiency_skill_maluses();
    const float max_skill_malus = avail.get_max_proficiency_skill_maluses();
    if( disp_prof_msg && time_maluses < max_time_malus && skill_maluses < max_skill_malus ) {
        oss << string_format( _( "<color_green>This recipe will be %.2fx faster than normal, "
                                 "and your effective skill will be %.2f levels higher than normal, because of "
                                 "the proficiencies the crafter has.</color>\n" ),
                              max_time_malus / time_maluses, max_skill_malus - skill_maluses );
    } else if( disp_prof_msg && time_maluses < max_time_malus ) {
        oss << string_format( _( "<color_green>This recipe will be %.2fx faster than normal, "
                                 "because of the proficiencies the crafter has.</color>\n" ), max_time_malus / time_maluses );
    } else if( disp_prof_msg && skill_maluses < max_skill_malus ) {
        oss << string_format(
                _( "<color_green>Your effective skill will be %.2f levels higher than normal, "
                   "because of the proficiencies the crafter has.</color>\n" ), max_skill_malus - skill_maluses );
    }
    if( !can_craft_this && !avail.has_proficiencies ) {
        oss << _( "<color_red>Cannot be crafted because the crafter lacks"
                  " the required proficiencies.</color>\n" );
    }
}

void append_recipe_memorization_sources( std::ostringstream &oss, const recipe &recp,
        const Character &guy, const temp_crafting_inventory &crafting_inv,
        const std::vector<Character *> &crafting_group )
{
    if( guy.knows_recipe( &recp ) ) {
        return;
    }
    oss << _( "Recipe not memorized yet\n" );
    const std::set<itype_id> books_with_recipe =
        ccb::domains::character::get_books_for_recipe( guy, crafting_inv, &recp );
    if( !books_with_recipe.empty() ) {
        const std::string enumerated_books = enumerate_as_string( books_with_recipe,
        []( const itype_id & type_id ) {
            return colorize( item::nname( type_id ), c_cyan );
        } );
        oss << string_format( _( "Written in: %s\n" ), enumerated_books );
    }
    std::vector<const Character *> knowing_helpers;
    for( const Character *helper : crafting_group ) {
        if( guy.getID() != helper->getID() && helper->knows_recipe( &recp ) ) {
            knowing_helpers.push_back( helper );
        }
    }
    if( !knowing_helpers.empty() ) {
        const std::string enumerated_helpers = enumerate_as_string( knowing_helpers,
        []( const Character * helper ) {
            const ccb::sim::WorldRuntime *const wr = helper->world();
            return colorize( ( wr != nullptr && wr->primary_character() != nullptr &&
                               helper == &wr->player() ) ? _( "You" ) :
                             helper->get_name(), c_cyan );
        } );
        oss << string_format( _( "Known by: %s\n" ), enumerated_helpers );
    }
}

} // namespace

std::vector<std::string> recipe_info(
    const recipe &recp,
    const availability &avail,
    Character &guy,
    std::string_view qry_comps,
    const int batch_size,
    const int fold_width,
    const nc_color &color,
    const std::vector<Character *> &crafting_group )
{
    std::ostringstream oss;
    oss << string_format( _( "Crafter: %s\n" ), guy.name_and_maybe_activity() );

    oss << string_format( _( "Primary skill: %s\n" ), recp.primary_skill_string( guy ) );
    if( !avail.crafter_has_primary_skill ) {
        if( recp.is_practice() ) {
            oss << _( "<color_red>Crafter cannot practice this because they "
                      "lack the theoretical knowledge for it.</color>\n" );
        } else {
            oss << _( "<color_red>Crafter cannot craft this because they "
                      "lack the theoretical knowledge to understand the recipe.</color>\n" );
        }
    }

    if( !recp.required_skills.empty() ) {
        oss << string_format( _( "Other skills: %s\n" ), recp.required_skills_string( guy ) );
    }

    const std::string req_profs = recp.required_proficiencies_string( &guy );
    if( !req_profs.empty() ) {
        oss << string_format( _( "Proficiencies Required: %s\n" ), req_profs );
    }
    const std::string used_profs = recp.used_proficiencies_string( &guy );
    if( !used_profs.empty() ) {
        oss << string_format( _( "Proficiencies Used: %s\n" ), used_profs );
    }
    const std::string missing_profs = recp.missing_proficiencies_string( &guy );
    if( !missing_profs.empty() ) {
        oss << string_format( _( "Proficiencies Missing: %s\n" ), missing_profs );
    }

    oss << craft_success_chance_string( recp, guy ) << "\n";
    oss << cata_fail_chance_string( recp, guy ) << "\n";

    if( !recp.is_nested() ) {
        const int expected_turns = ccb::domains::character::expected_time_to_craft( guy, recp, batch_size )
                                   / to_moves<int>( 1_turns );
        oss << string_format( _( "Time to complete: <color_cyan>%s</color>\n" ),
                              to_string( guy.world(), time_duration::from_turns( expected_turns ) ) );
    }

    const std::string batch_savings = recp.batch_savings_string();
    if( !batch_savings.empty() ) {
        oss << string_format( _( "Batch time savings: <color_cyan>%s</color>\n" ), batch_savings );
    }

    oss << string_format( _( "Activity level: <color_cyan>%s</color>\n" ),
                          display::activity_level_str( recp.exertion_level() ) );

    const int makes = recp.makes_amount();
    if( makes > 1 ) {
        oss << string_format( _( "Recipe makes: <color_cyan>%d</color>\n" ), makes );
    }

    oss << string_format( _( "Craftable in the dark?  <color_cyan>%s</color>\n" ),
                          recp.has_flag( "BLIND_EASY" ) ? _( "Easy" ) :
                          recp.has_flag( "BLIND_HARD" ) ? _( "Hard" ) :
                          _( "Impossible" ) );

    const temp_crafting_inventory &crafting_inv = avail.inv_override ? *avail.inv_override :
            guy.crafting_inventory();
    if( recp.result() ) {
        const int nearby_amount = crafting_inv.count_item( recp.result() );
        std::string nearby_string;
        if( nearby_amount == 0 ) {
            nearby_string = "<color_light_gray>0</color>";
        } else if( nearby_amount > 9000 ) {
            nearby_string = _( "<color_red>It's Over 9000!!!</color>" );
        } else {
            nearby_string = string_format( "<color_yellow>%d</color>", nearby_amount );
        }
        oss << string_format( _( "Nearby: %s\n" ), nearby_string );
    }

    append_recipe_availability_warnings( oss, recp, avail );

    if( recp.has_byproducts() ) {
        oss << _( "Byproducts:\n" );
        for( const std::pair<const itype_id, int> &bp : recp.get_byproducts() ) {
            const itype *t = item::find_type( bp.first );
            const int amount = bp.second * batch_size;
            if( t->count_by_charges() ) {
                oss << string_format( "> %s (%d)\n", t->nname( 1 ), amount );
            } else {
                oss << string_format( "> %d %s\n", amount,
                                      t->nname( static_cast<unsigned int>( amount ) ) );
            }
        }
    }

    std::vector<std::string> result = foldstring( oss.str(), fold_width );

    if( !recp.is_nested() ) {
        const requirement_data &req = recp.simple_requirements();
        const std::vector<std::string> tools = req.get_folded_tools_list(
                &guy, fold_width, color, crafting_inv, batch_size );
        const std::vector<std::string> comps = req.get_folded_components_list(
                &guy, fold_width, color, crafting_inv, recp.get_component_filter(), batch_size, qry_comps );
        result.insert( result.end(), tools.begin(), tools.end() );
        result.insert( result.end(), comps.begin(), comps.end() );
    }

    oss = std::ostringstream();
    append_recipe_memorization_sources( oss, recp, guy, crafting_inv, crafting_group );
    std::vector<std::string> tmp = foldstring( oss.str(), fold_width );
    result.insert( result.end(), tmp.begin(), tmp.end() );

    return result;
}

std::string practice_recipe_description( const recipe &recp,
        const Character &crafter )
{
    std::ostringstream oss;
    oss << recp.get_description( crafter ) << "\n\n";
    if( !recp.practice_data ) {
        return oss.str();
    }
    if( recp.practice_data->min_difficulty != recp.practice_data->max_difficulty ) {
        std::string txt = string_format( _( "Difficulty range: %d to %d" ),
                                         recp.practice_data->min_difficulty, recp.practice_data->max_difficulty );
        oss << txt << "\n";
    }
    if( recp.skill_used ) {
        const int player_skill_level = ccb::domains::character::get_all_skills( crafter ).get_skill_level(
                                           recp.skill_used );
        if( player_skill_level < recp.practice_data->min_difficulty ) {
            std::string txt = string_format(
                                  _( "The crafter does not possess the minimum <color_cyan>%s</color> skill level required to practice this." ),
                                  recp.skill_used->name() );
            txt = string_format( "<color_red>%s</color>", txt );
            oss << txt << "\n";
        }
        if( recp.practice_data->skill_limit != MAX_SKILL ) {
            std::string txt = string_format(
                                  _( "This practice action will not increase your <color_cyan>%s</color> skill above %d." ),
                                  recp.skill_used->name(), recp.practice_data->skill_limit );
            if( player_skill_level >= recp.practice_data->skill_limit ) {
                txt = string_format( "<color_brown>%s</color>", txt );
            }
            oss << txt << "\n";
        }
    }
    return oss.str();
}

std::string approx_craft_time( int turns )
{
    if( turns <= 0 ) {
        return _( "no time" );
    }
    const int min = turns / 60;
    const int hr = min / 60;

    if( min == 0 ) {
        return _( "under a minute" );
    }
    if( min < 5 ) {
        const int m = ( turns + 59 ) / 60;
        return string_format( n_gettext( "about %d minute", "about %d minutes", m ), m );
    }
    if( min < 30 ) {
        const int m = ( ( min + 4 ) / 5 ) * 5;
        return string_format( n_gettext( "about %d minute", "about %d minutes", m ), m );
    }
    if( min < 60 ) {
        const int m = ( ( min + 9 ) / 10 ) * 10;
        if( m >= 60 ) {
            return _( "about 1 hour" );
        }
        return string_format( n_gettext( "about %d minute", "about %d minutes", m ), m );
    }
    if( hr < 3 ) {
        const int total_q = ( min + 14 ) / 15;
        const int h = total_q / 4;
        const int q = total_q % 4;
        if( q == 0 ) {
            return string_format( n_gettext( "about %d hour", "about %d hours", h ), h );
        }
        if( q == 2 ) {
            return string_format( _( "about %d.5 hours" ), h );
        }
        return string_format( _( "about %d h %d min" ), h, q * 15 );
    }
    if( hr < 6 ) {
        const int half_h = ( min + 29 ) / 30;
        const int h = half_h / 2;
        if( half_h % 2 ) {
            return string_format( _( "about %d.5 hours" ), h );
        }
        return string_format( n_gettext( "about %d hour", "about %d hours", h ), h );
    }
    if( hr < 18 ) {
        const int h = ( min + 59 ) / 60;
        return string_format( n_gettext( "about %d hour", "about %d hours", h ), h );
    }
    if( hr < 48 ) {
        const int h = ( ( hr + 3 ) / 4 ) * 4;
        if( h <= 24 ) {
            return _( "about a day" );
        }
        return string_format( _( "about %d hours" ), h );
    }
    const int d = ( hr + 23 ) / 24;
    return string_format( n_gettext( "about %d day", "about %d days", d ), d );
}

nc_color activity_level_color( float exertion )
{
    if( exertion >= 6.0f ) {
        return c_red;
    } else if( exertion >= 4.0f ) {
        return c_yellow;
    } else if( exertion >= 2.0f ) {
        return c_light_gray;
    }
    return c_green;
}

const std::string &find_tool_group_name( const std::vector<tool_comp> &alts )
{
    static std::map<std::vector<itype_id>, std::string> cache;
    static bool built = false;
    static const std::string empty;
    if( !built ) {
        for( const auto &pair : requirement_data::all() ) {
            const requirement_data &rdata = pair.second;
            if( !rdata.has_display_name() ) {
                continue;
            }
            for( const auto &tg : rdata.get_tools() ) {
                std::vector<itype_id> ids;
                ids.reserve( tg.size() );
                for( const tool_comp &tc : tg ) {
                    ids.push_back( tc.type );
                }
                std::sort( ids.begin(), ids.end() );
                cache.try_emplace( std::move( ids ), rdata.display_name() );
            }
        }
        built = true;
    }
    std::vector<itype_id> ids;
    ids.reserve( alts.size() );
    for( const tool_comp &tc : alts ) {
        ids.push_back( tc.type );
    }
    std::sort( ids.begin(), ids.end() );
    auto it = cache.find( ids );
    return it != cache.end() ? it->second : empty;
}

#include "domains/character/char_chargen_ops.h"
#include "domains/character/char_progression_social_ops.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <list>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/addiction.h"
#include "domains/character/character.h"
#include "domains/systems/debug.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/map/mapsharing.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/npc/npc_types.h"

static const std::string flag_CHALLENGE( "CHALLENGE" );
static const std::string flag_CITY_START( "CITY_START" );
static const std::string flag_SECRET( "SECRET" );

static const flag_id json_flag_WET( "WET" );
static const flag_id json_flag_auto_wield( "auto_wield" );
static const flag_id json_flag_no_auto_equip( "no_auto_equip" );

static const trait_group::Trait_group_tag
Trait_group_NPC_starting_traits( "NPC_starting_traits" );

static const trait_id trait_SMELLY( "SMELLY" );
static const trait_id trait_WEAKSCENT( "WEAKSCENT" );
static const trait_id trait_XS( "XS" );
static const trait_id trait_XXXL( "XXXL" );

namespace ccb::domains::character
{

bool chargen_cities_enabled( const ccb::sim::WorldRuntime *world )
{
    WORLD *cur = world != nullptr ? world->current_world() : nullptr;
    if( cur == nullptr ) {
        const options_manager *const opts = world != nullptr ? world->options() : nullptr;
        return options_manager::has_option( opts, "CITY_SIZE" ) &&
               opts->get_option( "CITY_SIZE" ).getValue() != "0";
    }
    options_manager::options_container &wopts = cur->WORLD_OPTIONS;
    return wopts["CITY_SIZE"].getValue() != "0";
}

} // namespace ccb::domains::character

namespace
{

int stat_point_pool( const ccb::sim::WorldRuntime *world )
{
    return 4 * 8 + options_manager::get_option<int>( world != nullptr ? world->options() : nullptr,
            "INITIAL_STAT_POINTS" );
}

int stat_points_used( const Character &u )
{
    int used = 0;
    for( int stat : {
             u.get_str_base(), u.get_dex_base(), u.get_int_base(), u.get_per_base()
         } ) {
        used += character_creation_stat_cost( stat );
    }
    return used;
}

int trait_point_pool( const ccb::sim::WorldRuntime *world )
{
    return options_manager::get_option<int>( world != nullptr ? world->options() : nullptr,
            "INITIAL_TRAIT_POINTS" );
}

int trait_points_used( const Character &u )
{
    int used = 0;
    for( trait_id cur_trait : u.get_mutations( true ) ) {
        bool locked = ( u.world() != nullptr && u.world()->scenario() != nullptr &&
                        u.world()->scenario()->is_locked_trait( cur_trait ) ) ||
                      u.identity().prof->is_locked_trait( cur_trait );
        for( const profession *hobby : u.identity().hobbies ) {
            locked = locked || hobby->is_locked_trait( cur_trait );
        }
        if( locked ) {
            continue;
        }
        const mutation_branch &mdata = cur_trait.obj();
        used += mdata.points;
    }
    return used;
}

int skill_point_pool( const ccb::sim::WorldRuntime *world )
{
    return options_manager::get_option<int>( world != nullptr ? world->options() : nullptr,
            "INITIAL_SKILL_POINTS" );
}

int skill_points_used( const Character &u )
{
    const int scenario = ( u.world() != nullptr && u.world()->scenario() != nullptr ) ?
                         u.world()->scenario()->point_cost() : 0;
    const int profession_points = u.identity().prof->point_cost();
    int hobbies = 0;
    for( const profession *hobby : u.identity().hobbies ) {
        hobbies += hobby->point_cost();
    }
    int skills = 0;
    for( const Skill &sk : Skill::skills ) {
        const int skill_level = u.get_skill_level( sk.ident() );
        skills += character_creation_skill_cost( skill_level );
    }
    return scenario + profession_points + hobbies + skills;
}

} // namespace

int character_creation_stat_cost( int stat )
{
    return stat + std::max( 0, stat - HIGH_STAT );
}

int character_creation_skill_cost( int level )
{
    static constexpr std::array < int, 1 + MAX_SKILL > costs = {
        0, 1, 1, 2, 4, 6, 9, 12, 16, 20, 25
    };
    return costs.at( std::clamp( level, 0, MAX_SKILL ) );
}

point_pool_status::point_pool_status( const Character &u ):
    pure_stat_points( stat_point_pool( u.world() ) - stat_points_used( u ) ),
    pure_trait_points( trait_point_pool( u.world() ) - trait_points_used( u ) ),
    pure_skill_points( skill_point_pool( u.world() ) - skill_points_used( u ) ),
    stat_points_left( pure_stat_points + std::min( 0, pure_trait_points + std::min( 0,
                      pure_skill_points ) ) ),
    trait_points_left( pure_stat_points + pure_trait_points + std::min( 0, pure_skill_points ) ),
    skill_points_left( pure_stat_points + pure_trait_points + pure_skill_points )
{
}

int point_pool_status::one_pool_points_left() const
{
    return pure_stat_points + pure_trait_points + pure_skill_points;
}

int point_pool_status::spendable_points( pool_type pool ) const
{
    switch( pool ) {
        case pool_type::ONE_POOL:
            return one_pool_points_left();
        case pool_type::MULTI_POOL:
            return skill_points_left;
        case pool_type::FREEFORM:
        case pool_type::TRANSFER:
            return 0;
    }
    return 0;
}

bool point_pool_status::has_unspent_points() const
{
    return one_pool_points_left() > 0;
}

point_pool_error point_pool_status::get_error( pool_type pool ) const
{
    if( pool == pool_type::ONE_POOL ) {
        return one_pool_points_left() < 0 ? point_pool_error::TOTAL : point_pool_error::NONE;
    }
    if( pool == pool_type::MULTI_POOL ) {
        if( skill_points_left < 0 ) {
            return point_pool_error::TOTAL;
        }
        if( trait_points_left < 0 ) {
            return point_pool_error::TRAIT;
        }
        if( stat_points_left < 0 ) {
            return point_pool_error::STAT;
        }
    }
    return point_pool_error::NONE;
}

bool point_pool_status::is_valid( pool_type pool ) const
{
    return get_error( pool ) == point_pool_error::NONE;
}

std::vector<pool_type> allowed_point_pools( const std::string &world_option )
{
    if( world_option == "any" ) {
        return { pool_type::FREEFORM, pool_type::MULTI_POOL, pool_type::ONE_POOL };
    }
    if( world_option == "multi_pool" ) {
        return { pool_type::MULTI_POOL };
    }
    return { pool_type::FREEFORM };
}

int character_creation_stat_max( pool_type pool )
{
    return legacy_point_pool( pool ) ? CHARACTER_CREATOR_LEGACY_STAT_MAX : CHARACTER_STAT_MAX;
}

int character_creation_adjust_skill( pool_type pool, int level, int change )
{
    if( change == 0 ) {
        return level;
    }
    int result = level + ( change > 0 ? 1 : -1 );
    if( legacy_point_pool( pool ) ) {
        if( change > 0 && level == 0 ) {
            result = 2;
        } else if( change < 0 && level == 2 ) {
            result = 0;
        }
    }
    return std::clamp( result, MIN_SKILL, MAX_SKILL );
}

int character_creation_normalize_skill( pool_type pool, int level )
{
    const int clamped = std::clamp( level, MIN_SKILL, MAX_SKILL );
    return legacy_point_pool( pool ) && clamped == 1 ? 2 : clamped;
}

bool character_creation_trait_limit_allows( int selected_points, int added_points, int maximum )
{
    return selected_points + added_points <= maximum;
}

void ccb::domains::character::toggle_trait_deps( Character &char_self, const trait_id &tr,
        const std::string &variant )
{
    static const int depth_max = 10;
    const mutation_branch &mdata = tr.obj();
    if( mdata.category.empty() || mdata.startingtrait ) {
        char_self.toggle_trait( tr, variant );
    } else if( !char_self.has_trait( tr ) ) {
        int rc = 0;
        while( !char_self.has_trait( tr ) && rc < depth_max ) {
            const mutation_variant *chosen_var = variant.empty() ? nullptr : tr->variant( variant );
            char_self.mutate_towards( tr, chosen_var );
            rc++;
        }
    } else if( char_self.has_trait( tr ) ) {
        for( const auto &addition : ccb::domains::character::get_addition_traits( char_self, tr ) ) {
            char_self.unset_mutation( addition );
        }
        for( const auto &lower : ccb::domains::character::get_lower_traits( char_self, tr ) ) {
            char_self.unset_mutation( lower );
        }
        char_self.unset_mutation( tr );
    }
    ccb::domains::character::calc_mutation_levels( char_self );
}

void ccb::domains::character::pick_name( Character &char_self, bool bUseDefault )
{
    const bool is_u = char_self.world() != nullptr &&
                      char_self.world()->primary_character() == &char_self;
    const options_manager *const opts = char_self.world() != nullptr ? char_self.world()->options() :
                                        nullptr;
    if( bUseDefault &&
        !options_manager::get_option<std::string>( opts, "DEF_CHAR_NAME" ).empty() && is_u ) {
        char_self.identity().name = options_manager::get_option<std::string>( opts, "DEF_CHAR_NAME" );
    } else {
        char_self.identity().name = SNIPPET.expand( char_self.get_gender() ? "<male_full_name>" :
                                    "<female_full_name>", char_self.world() );
    }
}

namespace
{

void balance_random_chargen_points( Character &who, int max_trait_points, int &num_btraits )
{
    for( int loops = 0; loops <= 100000; loops++ ) {
        point_pool_status p( who );
        const bool is_valid = p.stat_points_left >= 0 && p.trait_points_left >= 0 &&
                              p.skill_points_left >= 0;
        if( is_valid && ccb::sim::random::range( who.world(),  -3, 20 ) <= p.skill_points_left ) {
            break;
        }
        if( num_btraits < max_trait_points && ccb::sim::random::chance( who.world(),  3 ) ) {
            trait_id rn;
            int tries = 0;
            do {
                rn = ccb::domains::character::random_bad_trait( who );
                tries++;
            } while( ( who.has_trait( rn ) || num_btraits - rn->points > max_trait_points ) &&
                     tries < 5 );

            if( tries < 5 && !ccb::domains::character::has_conflicting_trait( who, rn ) ) {
                ccb::domains::character::toggle_trait_deps( who, rn );
                num_btraits -= rn->points;
            }
        } else {
            switch( ccb::sim::random::range( who.world(),  1, 4 ) ) {
                case 1:
                    if( who.get_str_base() > 5 ) {
                        who.set_str_base( who.get_str_base() - 1 );
                    }
                    break;
                case 2:
                    if( who.get_dex_base() > 5 ) {
                        who.set_dex_base( who.get_dex_base() - 1 );
                    }
                    break;
                case 3:
                    if( who.get_int_base() > 5 ) {
                        who.set_int_base( who.get_int_base() - 1 );
                    }
                    break;
                case 4:
                    if( who.get_per_base() > 5 ) {
                        who.set_per_base( who.get_per_base() - 1 );
                    }
                    break;
            }
        }
    }
}

void spend_random_chargen_points( Character &who, int max_trait_points, int &num_gtraits )
{
    for( int loops = 0;
         point_pool_status( who ).has_unspent_points() && loops <= 100000;
         loops++ ) {
        point_pool_status p( who );
        const bool allow_stats = p.stat_points_left > 0;
        const bool allow_traits = p.trait_points_left > 0 && num_gtraits < max_trait_points;
        switch( ccb::sim::random::range( who.world(),  1, 9 ) ) {
            case 1:
            case 2:
            case 3:
            case 4:
                if( allow_traits ) {
                    const trait_id rn = ccb::domains::character::random_good_trait( who );
                    const mutation_branch &mdata = rn.obj();
                    if( !who.has_trait( rn ) && p.trait_points_left >= mdata.points &&
                        num_gtraits + mdata.points <= max_trait_points &&
                        !ccb::domains::character::has_conflicting_trait( who, rn ) ) {
                        ccb::domains::character::toggle_trait_deps( who, rn );
                        num_gtraits += mdata.points;
                    }
                    break;
                }
                [[fallthrough]];
            case 5:
                if( allow_stats ) {
                    switch( ccb::sim::random::range( who.world(),  1, 4 ) ) {
                        case 1:
                            who.set_str_base( who.get_str_base() + 1 );
                            break;
                        case 2:
                            who.set_dex_base( who.get_dex_base() + 1 );
                            break;
                        case 3:
                            who.set_int_base( who.get_int_base() + 1 );
                            break;
                        case 4:
                            who.set_per_base( who.get_per_base() + 1 );
                            break;
                    }
                    break;
                }
                [[fallthrough]];
            case 6:
            case 7:
            case 8:
            case 9: {
                const skill_id aSkill = Skill::random_skill( who.world() );
                const int level = who.get_skill_level( aSkill );
                if( level < p.skill_points_left && level < MAX_SKILL && loops > 10000 ) {
                    who.set_skill_level( aSkill, ( level == 0 ? 2 : level + 1 ) );
                }
                break;
            }
        }
    }
}

} // namespace

void Character::randomize( const bool random_scenario, bool play_now )
{
    const int max_trait_points = options_manager::get_option<int>(
                                     world() != nullptr ? world()->options() : nullptr,
                                     "MAX_TRAIT_POINTS" );
    reset_for_chargen();

    const bool gender_selection = ccb::sim::random::chance( world(),  2 );
    set_gender( gender_selection, false );
    if( world() != nullptr ) {
        world()->transient_state().chargen_outfit_gender =
            ccb::sim::random::chance( world(), 10 ) ? !gender_selection : gender_selection;
    }

    if( !MAP_SHARING::isSharing() ) {
        play_now ? ccb::domains::character::pick_name( *this ) :
        ccb::domains::character::pick_name( *this, true );
    } else {
        identity_.name = MAP_SHARING::getUsername();
    }
    ccb::domains::character::randomize_height( *this );
    ccb::domains::character::randomize_blood( *this );
    ccb::domains::character::randomize_heartrate( *this );

    const bool cities_on = ccb::domains::character::chargen_cities_enabled( world() );
    if( random_scenario ) {
        std::vector<const scenario *> scenarios;
        for( const scenario &scen : scenario::get_all() ) {
            if( !scen.has_flag( flag_CHALLENGE ) && !scen.scen_is_blacklisted() &&
                ( !scen.has_flag( flag_CITY_START ) || cities_on ) && scen.can_pick().success() ) {
                scenarios.emplace_back( &scen );
            }
        }
        const scenario *selected_scenario = random_entry( world(),  scenarios );
        if( selected_scenario && world() != nullptr ) {
            world()->assign_scenario( selected_scenario );
        } else {
            debugmsg( "Failed randomizing scenario - no entries matching requirements." );
        }
    }

    const scenario *scenario_from = ( !uses_npc_chargen_tables() && world() != nullptr &&
                                      world()->scenario() != nullptr ) ? world()->scenario() :
                                    scenario::generic();
    identity_.prof = scenario_from->weighted_random_profession( uses_npc_chargen_tables(), world() );
    identity_.play_name_suffix = identity_.prof->gender_appropriate_name( get_gender() );
    ccb::domains::character::zero_all_skills( *this );

    identity_.init_age = ccb::sim::random::range( world(),  this->identity().prof->age_lower,
                         this->identity().prof->age_upper );
    if( identity_.init_age < NPC_RAND_AGE_MIN ) {
        identity_.init_age = NPC_RAND_AGE_MIN;
    }

    identity_.start_outskirts = true;
    identity_.starting_city = std::nullopt;
    identity_.world_origin = std::nullopt;
    identity_.random_start_location = true;

    set_str_base( ccb::sim::random::range( world(),  6, HIGH_STAT - 2 ) );
    set_dex_base( ccb::sim::random::range( world(),  6, HIGH_STAT - 2 ) );
    set_int_base( ccb::sim::random::range( world(),  6, HIGH_STAT - 2 ) );
    set_per_base( ccb::sim::random::range( world(),  6, HIGH_STAT - 2 ) );

    set_body();
    ccb::domains::character::randomize_hobbies( *this );
    if( uses_npc_chargen_tables() ) {
        const trait_id background = identity_.prof->pick_background( world() );
        if( !background.is_empty() ) {
            set_mutation( background );
        }
    }

    int num_gtraits = 0;
    int num_btraits = 0;
    ccb::domains::character::add_traits( *this );
    for( const trait_id &mut : get_mutations() ) {
        const mutation_branch &mut_info = mut.obj();
        if( mut_info.profession ) {
            continue;
        }
        if( mut_info.points >= 0 ) {
            num_gtraits += mut_info.points;
        } else {
            num_btraits -= mut_info.points;
        }
    }

    balance_random_chargen_points( *this, max_trait_points, num_btraits );
    spend_random_chargen_points( *this, max_trait_points, num_gtraits );

    ccb::domains::character::randomize_cosmetics( *this );
    ccb::domains::character::reset_cardio_acc( *this );

    if( uses_npc_chargen_tables() ) {
        for( const trait_and_var &cur : trait_group::traits_from( Trait_group_NPC_starting_traits,
                world() ) ) {
            if( !ccb::domains::character::has_conflicting_trait( *this, cur.trait ) ) {
                set_mutation( cur.trait, cur.trait->variant( cur.variant ) );
            }
        }
        finalize_random_npc_setup();
        ccb::domains::character::add_profession_items( *this );
    }
}

void ccb::domains::character::add_profession_items( Character &char_self, bool identify_books )
{
    if( char_self.identity().prof->is_hobby() ) {
        return;
    }

    const bool outfit_gender = char_self.world() != nullptr
                               ? char_self.world()->transient_state().chargen_outfit_gender
                               : !char_self.get_gender() ? false : true;
    std::list<item> prof_items = char_self.identity().prof->items(
                                     outfit_gender,
                                     char_self.get_mutations(),
                                     char_self.world() );
    std::list<item> try_adding_again;

    auto attempt_add_items = [&char_self, identify_books]( std::list<item> &items_in,
    std::list<item> &failed_to_add ) {
        for( item &it : items_in ) {
            if( it.has_flag( json_flag_WET ) ) {
                it.active = true;
                it.item_counter = 450;
            }

            item_location success;
            item *wield_or_wear = nullptr;
            if( it.has_flag( json_flag_no_auto_equip ) ) {
                it.unset_flag( json_flag_no_auto_equip );
                success = char_self.try_add( it, nullptr, nullptr, false );
            } else if( it.has_flag( json_flag_auto_wield ) ) {
                it.unset_flag( json_flag_auto_wield );
                if( !char_self.has_wield_conflicts( it ) ) {
                    char_self.wield( it );
                    wield_or_wear = &it;
                    success = item_location( char_self, wield_or_wear );
                } else {
                    success = char_self.try_add( it, nullptr, nullptr, false );
                }
            } else if( it.is_armor() ) {
                if( char_self.can_wear( it ).success() ) {
                    char_self.wear_item( it, false, false );
                    wield_or_wear = &it;
                    success = item_location( char_self, wield_or_wear );
                } else {
                    success = char_self.try_add( it, nullptr, nullptr, false );
                }
            } else {
                success = char_self.try_add( it, nullptr, nullptr, false );
            }

            if( it.is_book() && identify_books && !char_self.uses_npc_chargen_tables() ) {
                char_self.identify( it );
            }

            if( !success ) {
                failed_to_add.emplace_back( it );
            }
        }
    };

    attempt_add_items( prof_items, try_adding_again );
    if( !try_adding_again.empty() ) {
        prof_items.clear();
        attempt_add_items( try_adding_again, prof_items );
        if( prof_items.size() == 1 ) {
            item last_item = prof_items.front();
            if( !char_self.has_wield_conflicts( last_item ) ) {
                const bool success_wield = char_self.wield( last_item );
                if( success_wield ) {
                    prof_items.pop_front();
                }
            }
        }
    }

    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}

void ccb::domains::character::randomize_hobbies( Character &char_self )
{
    char_self.identity().hobbies.clear();
    std::vector<profession_id> choices = ( char_self.world() != nullptr &&
                                           char_self.world()->scenario() != nullptr ) ?
                                         char_self.world()->scenario()->permitted_hobbies( char_self.uses_npc_chargen_tables() ) :
                                         std::vector<profession_id> {};
    choices.erase( std::remove_if( choices.begin(), choices.end(),
    [&char_self]( const string_id<profession> &hobby ) {
        return !char_self.identity().prof->allows_hobby( hobby );
    } ), choices.end() );
    if( choices.empty() ) {
        debugmsg( "Why would you blacklist all hobbies?" );
        choices = profession::get_all_hobbies();
    }

    const int random = ccb::sim::random::range( char_self.world(),  0, 5 );

    if( random >= 1 ) {
        ccb::domains::character::add_random_hobby( char_self, choices );
    }
    if( random >= 3 ) {
        ccb::domains::character::add_random_hobby( char_self, choices );
    }
    if( random >= 5 ) {
        ccb::domains::character::add_random_hobby( char_self, choices );
    }
}

void ccb::domains::character::add_random_hobby( Character &char_self,
        std::vector<profession_id> &choices )
{
    if( choices.empty() ) {
        return;
    }

    const profession_id hobby = random_entry_removed( char_self.world(),  choices );
    char_self.identity().hobbies.insert( &*hobby );

    for( const trait_and_var &cur : hobby->get_locked_traits() ) {
        char_self.toggle_trait( cur.trait );
    }
}

void Character::initialize( bool learn_recipes )
{
    ccb::domains::character::recalc_hp( *this );

    if( has_trait( trait_SMELLY ) ) {
        body_state_.scent = 800;
    }
    if( has_trait( trait_WEAKSCENT ) ) {
        body_state_.scent = 300;
    }

    set_wielded_item( item() );

    for( const profession::StartingSkill &e : identity_.prof->skills() ) {
        ccb::domains::character::mod_skill_level( *this, e.first, e.second );
    }

    ccb::domains::character::set_skills_from_hobbies( *this );

    identity_.cash = identity_.prof->starting_cash().value_or( ccb::sim::random::range( world(),
                     -200000, 200000 ) );

    ccb::domains::character::randomize_heartrate( *this );

    set_stored_kcal( get_healthy_kcal() );
    if( has_trait( trait_XS ) ) {
        set_stored_kcal( std::floor( get_stored_kcal() / 5 ) );
    }
    if( has_trait( trait_XXXL ) ) {
        set_stored_kcal( std::floor( get_stored_kcal() * 5 ) );
    }

    if( learn_recipes ) {
        for( const auto &e : recipe_dict ) {
            const recipe &r = e.second;
            if( !r.is_practice() && !r.has_flag( flag_SECRET ) && !knows_recipe( &r ) &&
                ccb::domains::character::has_recipe_requirements( *this,  r ) ) {
                learn_recipe( &r );
            }
        }
    }

    const std::vector<addiction> prof_addictions = identity_.prof->addictions();
    for( const addiction &iter : prof_addictions ) {
        metabolism_.addictions.push_back( iter );
    }

    for( const profession *profession : identity_.hobbies ) {
        const std::vector<addiction> hobby_addictions = profession->addictions();
        for( const addiction &iter : hobby_addictions ) {
            metabolism_.addictions.push_back( iter );
        }
    }

    for( const bionic_id &bio : identity_.prof->CBMs() ) {
        add_bionic( bio );
    }

    ccb::domains::character::set_bionics_from_hobbies( *this );
    set_power_level( get_max_power_level() );

    for( const proficiency_id &pri : identity_.prof->proficiencies() ) {
        add_proficiency( pri );
    }

    for( const recipe_id &id : identity_.prof->recipes() ) {
        const recipe &r = recipe_dictionary::get_craft( id->result() );
        learn_recipe( &r );
    }

    identity_.prof->learn_spells( *this );

    for( const profession *profession : identity_.hobbies ) {
        profession->learn_spells( *this );
    }

    ccb::domains::character::set_proficiencies_from_hobbies( *this );
    ccb::domains::character::set_recipes_from_hobbies( *this );

    for( const trait_id &mut : get_mutations() ) {
        const mutation_branch &branch = mut.obj();
        if( branch.starts_active ) {
            body_state_.cached_mutations[mut].powered = true;
        }
    }
    body_state_.trait_flag_cache.clear();

    ccb::domains::character::apply_persistent_morale( *this );
    ccb::domains::character::reset_cardio_acc( *this );

    ccb::domains::character::recalc_speed_bonus( *this );
}

std::vector<trait_id> ccb::domains::character::get_base_traits( const Character &char_self )
{
    return std::vector<trait_id>( char_self.body_state().my_traits.begin(),
                                  char_self.body_state().my_traits.end() );
}

void ccb::domains::character::add_traits( Character &char_self )
{
    for( const trait_and_var &tr : char_self.identity().prof->get_locked_traits() ) {
        if( !char_self.has_trait( tr.trait ) ) {
            ccb::domains::character::toggle_trait_deps( char_self, tr.trait );
        }
    }
    if( char_self.world() != nullptr && char_self.world()->scenario() != nullptr ) {
        for( const trait_id &tr : char_self.world()->scenario()->get_locked_traits() ) {
            if( !char_self.has_trait( tr ) ) {
                ccb::domains::character::toggle_trait_deps( char_self, tr );
            }
        }
    }
}

trait_id ccb::domains::character::random_good_trait( Character &char_self )
{
    return ccb::domains::character::get_random_trait( char_self,
    [&char_self]( const mutation_branch & mb ) {
        return mb.points > 0 && ( mb.chargen_allow_npc || !char_self.uses_npc_chargen_tables() );
    } );
}

trait_id ccb::domains::character::random_bad_trait( Character &char_self )
{
    return ccb::domains::character::get_random_trait( char_self,
    [&char_self]( const mutation_branch & mb ) {
        return mb.points < 0 &&
               ( ( char_self.uses_npc_chargen_tables() && mb.chargen_allow_npc ) ||
                 ( !char_self.uses_npc_chargen_tables() && mb.random_start_allowed ) );
    } );
}

trait_id ccb::domains::character::get_random_trait( Character &char_self,
        const std::function<bool( const mutation_branch & )> &func )
{
    std::vector<trait_id> vTraits;
    const scenario *scen = char_self.world() != nullptr ? char_self.world()->scenario() : nullptr;

    for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
        if( func( traits_iter ) && ( scen == nullptr || scen->traitquery( traits_iter.id ) ) ) {
            vTraits.push_back( traits_iter.id );
        }
    }

    return random_entry( char_self.world(),  vTraits );
}

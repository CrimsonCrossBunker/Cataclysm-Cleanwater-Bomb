#include "domains/character/character_action_guard.h"
#include "domains/items/item_consumption.h"
#include "domains/character/consumption_internal.h"
#include "activities/player_activity.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/items/contents_change_handler.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/player_session_state.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/items/pickup.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
static const bionic_id bio_syringe( "bio_syringe" );
static const character_modifier_id character_modifier_liquid_consume_mod( "liquid_consume_mod" );
static const character_modifier_id character_modifier_solid_consume_mod( "solid_consume_mod" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const item_category_id item_category_chems( "chems" );
static const itype_id itype_apparatus( "apparatus" );
static const itype_id itype_dab_pen_on( "dab_pen_on" );
static const itype_id itype_syringe( "syringe" );
static const json_character_flag json_flag_HERBIVORE_DIET( "HERBIVORE_DIET" );
static const json_character_flag json_flag_IMMUNE_SPOIL( "IMMUNE_SPOIL" );
static const json_character_flag json_flag_SKIP_HEALTH( "SKIP_HEALTH" );
static const mtype_id mon_player_blob( "mon_player_blob" );
static const skill_id skill_cooking( "cooking" );
static const skill_id skill_survival( "survival" );
static const trait_id trait_ALCMET( "ALCMET" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_RUMINANT( "RUMINANT" );
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );
static const trait_id trait_THRESH_PLANT( "THRESH_PLANT" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );
static const vitamin_id vitamin_ethanol( "ethanol" );

namespace consumption_detail
{
const std::array<vitamin_id, 5> &carnivore_blacklist()
{
    static const vitamin_id vitamin_veggy_allergen( "veggy_allergen" );
    static const vitamin_id vitamin_fruit_allergen( "fruit_allergen" );
    static const vitamin_id vitamin_wheat_allergen( "wheat_allergen" );
    static const vitamin_id vitamin_nut_allergen( "nut_allergen" );
    static const vitamin_id vitamin_bread_allergen( "bread_allergen" );
    static const std::array<vitamin_id, 5> list {{
            vitamin_veggy_allergen, vitamin_fruit_allergen,
            vitamin_wheat_allergen, vitamin_nut_allergen,
            vitamin_bread_allergen
        }};
    return list;
}

const std::array<vitamin_id, 2> &herbivore_blacklist()
{
    static const vitamin_id vitamin_meat_allergen( "meat_allergen" );
    static const vitamin_id vitamin_egg_allergen( "egg_allergen" );
    static const std::array<vitamin_id, 2> list {{
            vitamin_meat_allergen, vitamin_egg_allergen
        }};
    return list;
}
} // namespace consumption_detail

// Used when determining stomach fullness from eating.
double ccb::domains::character::compute_effective_food_volume_ratio( const Character &char_self,
        const item &food )
{
    const nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( char_self,
                                     food );
    units::mass food_weight = ( food.weight() / std::max( 1, food.count() ) );
    double ratio = 1.0f;
    if( units::to_gram( food_weight ) != 0 ) {
        ratio = std::max( static_cast<double>( food_nutrients.kcal() ) / units::to_gram( food_weight ),
                          1.0 );
        if( ratio > 3.0f ) {
            ratio = std::sqrt( 3 * ratio );
        }
    }
    return ratio;
}

// Separate the water volume from the food, as that gets absorbed and used as water.
// If the remaining dry volume of the food is less dense than water, crunch it down to a density equal to water.
// These maths are made easier by the fact that 1 g = 1 mL. Thanks, metric system.
std::pair<units::volume, units::volume> ccb::domains::character::masticated_volume(
    const Character & /*char_self*/, const item &food )
{
    units::volume water_vol = food.get_comestible()->quench * 5_ml;
    units::mass water_weight = units::from_gram( units::to_milliliter( water_vol ) );
    // handle the division by zero exception when the food count is 0 with std::max()
    units::mass food_dry_weight = food.weight() / std::max( 1, food.count() ) - water_weight;
    units::volume food_dry_volume = food.volume() / std::max( 1, food.count() ) - water_vol;

    // Should not return minus volume.
    if( units::to_milliliter( food_dry_volume ) <= 0 ) {
        return { water_vol, 0_ml };
    }

    if( units::to_gram( food_dry_weight ) > 0 &&
        units::to_gram( food_dry_weight ) < units::to_milliliter( food_dry_volume ) ) {
        food_dry_volume = units::from_milliliter( units::to_gram( food_dry_weight ) );
    }

    return { water_vol, food_dry_volume };
}

// Used when displaying effective food satiation values.
int ccb::domains::character::compute_calories_per_effective_volume( const Character &char_self,
        const item &food,
        const nutrients *nutrient /* = nullptr */ )
{
    /* Understanding how Calories Per Effective Volume are calculated requires a dive into the
    stomach fullness source code. Look at issue #44365*/
    int kcalories;
    if( nutrient ) {
        // if given the optional nutrient argument, we will compute kcal based on that. ( Crafting menu ).
        kcalories = nutrient->kcal();
    } else {
        kcalories = ccb::domains::character::compute_effective_nutrients( char_self,  food ).kcal();
    }
    if( kcalories == 0 ) {
        // Quick bail out if it does not cotain any energy.
        return 0;
    }
    units::volume water_volume = ccb::domains::character::masticated_volume( char_self,  food ).first;
    units::volume dry_volume = ccb::domains::character::masticated_volume( char_self,  food ).second;
    // Water is digested more quickly than solid mass, see get_digest_rates().
    // stomach_ratio is 0.278 for a default character, will be higher for mutants.
    const double stomach_ratio = char_self.metabolism().stomach.capacity( char_self ) /
                                 ( 36.000 * 250_ml );
    water_volume *= stomach_ratio;
    const double energy_density_ratio = ccb::domains::character::compute_effective_food_volume_ratio(
                                            char_self,  food );
    dry_volume *= energy_density_ratio;
    const int effective_volume = dry_volume.value() + water_volume.value();
    if( effective_volume == 0 ) {
        return 2000;
    }
    return std::round( kcalories * 1000 / effective_volume );
}

static void activate_consume_eocs( Character &you, item &target )
{
    const islot_comestible &comest = *target.get_comestible();
    ccb::sim::scripting::active_domain_script_port( you.world() ).invoke_item_consumption_handler(
        target.typeId().str(), comest.lua_platform_mod,
        comest.lua_platform_consume_handler, you, target );
}

namespace
{
void apply_hibernation_and_slimespawner_effects( Character &char_self,
        const islot_comestible &comest, int nutr )
{
    const bool hibernate = char_self.has_active_mutation( trait_HIBERNATE );
    if( hibernate ) {
        if( ( nutr > 0 && char_self.get_hunger() < -60 ) || ( comest.quench > 0 &&
                char_self.get_thirst() < -60 ) ) {
            // Tell the player what's going on
            char_self.add_msg_if_player( _( "You gorge yourself, preparing to hibernate." ) );
            if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                // 50% chance of the food tiring you
                char_self.mod_sleepiness( nutr );
            }
        }
        if( ( nutr > 0 && char_self.get_hunger() < -200 ) || ( comest.quench > 0 &&
                char_self.get_thirst() < -200 ) ) {
            // Hibernation should cut burn to 60/day
            char_self.add_msg_if_player(
                _( "You feel stocked for a day or two.  Got your bed all ready and secured?" ) );
            if( ccb::sim::random::chance( char_self.world(),  2 ) ) {
                // And another 50%, intended cumulative
                char_self.mod_sleepiness( nutr );
            }
        }

        if( ( nutr > 0 && char_self.get_hunger() < -400 ) || ( comest.quench > 0 &&
                char_self.get_thirst() < -400 ) ) {
            char_self.add_msg_if_player(
                _( "Mmm.  You can still fit some more in… but maybe you should get comfortable and sleep." ) );
            if( !ccb::sim::random::chance( char_self.world(),  3 ) ) {
                // Third check, this one at 66%
                char_self.mod_sleepiness( nutr );
            }
        }
        if( ( nutr > 0 && char_self.get_hunger() < -600 ) || ( comest.quench > 0 &&
                char_self.get_thirst() < -600 ) ) {
            char_self.add_msg_if_player( _( "That filled a hole!  Time for bed…" ) );
            // At this point, you're done.  Schlaf gut.
            char_self.mod_sleepiness( nutr );
        }
    }
    // Moved here and changed a bit - it was too complex
    // Incredibly minor stuff like this shouldn't require complexity
    if( char_self.has_trait( trait_SLIMESPAWNER ) &&
        ( char_self.get_healthy_kcal() < char_self.get_stored_kcal() + 4000 &&
          char_self.get_thirst() - char_self.metabolism().stomach.get_water() / 5_ml < -20 ) &&
        char_self.get_thirst() < 40 ) {
        char_self.add_msg_if_player( m_mixed,
                                     _( "You feel as though you're going to split open!  In a good way?" ) );
        char_self.mod_pain( 5 );
        int numslime = 1;
        ccb::sim::WorldRuntime *const wr = char_self.world();
        if( wr != nullptr && wr->active_map_context() != nullptr ) {
            const tripoint_bub_ms spawn_pos = char_self.pos_bub( wr->current_map() );
            for( int i = 0; i < numslime; i++ ) {
                if( monster *const slime = ccb::domains::game::place_critter_around(
                                               *wr, mon_player_blob, spawn_pos, 1 ) ) {
                    slime->friendly = -1;
                }
            }
        }
        char_self.mod_hunger( 40 );
        char_self.mod_thirst( 40 );
        //~ slimespawns have *small voices* which may be the Nice equivalent
        //~ of the Rat King's ALL CAPS invective.  Probably shared-brain telepathy.
        char_self.add_msg_if_player( m_good, _( "hey, you look like me!  let's work together!" ) );
    }
}
} // namespace

bool ccb::domains::character::consume_effects( Character &char_self,  item &food )
{
    if( !food.is_comestible() ) {
        debugmsg( "called Character::consume_effects with non-comestible" );
        return false;
    }

    if( char_self.has_trait( trait_THRESH_PLANT ) && food.type->can_use( "PLANTBLECH" ) ) {
        // Was used to cap nutrition and thirst, but no longer does this
        return false;
    }
    if( ( char_self.has_flag( json_flag_HERBIVORE_DIET ) || char_self.has_trait( trait_RUMINANT ) ) &&
        ccb::domains::items::has_any_vitamin( food,  consumption_detail::herbivore_blacklist() ) ) {
        // No good can come of this.
        return false;
    }

    const islot_comestible &comest = *food.get_comestible();

    // Rotten food causes health loss
    const float relative_rot = ccb::domains::items::get_relative_rot( food );
    if( relative_rot > 1.0f && !char_self.has_flag( json_flag_IMMUNE_SPOIL ) ) {
        const float rottedness = clamp( 2 * relative_rot - 2.0f, 0.1f, 1.0f );
        // ~-1 health per 1 nutrition at halfway-rotten-away, ~0 at "just got rotten"
        // But always round down
        int h_loss = -rottedness * comest.get_default_nutr();
        char_self.mod_daily_health( h_loss, -200 );
        add_msg_debug( debugmode::DF_FOOD, "%d health from %0.2f%% rotten food", h_loss, rottedness );
    }

    // Used in hibernation messages.
    const int nutr = ccb::domains::character::nutrition_for( char_self,  food );
    const bool skip_health = char_self.has_flag( json_flag_SKIP_HEALTH ) && comest.healthy < 0;
    // We can handle junk just fine
    if( !skip_health ) {
        ccb::domains::character::modify_health( char_self,  comest );
    }
    ccb::domains::character::modify_stimulation( char_self,  comest );
    ccb::domains::character::modify_sensitive( char_self,  comest );
    ccb::domains::character::modify_sleepiness( char_self,  comest );
    ccb::domains::character::modify_addiction( char_self,  comest );
    ccb::domains::character::modify_morale( char_self,  food, nutr );

    apply_hibernation_and_slimespawner_effects( char_self, comest, nutr );

    nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( char_self,  food );
    const units::volume water_vol = ccb::domains::character::masticated_volume( char_self,
                                    food ).first;
    units::volume food_vol = ccb::domains::character::masticated_volume( char_self,  food ).second;
    if( food.count() == 0 ) {
        debugmsg( "Tried to eat food with count of zero." );
        return false;
    }
    units::mass food_weight = ( food.weight() / food.count() );
    const double ratio = ccb::domains::character::compute_effective_food_volume_ratio( char_self,
                         food );
    food_summary ingested{
        water_vol,
        food_vol * ratio,
        food_nutrients
    };
    add_msg_debug( debugmode::DF_FOOD,
                   "Effective volume: %d (solid) %d (liquid)\n multiplier: %g calories: %d, weight: %d",
                   units::to_milliliter( ingested.solids ), units::to_milliliter( ingested.water ), ratio,
                   food_nutrients.kcal(), units::to_gram( food_weight ) );
    // Maybe move tapeworm to digestion
    if( char_self.has_effect( effect_tapeworm ) ) {
        ingested.nutr /= 2;
    }
    // to do: reduce nutrition by a factor of the amount of muscle to be rebuilt?
    activate_consume_eocs( char_self, food );

    if( char_self.has_trait( trait_ALCMET ) ) {
        // Metabolizing the booze improves the nutritional value; might not be
        // healthy, and still causes thirst problems, though.  Legacy path used
        // the drink's depressant strength; ~8.7 kcal per ml of ethanol matches
        // the old gain for a typical drink.
        const int ethanol_units = food_nutrients.get_vitamin( vitamin_ethanol );
        if( ethanol_units > 0 ) {
            char_self.metabolism().stomach.mod_nutr( -ethanol_units );
        }
    }

    // GET IN MAH BELLY!
    char_self.metabolism().stomach.ingest( ingested, calendar::now( char_self.world() ) );

    if( ingested.water < 0_ml ) {
        char_self.mod_thirst( -units::to_milliliter( ingested.water ) / 5 );
        if( comest.quench < -15 ) {
            char_self.add_msg_if_player( m_bad, _( "You feel thirstier than before you consumed that!" ) );
        }
    }

    // update speculative values
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->primary_character() != nullptr && &char_self == &wr->player() &&
        wr->primary_avatar() != nullptr ) {
        ccb::domains::character::add_ingested_kcal( wr->u(), ingested.nutr.calories / 1000 );
    }
    for( const auto &v : ingested.nutr.vitamins() ) {
        // update the estimated values for daily vitamins
        // actual vitamins happen during digestion
        char_self.metabolism().daily_vitamins[v.first].first += v.second;
    }

    return true;
}

bool ccb::domains::character::can_estimate_rot( const Character &char_self )
{
    return ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,
            skill_cooking ) >= 3 ||
           ccb::domains::character::get_greater_skill_or_knowledge_level( char_self,  skill_survival ) >= 4;
}

bool ccb::domains::character::can_consume_as_is( const Character & /*char_self*/, const item &it )
{
    if( it.is_comestible() ) {
        return !it.has_flag( flag_FROZEN ) || it.has_flag( flag_EDIBLE_FROZEN ) ||
               it.has_flag( flag_MELTS );
    }
    return false;
}

item &ccb::domains::character::get_consumable_from( const Character &char_self,  item &it )
{
    item *ret = nullptr;
    it.visit_items( [&]( item * it, item * ) {
        if( ccb::domains::character::can_consume_as_is( char_self,  *it ) ) {
            ret = it;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );

    if( ret != nullptr ) {
        return *ret;
    }

    return null_item_reference();
}

time_duration ccb::domains::character::get_consume_time( const Character &char_self,
        const item &it )
{
    const int charges = std::max( it.charges, 1 );
    int volume = units::to_milliliter( it.volume() ) / charges;
    if( 0 == volume && it.type ) {
        volume = units::to_milliliter( it.type->volume );
    }
    time_duration time = time_duration::from_seconds( std::max( ( volume /
                         5 ), 1 ) );  //Default 5 mL (1 tablespoon) per second
    float consume_time_modifier = 1.0f;//only for food and drinks
    const bool eat_verb = it.has_flag( flag_USE_EAT_VERB );
    const std::string comest_type = it.get_comestible() ? it.get_comestible()->comesttype : "";
    if( eat_verb || comest_type == "FOOD" ) {
        time = time_duration::from_seconds( volume / 5 ); //Eat 5 mL (1 teaspoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value(
                                    enchant_vals::mod::CONSUME_TIME_MOD,
                                    consume_time_modifier );
        consume_time_modifier *= ccb::domains::character::get_modifier( char_self,
                                 character_modifier_solid_consume_mod );
    } else if( !eat_verb && comest_type == "DRINK" ) {
        time = time_duration::from_seconds( volume / 15 ); //Drink 15 mL (1 tablespoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value(
                                    enchant_vals::mod::CONSUME_TIME_MOD,
                                    consume_time_modifier );
        consume_time_modifier *= ccb::domains::character::get_modifier( char_self,
                                 character_modifier_liquid_consume_mod );
    } else if( use_function const *fun = it.type->get_use( "heal" ) ) {
        time = time_duration::from_moves( fun->get_actor_ptr()->healing_move_cost() );
    } else if( it.is_medication() ) {
        const use_function *consume_drug = it.type->get_use( "consume_drug" );
        const use_function *smoking = it.type->get_use( "SMOKING" );
        const use_function *adrenaline_injector = it.type->get_use( "ADRENALINE_INJECTOR" );
        if( consume_drug != nullptr ) { //its a drug
            const std::map<itype_id, int> *tools_needed = consume_drug->get_actor_ptr()->drug_tools_needed();
            if( tools_needed != nullptr &&
                tools_needed->find( itype_syringe ) != tools_needed->end() &&
                char_self.has_bionic( bio_syringe ) ) {
                time = time_duration::from_seconds(
                           15 );//injections with the intradermal needle CBM are much quicker than with a normal syringe
            } else if( tools_needed != nullptr &&
                       tools_needed->find( itype_syringe ) != tools_needed->end() ) {
                time = time_duration::from_minutes( 5 );//sterile injections take 5 minutes
            } else if( tools_needed != nullptr &&
                       ( tools_needed->find( itype_apparatus ) != tools_needed->end() ||
                         tools_needed->find( itype_dab_pen_on ) != tools_needed->end() ) ) {
                time = time_duration::from_seconds( 30 );//smoke a bowl
            } else {
                time = time_duration::from_seconds( 5 );//popping a pill is quick
            }
        } else if( smoking != nullptr ) {
            time = time_duration::from_minutes( 1 );//about five minutes for a cig or joint so 1 minute a charge
        } else if( adrenaline_injector != nullptr ) {
            //epi-pens, and disinfectant are fairly quick
            time = time_duration::from_seconds( 15 );
        } else {
            time = time_duration::from_seconds( 5 ); //probably pills so quick
        }
    } else if( ccb::domains::items::get_category_shallow( it ).get_id() == item_category_chems ) {
        time = time_duration::from_seconds( std::max( ( volume / 15 ),
                                            1 ) ); //Consume 15 mL (1 tablespoon) per second
        consume_time_modifier = char_self.enchantment_cache->modify_value(
                                    enchant_vals::mod::CONSUME_TIME_MOD,
                                    consume_time_modifier );
        consume_time_modifier *=  it.made_of_from_type( phase_id::LIQUID ) ?
                                  ccb::domains::character::get_modifier( char_self,  character_modifier_liquid_consume_mod ) :
                                  ccb::domains::character::get_modifier( char_self,  character_modifier_solid_consume_mod );
    }

    // Minimum consumption time, without mutations, is always 1 second.
    time = std::max( 1_seconds, time );

    return time * consume_time_modifier;
}

bool query_consumption_ownership( const item &target, Character &p )
{
    if( !target.is_owned_by( p, true ) ) {
        const std::string thief_mode = p.get_value( "THIEF_MODE" ).str();
        if( thief_mode == "THIEF_HONEST" ) {
            return false;
        } else if( thief_mode != "THIEF_STEAL" ) {
            // Default (THIEF_ASK) - check faction steal_persist
            ccb::sim::WorldRuntime *const wr = p.world();
            faction *owner_fac = ( wr != nullptr && wr->factions() != nullptr ) ?
                                 wr->factions()->get( target.get_owner(), false ) : nullptr;
            if( owner_fac && owner_fac->steal_persist.has_value() ) {
                if( !*owner_fac->steal_persist ) {
                    return false; // NEVER
                }
                // ALWAYS
            } else if( !Pickup::query_thief( wr, target ) ) {
                return false;
            }
        }
    }
    return true;
}

/** Consume medication.
*   @return true if item consumed.
*/
static bool consume_med( item &target, Character &you )
{
    if( !target.is_medication() ) {
        return false;
    }

    const itype_id tool_type = target.get_comestible()->tool;
    const itype *req_tool = item::find_type( tool_type );

    if( req_tool->tool ) {
        if( !( you.has_amount( tool_type, 1 ) &&
               you.has_charges( tool_type, req_tool->tool->charges_per_use ) ) ) {
            you.add_msg_if_player( m_info, _( "You need a %s to consume that!" ), req_tool->nname( 1 ) );
            return false;
        }
        you.use_charges( tool_type, req_tool->tool->charges_per_use );
    }

    int amount_used = 1;
    if( target.type->has_use() ) {
        map *const here = ( you.world() != nullptr && you.world()->active_map_context() != nullptr ) ?
                          &you.world()->current_map() : nullptr;
        amount_used = ( here != nullptr ?
                        target.type->invoke( &you, target, here, you.pos_bub( *here ) ) :
                        target.type->invoke( &you, target, tripoint_bub_ms::zero ) ).value_or( 0 );
        if( amount_used <= 0 ) {
            // Casting use actions register ACT_SPELLCASTING and return 0 to defer
            // consumption.  Returning false here would leave the medication
            // unremoved, and therefore reusable, when it is on the ground or in a
            // vehicle rather than in the character's inventory.  The consume flow
            // removes it from its actual location; the activity's item_location is
            // invalid by then, so it cannot be removed twice.
            if( you.mind().activity.id() != ACT_SPELLCASTING ) {
                return false;
            }
        }
    }

    // TODO: Get the target it was used on
    // Otherwise injecting someone will give us addictions etc.
    if( target.has_flag( flag_NO_INGEST ) ) {
        const islot_comestible &comest = *target.get_comestible();
        // Assume that parenteral meds don't spoil, so don't apply rot
        ccb::domains::character::modify_health( you,  comest );
        ccb::domains::character::modify_stimulation( you,  comest );
        ccb::domains::character::modify_sensitive( you,  comest );
        ccb::domains::character::modify_sleepiness( you,  comest );
        ccb::domains::character::modify_addiction( you,  comest );
        ccb::domains::character::modify_morale( you,  target );
        nutrients food_nutrients = ccb::domains::character::compute_effective_nutrients( you,  target );
        for( const auto &vitamin : food_nutrients.vitamins() ) {
            std::map<vitamin_id, int> vitamins;
            vitamins[vitamin.first] = vitamin.second;
            ccb::domains::character::vitamins_mod( you,  ccb::domains::character::effect_vitamin_mod( you,
                                                   vitamins ) );
        }
        activate_consume_eocs( you, target );
    } else {
        // Take by mouth
        if( !ccb::domains::character::consume_effects( you,  target ) ) {
            activate_consume_eocs( you, target );
        }
    }

    if( target.count_by_charges() ) {
        ccb::domains::items::mod_charges( target,  -amount_used );
    }
    return true;
}

trinary ccb::domains::character::consume( Character &char_self,  item &target, bool force,
        bool ownership_confirmed )
{
    const character_action_guard lifetime( char_self );
    const auto target_lifetime = target.get_safe_reference();
    if( target.is_null() ) {
        char_self.add_msg_if_player( m_info, _( "You don't have that item." ) );
        return trinary::NONE;
    }
    if( ( !char_self.has_trait( trait_WATERSLEEP ) &&
          !char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) &&
        char_self.cant_do_underwater() ) {
        return trinary::NONE;
    }

    if( target.is_craft() ) {
        char_self.add_msg_if_player( m_info, _( "You can't eat your %s." ), target.tname() );
        if( !( char_self.world() != nullptr &&
               char_self.world()->controls() != nullptr ? char_self.world()->controls()->controlled(
                   char_self ) : char_self.has_native_player_control() ) ) {
            debugmsg( "%s tried to eat a %s", char_self.get_name(), target.tname() );
        }
        return trinary::NONE;
    }
    ccb::sim::WorldRuntime *const wr = char_self.world();
    if( wr != nullptr && wr->primary_character() != nullptr && &char_self == &wr->player() &&
        !ownership_confirmed &&
        !query_consumption_ownership( target, char_self ) ) {
        return trinary::NONE;
    }
    if( !lifetime || !target_lifetime ) {
        return trinary::NONE;
    }
    if( ( ( wr != nullptr &&
            wr->controls() != nullptr ? wr->controls()->controlled(
                char_self ) : char_self.has_native_player_control() ) || ownership_confirmed ) &&
        !target.is_owned_by( char_self, true ) ) {
        if( wr != nullptr ) {
            ccb::domains::game::on_witness_theft( *wr, target, char_self );
        }
    }
    if( !lifetime || !target_lifetime ) {
        return trinary::NONE;
    }

    bool consumed = consume_med( target, char_self );
    if( !consumed && lifetime && target_lifetime ) {
        consumed = consumption_detail::eat( target, char_self, force );
    }
    if( consumed ) {
        trinary result = !target_lifetime || !target.count_by_charges() || target.charges <= 0 ?
                         trinary::ALL : trinary::SOME;
        if( lifetime && target_lifetime ) {
            if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
                char_self.world()->events()->send<event_type::character_consumes_item>( char_self.getID(),
                        target.typeId() );
            }
        }
        if( lifetime && target_lifetime ) {
            char_self.invalidate_weight_carried_cache();
            target.on_contents_changed();
        }
        if( target_lifetime ) {
            result = !target.count_by_charges() || target.charges <= 0 ? trinary::ALL : trinary::SOME;
        }
        return result;
    }

    return trinary::NONE;
}

trinary ccb::domains::character::consume( Character &char_self,  item_location loc, bool force,
        bool ownership_confirmed )
{
    const character_action_guard lifetime( char_self );
    if( !loc ) {
        debugmsg( "Null loc to consume." );
        return trinary::NONE;
    }
    contents_change_handler handler;
    item &target = *loc;
    trinary result = ccb::domains::character::consume( char_self,  target, force, ownership_confirmed );
    if( !lifetime || !loc ) {
        return result;
    }
    if( result != trinary::NONE ) {
        handler.unseal_pocket_containing( loc );
    }
    if( result == trinary::ALL ) {
        if( loc.where() == item_location::type::character ) {
            char_self.i_rem( loc.get_item() );
        } else {
            loc.remove_item();
        }
    }
    if( lifetime ) {
        handler.handle_by( char_self );
    }
    return result;
}

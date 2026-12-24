#include "domains/items/item_consumption.h"
#include "domains/character/consumption_internal.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/player_session_state.h"
#include "domains/game/sim_world.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/character/mutation.h"
#include "domains/character/player_control.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const std::string comesttype_DRINK( "DRINK" );
static const std::string comesttype_FOOD( "FOOD" );
static const bionic_id bio_taste_blocker( "bio_taste_blocker" );
static const efftype_id effect_bloodworms( "bloodworms" );
static const efftype_id effect_brainworms( "brainworms" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_foodpoison( "foodpoison" );
static const efftype_id effect_fungus( "fungus" );
static const efftype_id effect_hallu( "hallu" );
static const efftype_id effect_hunger_engorged( "hunger_engorged" );
static const efftype_id effect_hunger_famished( "hunger_famished" );
static const efftype_id effect_hunger_full( "hunger_full" );
static const efftype_id effect_hunger_near_starving( "hunger_near_starving" );
static const efftype_id effect_hunger_starving( "hunger_starving" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_paincysts( "paincysts" );
static const efftype_id effect_poison( "poison" );
static const efftype_id effect_tapeworm( "tapeworm" );
static const flag_id json_flag_ALLERGEN_CHEESE( "ALLERGEN_CHEESE" );
static const flag_id json_flag_ALLERGEN_EGG( "ALLERGEN_EGG" );
static const flag_id json_flag_ALLERGEN_MEAT( "ALLERGEN_MEAT" );
static const flag_id json_flag_ALLERGEN_MILK( "ALLERGEN_MILK" );
static const flag_id json_flag_ANIMAL_PRODUCT( "ANIMAL_PRODUCT" );
static const flag_id json_flag_MARLOSS( "MARLOSS" );
static const json_character_flag json_flag_BLOODFEEDER( "BLOODFEEDER" );
static const json_character_flag json_flag_CANNOT_CONSUME_DRUGS( "CANNOT_CONSUME_DRUGS" );
static const json_character_flag json_flag_CARNIVORE_DIET( "CARNIVORE_DIET" );
static const json_character_flag json_flag_HEMOVORE( "HEMOVORE" );
static const json_character_flag json_flag_HERBIVORE_DIET( "HERBIVORE_DIET" );
static const json_character_flag json_flag_IMMUNE_SPOIL( "IMMUNE_SPOIL" );
static const json_character_flag json_flag_PARAIMMUNE( "PARAIMMUNE" );
static const json_character_flag json_flag_STRICT_HUMANITARIAN( "STRICT_HUMANITARIAN" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const species_id species_HUMAN( "HUMAN" );
static const trait_id trait_ACIDBLOOD( "ACIDBLOOD" );
static const trait_id trait_AMORPHOUS( "AMORPHOUS" );
static const trait_id trait_EATDEAD( "EATDEAD" );
static const trait_id trait_EATHEALTH( "EATHEALTH" );
static const trait_id trait_HIBERNATE( "HIBERNATE" );
static const trait_id trait_MARLOSS_AVOID( "MARLOSS_AVOID" );
static const trait_id trait_M_DEPENDENT( "M_DEPENDENT" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_PICKYEATER( "PICKYEATER" );
static const trait_id trait_PROBOSCIS( "PROBOSCIS" );
static const trait_id trait_RUMINANT( "RUMINANT" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );
static const trait_id trait_THRESH_BIRD( "THRESH_BIRD" );
static const trait_id trait_THRESH_CATTLE( "THRESH_CATTLE" );
static const trait_id trait_THRESH_FELINE( "THRESH_FELINE" );
static const trait_id trait_THRESH_LUPINE( "THRESH_LUPINE" );
static const trait_id trait_THRESH_MOUSE( "THRESH_MOUSE" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trait_id trait_THRESH_RABBIT( "THRESH_RABBIT" );
static const trait_id trait_THRESH_RAT( "THRESH_RAT" );
static const trait_id trait_UNDINE_SLEEP_WATER( "UNDINE_SLEEP_WATER" );
static const trait_id trait_VEGAN( "VEGAN" );
static const trait_id trait_WATERSLEEP( "WATERSLEEP" );
static const vitamin_id vitamin_human_flesh_vitamin( "human_flesh_vitamin" );

namespace
{
std::optional<ret_val<edible_rating>> check_can_eat_tools_and_drugs(
                                       const Character &char_self, const item &food, const islot_comestible &comest )
{
    const use_function *consume_drug = food.type->get_use( "consume_drug" );

    if( consume_drug != nullptr ) { //its a drug)
        if( char_self.has_flag( json_flag_CANNOT_CONSUME_DRUGS ) ) {
            return ret_val<edible_rating>::make_failure( _( "That would have no effect on you." ) );
        }
        if( char_self.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
            return ret_val<edible_rating>::make_failure( _( "You cannot use that while shapeshifted." ) );
        }
        const std::map<itype_id, int> *tools_needed = consume_drug->get_actor_ptr()->drug_tools_needed();
        if( tools_needed != nullptr ) {
            for( const auto &tool : *tools_needed ) {
                const bool has = item::count_by_charges( tool.first )
                                 ? char_self.has_charges( tool.first, ( tool.second == -1 ) ? 1 : tool.second )
                                 : char_self.has_amount( tool.first, 1 );
                if( !has ) {
                    return ret_val<edible_rating>::make_failure( NO_TOOL,
                            string_format( _( "You need a %s to consume that!" ),
                                           item::nname( tool.first ) ) );
                }
            }
        }
    }

    const use_function *smoking = food.type->get_use( "SMOKING" );
    if( smoking != nullptr ) {
        std::optional<std::string> litcig = iuse::can_smoke( char_self );
        if( litcig.has_value() ) {
            return ret_val<edible_rating>::make_failure( NO_TOOL, _( litcig.value_or( "" ) ) );
        }
    }

    if( !comest.tool.is_null() ) {
        const bool has = item::count_by_charges( comest.tool )
                         ? char_self.has_charges( comest.tool, 1 )
                         : char_self.has_amount( comest.tool, 1 );
        if( !has ) {
            return ret_val<edible_rating>::make_failure( NO_TOOL,
                    string_format( _( "You need a %s to consume that!" ),
                                   item::nname( comest.tool ) ) );
        }
    }
    return std::nullopt;
}

ret_val<edible_rating> check_can_eat_diet_traits(
    const Character &char_self, const item &food, bool drinkable )
{
    // Here's why PROBOSCIS is such a negative trait.
    if( char_self.has_trait( trait_PROBOSCIS ) && !( drinkable || food.is_medication() ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION, _( "Ugh, you can't drink that!" ) );
    }

    if( char_self.has_flag( json_flag_CARNIVORE_DIET ) &&
        ccb::domains::character::compute_effective_nutrients( char_self, food ).kcal() > 0 &&
        ccb::domains::items::has_any_vitamin( food, consumption_detail::carnivore_blacklist() ) &&
        !food.has_flag( flag_CARNIVORE_OK ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "Eww.  Inedible plant stuff!" ) );
    }

    if( ( char_self.has_flag( json_flag_HERBIVORE_DIET ) || char_self.has_trait( trait_RUMINANT ) ) &&
        ccb::domains::items::has_any_vitamin( food, consumption_detail::herbivore_blacklist() ) ) {
        // Like non-cannibal, but more strict!
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "The thought of eating that makes you feel sick." ) );
    }
    const std::array<flag_id, 6> vegan_blacklist {{
            json_flag_ALLERGEN_MEAT, json_flag_ALLERGEN_EGG,
            json_flag_ALLERGEN_MILK, json_flag_ANIMAL_PRODUCT,
            json_flag_ALLERGEN_CHEESE, flag_URSINE_HONEY
        }};
    if( char_self.has_trait( trait_VEGAN ) &&
        food.has_any_flag( vegan_blacklist ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You're still not going to eat animal products." ) );
    }

    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        if( !ccb::domains::items::made_of_any( food, mut.obj().can_only_eat ) &&
            !mut.obj().can_only_eat.empty() ) {
            return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION, _( "You can't eat this." ) );
        }
    }

    if( char_self.has_trait( trait_PICKYEATER ) && !( drinkable || food.is_medication() ) &&
        ccb::domains::character::fun_for( char_self, food ).first < 0 &&
        !char_self.has_effect( effect_hunger_near_starving ) &&
        !char_self.has_effect( effect_hunger_starving ) &&
        !char_self.has_effect( effect_hunger_famished ) ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You deserve better food than this." ) );
    }

    if( char_self.has_trait( trait_PICKYEATER ) && drinkable && !food.is_medication() &&
        ccb::domains::character::fun_for( char_self, food ).first < 0 && char_self.get_thirst() < 240 ) {
        return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                _( "You are not going to drink this." ) );
    }

    return ret_val<edible_rating>::make_success();
}
} // namespace

ret_val<edible_rating> ccb::domains::character::can_eat( const Character &char_self,
        const item &food )
{
    if( !food.is_comestible() ) {
        return ret_val<edible_rating>::make_failure( _( "That doesn't look edible." ) );
    }

    const auto &comest = food.get_comestible();

    if( food.has_flag( flag_INEDIBLE ) ) {
        bool has_compatible_mutation =
            ( food.has_flag( flag_CATTLE ) && char_self.has_trait( trait_THRESH_CATTLE ) ) ||
            ( food.has_flag( flag_FELINE ) && char_self.has_trait( trait_THRESH_FELINE ) ) ||
            ( food.has_flag( flag_LUPINE ) && char_self.has_trait( trait_THRESH_LUPINE ) ) ||
            ( food.has_flag( flag_RABBIT ) && char_self.has_trait( trait_THRESH_RABBIT ) ) ||
            ( food.has_flag( flag_MOUSE ) && char_self.has_trait( trait_THRESH_MOUSE ) ) ||
            ( food.has_flag( flag_RAT ) && char_self.has_trait( trait_THRESH_RAT ) ) ||
            ( food.has_flag( flag_BIRD ) && char_self.has_trait( trait_THRESH_BIRD ) );
        if( !has_compatible_mutation ) {
            return ret_val<edible_rating>::make_failure( _( "That doesn't look edible to you." ) );
        }
        if( !food.has_flag( flag_CATTLE ) && !food.has_flag( flag_FELINE ) &&
            !food.has_flag( flag_LUPINE ) && !food.has_flag( flag_BIRD ) ) {
            return ret_val<edible_rating>::make_failure( _( "That doesn't look edible." ) );
        }
    }

    if( food.is_craft() ) {
        return ret_val<edible_rating>::make_failure( _( "That doesn't look edible in its current form." ) );
    }

    if( food.has_own_flag( flag_DIRTY ) ) {
        return ret_val<edible_rating>::make_failure(
                   _( "This is full of dirt after being on the ground." ) );
    }

    const bool eat_verb  = food.has_flag( flag_USE_EAT_VERB );
    const bool edible    = eat_verb ||  comest->comesttype == comesttype_FOOD;
    const bool drinkable = !eat_verb && comest->comesttype == comesttype_DRINK;

    // TODO: This condition occurs way too often. Unify it.
    // update Sep. 26 2018: this apparently still occurs way too often. yay!
    if( char_self.is_underwater() &&
        ( ( !char_self.has_trait( trait_WATERSLEEP ) &&
            !char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) ||
          ( ( char_self.has_trait( trait_WATERSLEEP ) || char_self.has_trait( trait_UNDINE_SLEEP_WATER ) ) &&
            drinkable ) ) ) {
        return ret_val<edible_rating>::make_failure( _( "You can't do that while underwater." ) );
    }

    if( edible || drinkable ) {
        // Consumption EOCs run too late to refuse the food without ingesting it.
        if( food.has_flag( json_flag_MARLOSS ) ) {
            if( char_self.rejects_marloss_food() ) {
                return ret_val<edible_rating>::make_failure( _( "That doesn't look edible to you." ) );
            }
            if( char_self.has_trait( trait_MARLOSS_AVOID ) ) {
                return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                        _( "After what happened that last time?  Nuh-uh.  You're not eating that alien poison." ) );
            }
            if( char_self.has_trait( trait_THRESH_MYCUS ) ) {
                return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                        _( "we no longer require this scaffolding.  we reserve it for other uses." ) );
            }
        }
        // For all those folks who loved eating Marloss berries.  D:< mwuhahaha
        if( char_self.has_trait( trait_M_DEPENDENT ) && !food.has_flag( flag_MYCUS_OK ) ) {
            return ret_val<edible_rating>::make_failure( INEDIBLE_MUTATION,
                    _( "We can't eat that.  It's not right for us." ) );
        }
    }
    if( food.has_own_flag( flag_FROZEN ) && !food.has_flag( flag_EDIBLE_FROZEN ) &&
        !food.has_flag( flag_MELTS ) ) {
        if( edible ) {
            return ret_val<edible_rating>::make_failure(
                       _( "It's frozen solid.  You must defrost it before you can eat it." ) );
        }
        if( drinkable ) {
            return ret_val<edible_rating>::make_failure( _( "You can't drink it while it's frozen." ) );
        }
    }

    if( const std::optional<ret_val<edible_rating>> tool_res =
            check_can_eat_tools_and_drugs( char_self, food, *comest ) ) {
        return *tool_res;
    }

    return check_can_eat_diet_traits( char_self, food, drinkable );
}

namespace
{
bool confirm_will_eat_consequences( const Character &char_self, const item &food,
                                    const std::vector<ret_val<edible_rating>> &consequences )
{
    std::string req;
    for( const auto &elem : consequences ) {
        req += elem.str() + "\n";
    }

    const bool eat_verb = food.has_flag( flag_USE_EAT_VERB );
    const auto &comest = food.get_comestible();
    std::string food_tame = food.tname();
    const nc_color food_color = ccb::domains::items::color_in_inventory( food, &char_self );
    if( eat_verb || comest->comesttype == comesttype_FOOD ) {
        req += string_format( _( "Eat your %s anyway?" ), colorize( food_tame, food_color ) );
    } else if( !eat_verb && comest->comesttype == comesttype_DRINK ) {
        req += string_format( _( "Drink your %s anyway?" ), colorize( food_tame, food_color ) );
    } else {
        req += string_format( _( "Consume your %s anyway?" ), colorize( food_tame, food_color ) );
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(), ccb::protocol::ChoiceSpec::confirm( "consumption::will_eat", req, false ) );
    return ans != nullptr && ans->confirmed;
}
} // namespace

ret_val<edible_rating> ccb::domains::character::will_eat( const Character &char_self,
        const item &food, bool interactive )
{
    ret_val<edible_rating> ret = ccb::domains::character::can_eat( char_self,  food );
    if( !ret.success() ) {
        if( interactive ) {
            char_self.add_msg_if_player( m_info, "%s", ret.c_str() );
        }
        return ret;
    }

    // exit early as we've already tested everything in can_eat
    if( !food.is_comestible() ) {
        return ret_val<edible_rating>::make_success();
    }

    std::vector<ret_val<edible_rating>> consequences;
    const auto add_consequence = [&consequences]( const std::string & msg, edible_rating code ) {
        consequences.emplace_back( ret_val<edible_rating>::make_failure( code, msg ) );
    };

    const bool saprophage = char_self.has_trait( trait_SAPROPHAGE );
    const auto &comest = food.get_comestible();

    // To avoid hardcoding a check for mutant_toxin we instead iterate all vitamin types.
    // Break this out into its own function?
    ccb::sim::WorldRuntime *const wr = char_self.world();
    for( const vitamin &v : vitamin::all() ) {
        if( v.type() == vitamin_type::TOXIN ) {
            if( ccb::domains::items::has_vitamin( food,  v.id ) &&
                ( !( wr != nullptr && wr->controls() != nullptr ?
                     wr->controls()->controlled( char_self ) : char_self.has_native_player_control() ) ||
                  ( wr != nullptr && wr->primary_character() != nullptr &&
                    &char_self == &wr->player() &&
                    wr->distractions().distraction_toxin_food ) ) ) {
                // NOTE: Purely visual information. Nausea is not actually a symptom of consuming mutant toxin.
                add_consequence( _( "This is disgusting!" ), NAUSEA );
            }
        }
    }

    if( ccb::domains::items::rotten( food ) ) {
        const bool saprovore = char_self.has_trait( trait_SAPROVORE );
        if( !saprophage && !saprovore ) {
            add_consequence( _( "This is rotten and smells awful!" ), ROTTEN );
        }
    }

    const bool carnivore = char_self.has_flag( json_flag_CARNIVORE_DIET );
    const bool food_is_human_flesh = ccb::domains::items::has_vitamin( food,
                                     vitamin_human_flesh_vitamin ) ||
                                     ( food.has_flag( flag_STRICT_HUMANITARIANISM ) &&
                                       !char_self.has_flag( json_flag_STRICT_HUMANITARIAN ) );
    if( ( food_is_human_flesh &&
          ccb::domains::character::empathizes_with_species( char_self,  species_HUMAN ) ) &&
        ( !food.has_flag( flag_HEMOVORE_FUN ) || ( !char_self.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
        add_consequence( _( "The thought of eating human flesh makes you feel sick." ), CANNIBALISM );
    }

    if( food.get_comestible()->parasites > 0 && !food.has_flag( flag_NO_PARASITES ) &&
        !char_self.has_flag( json_flag_PARAIMMUNE ) && !saprophage &&
        !char_self.has_trait( trait_SAPROVORE ) &&
        ( !food.has_flag( flag_HEMOVORE_FUN ) ||
          ( !char_self.has_flag( json_flag_HEMOVORE ) && !char_self.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
        add_consequence( string_format( _( "Consuming this %s probably isn't very healthy." ),
                                        food.tname() ),
                         PARASITES );
    }

    const bool edible = comest->comesttype == comesttype_FOOD || food.has_flag( flag_USE_EAT_VERB );

    if( edible && char_self.has_effect( effect_nausea ) ) {
        add_consequence( _( "You still feel nauseous and will probably puke it all up again." ), NAUSEA );
    }

    if( ( ccb::domains::character::allergy_type( char_self,  food ) != morale_type::NULL_ID() ) ||
        ( carnivore &&
          food.has_flag( flag_ALLERGEN_JUNK ) &&
          !food.has_flag( flag_CARNIVORE_OK ) ) ) {
        add_consequence( _( "Your stomach won't be happy (allergy)." ), ALLERGY );
    }

    if( saprophage && edible && !ccb::domains::items::rotten( food ) &&
        !food.has_flag( flag_FERTILIZER ) ) {
        // Note: We're allowing all non-solid "food". This includes drugs
        // Hard-coding fertilizer for now - should be a separate flag later
        //~ No, we don't eat "rotten" food. We eat properly aged food, like a normal person.
        //~ Semantic difference, but greatly facilitates people being proud of their character.
        add_consequence( _( "Your stomach won't be happy (not rotten enough)." ), ALLERGY_WEAK );
    }

    units::volume in_stomach_volume =
        food.volume( false, false, 1 ) * ccb::domains::character::compute_effective_food_volume_ratio(
            char_self,  food );
    if( food.is_food() &&
        ( char_self.metabolism().stomach.would_be_engorged_with( char_self, in_stomach_volume,
                ccb::domains::character::has_calorie_deficit( char_self ) ) ||
          char_self.has_effect( effect_hunger_full ) || char_self.has_effect( effect_hunger_engorged ) ) ) {
        if( edible ) {
            add_consequence( _( "You're full already and will be forcing yourself to eat." ), TOO_FULL );
        } else {
            add_consequence( _( "You're full already and will be forcing yourself to drink." ), TOO_FULL );
        }
    }

    if( !consequences.empty() ) {
        if( !interactive || !confirm_will_eat_consequences( char_self, food, consequences ) ) {
            return consequences.front();
        }
    }
    // All checks ended, it's edible (or we're pretending it is)
    return ret_val<edible_rating>::make_success();
}

namespace
{
void emit_eat_consumption_message( Character &you, const item &food, bool amorphous,
                                   bool drinkable, bool chew, bool spoiled )
{
    if( amorphous ) {
        you.add_msg_player_or_npc( _( "You assimilate your %s." ), _( "<npcname> assimilates a %s." ),
                                   food.tname() );
    } else if( drinkable ) {
        if( ( you.world() != nullptr && you.world()->controls() != nullptr ?
              you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
            ccb::domains::character::schizo_symptoms( you, 50 ) &&
            !spoiled && ccb::domains::items::goes_bad( food ) && !you.has_trait( trait_SAPROVORE ) ) {
            const std::string tname = food.tname( 1,
                                                  tname::segment_bitset( tname::default_tname_bits & ~( 1ULL << static_cast<size_t>
                                                          ( tname::segments::FOOD_STATUS ) ) ) );

            you.add_msg_if_player( m_bad, _( "Ick, this %s (rotten) doesn't taste so good…" ), tname );
            you.add_msg_if_player( _( "You drink your %s (rotten)." ), tname );
        } else {
            you.add_msg_player_or_npc( _( "You drink your %s." ), _( "<npcname> drinks a %s." ),
                                       food.tname() );
        }
    } else if( chew ) {
        if( ( you.world() != nullptr && you.world()->controls() != nullptr ?
              you.world()->controls()->controlled( you ) : you.has_native_player_control() ) &&
            ccb::domains::character::schizo_symptoms( you, 50 ) &&
            !spoiled && ccb::domains::items::goes_bad( food ) && !you.has_trait( trait_SAPROVORE ) ) {
            const std::string tname = food.tname( 1,
                                                  tname::segment_bitset( tname::default_tname_bits & ~( 1ULL << static_cast<size_t>
                                                          ( tname::segments::FOOD_STATUS ) ) ) );
            you.add_msg_if_player( m_bad, _( "Ick, this %s (rotten) doesn't taste so good…" ), tname );
            you.add_msg_if_player( _( "You eat your %s (rotten)." ), tname );
        } else {
            you.add_msg_player_or_npc( _( "You eat your %s." ), _( "<npcname> eats a %s." ),
                                       food.tname() );
        }
    }
}

void apply_eat_post_effects( Character &you, const item &food, bool will_vomit )
{
    if( item::find_type( food.get_comestible()->tool )->tool ) {
        // Tools like lighters get used
        you.use_charges( food.get_comestible()->tool, 1 );
    }

    if( ccb::domains::character::has_active_bionic( you, bio_taste_blocker ) &&
        ccb::domains::items::get_comestible_fun( food ) < 0 &&
        you.get_power_level() > units::from_kilojoule( static_cast<std::int64_t>( std::abs(
                    ccb::domains::items::get_comestible_fun( food ) ) ) ) ) {
        ccb::domains::character::mod_power_level( you, units::from_kilojoule( static_cast<std::int64_t>
                ( ccb::domains::items::get_comestible_fun( food ) ) ) );
    }

    if( food.has_flag( flag_FUNGAL_VECTOR ) && !you.has_trait( trait_M_IMMUNE ) ) {
        you.add_effect( effect_fungus, 1_turns, true );
    }

    // The fun changes for these effects are applied in fun_for().
    if( food.has_flag( flag_MUSHY ) ) {
        you.add_msg_if_player( m_bad,
                               _( "You try to ignore its mushy texture, but it leaves you with an awful aftertaste." ) );
    }
    if( ccb::domains::items::get_comestible_fun( food ) > 0 ) {
        if( you.has_effect( effect_common_cold ) ) {
            you.add_msg_if_player( m_bad, _( "You can't taste much of anything with this cold." ) );
        }
        if( you.has_effect( effect_flu ) ) {
            you.add_msg_if_player( m_bad, _( "You can't taste much of anything with this flu." ) );
        }
    }

    // Chance to become parasitised
    if( !will_vomit && !you.has_flag( json_flag_PARAIMMUNE ) ) {
        if( food.get_comestible()->parasites > 0 && !food.has_flag( flag_NO_PARASITES ) &&
            ccb::sim::random::chance( you.world(),  food.get_comestible()->parasites ) &&
            ( !food.has_flag( flag_HEMOVORE_FUN ) ||
              ( !you.has_flag( json_flag_HEMOVORE ) && !you.has_flag( json_flag_BLOODFEEDER ) ) ) ) {
            switch( ccb::sim::random::range( you.world(),  0, 3 ) ) {
                case 0:
                    if( !you.has_trait( trait_EATHEALTH ) ) {
                        you.add_effect( effect_tapeworm, 1_turns, true );
                    }
                    break;
                case 1:
                    if( !you.has_trait( trait_ACIDBLOOD ) ) {
                        you.add_effect( effect_bloodworms, 1_turns, true );
                    }
                    break;
                case 2:
                    you.add_effect( effect_brainworms, 1_turns, true );
                    break;
                case 3:
                    you.add_effect( effect_paincysts, 1_turns, true );
            }
        }
    }

    for( const std::pair<const diseasetype_id, float> &elem : food.get_comestible()->contamination ) {
        if( rng_float( you.world(),  0, 100 ) < elem.second ) {
            ccb::domains::character::expose_to_disease( you, elem.first );
        }
    }

    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::character_eats_item>( you.getID(), food.typeId() );
    }

    if( will_vomit ) {
        you.vomit();
    }
}
} // namespace

/** Eat a comestible.
*   @return true if item consumed.
*/
bool consumption_detail::eat( item &food, Character &you, bool force )
{
    if( !food.is_food() ) {
        return false;
    }

    const auto ret = force ? ccb::domains::character::can_eat( you,
                     food ) : ccb::domains::character::will_eat( you,
                             food, ( you.world() != nullptr &&
                                     you.world()->controls() != nullptr ? you.world()->controls()->controlled(
                                         you ) : you.has_native_player_control() ) );
    if( !ret.success() ) {
        return false;
    }

    // Note: the block below assumes we decided to eat it
    // No coming back from here

    if( food.is_container() ) {
        ccb::domains::items::spill_contents( food,  you );
    }

    const bool hibernate = you.has_active_mutation( trait_HIBERNATE );
    const int nutr = ccb::domains::character::nutrition_for( you,  food );
    const int quench = food.get_comestible()->quench;
    const bool spoiled = ccb::domains::items::rotten( food );

    // The item is solid food
    const bool chew = food.get_comestible()->comesttype == comesttype_FOOD ||
                      food.has_flag( flag_USE_EAT_VERB );
    // This item is a drink and not a solid food (and not a thick soup)
    const bool drinkable = !chew && food.get_comestible()->comesttype == comesttype_DRINK;
    // If neither of the above is true then it's a drug and shouldn't get mealtime penalty/bonus

    if( hibernate &&
        ( you.get_hunger() > -60 && you.get_thirst() > -60 ) &&
        ( you.get_hunger() - nutr < -60 || you.get_thirst() - quench < -60 ) ) {
        you.add_msg_if_player(
            _( "You've begun stockpiling calories and liquid for hibernation.  You get the feeling that you should prepare for bed, just in case, but… you're hungry again, and you could eat a whole week's worth of food RIGHT NOW." ) );
    }

    const bool will_vomit = you.metabolism().stomach.stomach_remaining( you ) < food.volume() &&
                            ccb::sim::random::range( you.world(),
                                    units::to_milliliter( you.metabolism().stomach.capacity( you ) ) / 2,
                                    units::to_milliliter( you.metabolism().stomach.contains() ) ) > units::to_milliliter(
                                you.metabolism().stomach.capacity( you ) );
    const bool saprophage = you.has_trait( trait_SAPROPHAGE );
    if( spoiled && !saprophage ) {
        you.add_msg_if_player( m_bad, _( "Ick, this %s doesn't taste so good…" ), food.tname() );
        if( !you.has_flag( json_flag_IMMUNE_SPOIL ) ) {
            you.add_effect( effect_foodpoison, ccb::sim::random::range( you.world(),  6_minutes,
                            ( nutr + 1 ) * 6_minutes ) );
        }
    } else if( spoiled && saprophage ) {
        you.add_msg_if_player( m_good, _( "Mmm, this %s tastes delicious…" ), food.tname() );
    }
    if( !ccb::domains::character::consume_effects( you,  food ) ) {
        return false;
    }
    if( food.count_by_charges() ) {
        ccb::domains::items::mod_charges( food,  -1 );
    }

    const bool amorphous = you.has_trait( trait_AMORPHOUS );

    // If it's poisonous... poison us.
    // TODO: Move this to a flag
    if( food.poison > 0 &&
        !you.has_trait( trait_EATDEAD ) ) {
        if( food.poison >= ccb::sim::random::range( you.world(),  2, 4 ) ) {
            you.add_effect( effect_poison, food.poison * 10_minutes );
        }

        you.add_effect( effect_foodpoison, food.poison * 30_minutes );
    }

    if( food.has_flag( flag_HIDDEN_HALLU ) ) {
        if( !you.has_effect( effect_hallu ) ) {
            you.add_effect( effect_hallu, 6_hours );
        }
    }

    emit_eat_consumption_message( you, food, amorphous, drinkable, chew, spoiled );
    apply_eat_post_effects( you, food, will_vomit );

    you.metabolism().consumption_history.emplace_back( food, calendar::now( you.world() ) );
    // Clean out consumption_history so it doesn't get bigger than needed.
    while( you.metabolism().consumption_history.front().time < calendar::now( you.world() ) - 2_days ) {
        you.metabolism().consumption_history.pop_front();
    }

    you.body_state().recoil = MAX_RECOIL;

    return true;
}

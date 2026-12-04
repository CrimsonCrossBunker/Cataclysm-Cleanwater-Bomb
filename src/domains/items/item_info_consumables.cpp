#include "item_sub_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"

#include "options.h"
#include "game.h"
using namespace ccb::internal::item_sub_split;

static const ammo_effect_str_id ammo_effect_BLACKPOWDER( "BLACKPOWDER" );
static const ammo_effect_str_id ammo_effect_IGNITE( "IGNITE" );
static const ammo_effect_str_id ammo_effect_INCENDIARY( "INCENDIARY" );
static const ammo_effect_str_id ammo_effect_MATCHHEAD( "MATCHHEAD" );
static const ammo_effect_str_id ammo_effect_RECYCLED( "RECYCLED" );
static const bionic_id bio_digestion( "bio_digestion" );
static const json_character_flag json_flag_CANNIBAL( "CANNIBAL" );
static const json_character_flag json_flag_CARNIVORE_DIET( "CARNIVORE_DIET" );
static const json_character_flag json_flag_IMMUNE_SPOIL( "IMMUNE_SPOIL" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const skill_id skill_cooking( "cooking" );
static const skill_id skill_survival( "survival" );
static const vitamin_id vitamin_human_flesh_vitamin( "human_flesh_vitamin" );
static const std::string flag_NO_DISPLAY( "NO_DISPLAY" );

// Generates a long-form description of the freshness of the given rottable food item.
// NB: Doesn't check for non-rottable!
static std::string get_freshness_description( const item &food_item, Character &player_character )
{
    // So, skilled characters looking at food that is neither super-fresh nor about to rot
    // can guess its age as one of {quite fresh,midlife,past midlife,old soon}, and also
    // guess about how long until it spoils.
    const double rot_progress = ccb::domains::items::get_relative_rot( food_item );
    const time_duration shelf_life = ccb::domains::items::get_shelf_life( food_item );
    time_duration time_left = shelf_life - ( shelf_life * rot_progress );

    // Correct for an estimate that exceeds shelf life -- this happens especially with
    // fresh items.
    if( time_left > shelf_life ) {
        time_left = shelf_life;
    }

    if( ccb::domains::items::is_fresh( food_item ) ) {
        // Fresh food is assumed to be obviously so regardless of skill.
        if( ccb::domains::character::can_estimate_rot( player_character ) ) {
            return string_format( _( "* This food looks as <good>fresh</good> as it can be.  "
                                     "It still has <info>%s</info> until it spoils." ),
                                  to_string_approx( time_left ) );
        } else {
            return _( "* This food looks as <good>fresh</good> as it can be." );
        }
    } else if( ccb::domains::items::is_going_bad( food_item ) ) {
        // Old food likewise is assumed to be fairly obvious.
        if( ccb::domains::character::can_estimate_rot( player_character ) ) {
            return string_format( _( "* This food looks <bad>old</bad>.  "
                                     "It's just <info>%s</info> from becoming inedible." ),
                                  to_string_approx( time_left ) );
        } else {
            return _( "* This food looks <bad>old</bad>.  "
                      "It's on the brink of becoming inedible." );
        }
    }

    if( !ccb::domains::character::can_estimate_rot( player_character ) ) {
        // Unskilled characters only get a hint that more information exists...
        return _( "* This food looks <info>fine</info>.  If you were more skilled in "
                  "cooking or survival, you might be able to make a better estimation." );
    }

    // Otherwise, a skilled character can determine the below options:
    if( rot_progress < 0.3 ) {
        //~ here, %s is an approximate time span, e.g., "over 2 weeks" or "about 1 season"
        return string_format( _( "* This food looks <good>quite fresh</good>.  "
                                 "It has <info>%s</info> until it spoils." ),
                              to_string_approx( time_left ) );
    } else if( rot_progress < 0.5 ) {
        //~ here, %s is an approximate time span, e.g., "over 2 weeks" or "about 1 season"
        return string_format( _( "* This food looks like it is reaching its <neutral>midlife</neutral>.  "
                                 "There's <info>%s</info> before it spoils." ),
                              to_string_approx( time_left ) );
    } else if( rot_progress < 0.7 ) {
        //~ here, %s is an approximate time span, e.g., "over 2 weeks" or "about 1 season"
        return string_format( _( "* This food looks like it has <neutral>passed its midlife</neutral>.  "
                                 "Edible, but will go bad in <info>%s</info>." ),
                              to_string_approx( time_left ) );
    } else {
        //~ here, %s is an approximate time span, e.g., "over 2 weeks" or "about 1 season"
        return string_format( _( "* This food looks like it <bad>will be old soon</bad>.  "
                                 "It has <info>%s</info>, so if you plan to use it, it's now or never." ),
                              to_string_approx( time_left ) );
    }
}

void ccb::domains::items::med_info( const item &item_self,  const item *med_item, std::vector<iteminfo> &info, const iteminfo_query *parts,
                     int batch, bool debug )
{
    ccb::domains::items::med_info( item_self, med_item, info, parts, batch, debug,
                                   g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::med_info( const item &item_self,  const item *med_item, std::vector<iteminfo> &info, const iteminfo_query *parts,
                     int batch, bool debug, const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    const cata::value_ptr<islot_comestible> &med_com = med_item->get_comestible();
    if( med_com->quench != 0 && parts->test( iteminfo_parts::MED_QUENCH ) ) {
        info.emplace_back( "MED", _( "Quench: " ), med_com->quench );
    }

    Character &player_character = world->player();
    if( ccb::domains::items::get_comestible_fun( *(med_item) ) != 0 && parts->test( iteminfo_parts::MED_JOY ) ) {
        info.emplace_back( "MED", _( "Enjoyability: " ),
                           ccb::domains::character::fun_for( player_character,  *med_item ).first );
    }

    if( parts->test( iteminfo_parts::FOOD_HEALTH ) && med_com->healthy != 0 ) {
        info.emplace_back( "MED", _( "Health: " ), healthy_bar( med_com->healthy ) );
    }

    if( med_com->stim != 0 && parts->test( iteminfo_parts::MED_STIMULATION ) ) {
        std::string name = string_format( "%s<stat>%s</stat>", _( "Stimulation: " ),
                                          med_com->stim > 0 ? _( "Upper" ) : _( "Downer" ) );
        info.emplace_back( "MED", name );
    }

    if( med_com->sensitive != 0 && parts->test( iteminfo_parts::MED_SENSITIVE ) ) {
        info.emplace_back( "MED", _( "Sensitivity: " ), "", iteminfo::show_plus,
                           med_com->sensitive );
    }

    if( parts->test( iteminfo_parts::MED_PORTIONS ) ) {
        info.emplace_back( "MED", _( "Portions: " ),
                           std::abs( static_cast<int>( med_item->count() ) * batch ) );
    }

    if( parts->test( iteminfo_parts::MED_CONSUME_TIME ) ) {
        info.emplace_back( "MED", _( "Consume time: " ),
                           to_string( ccb::domains::character::get_consume_time( player_character,  *med_item ) ) );
    }

    bool addictive = false;
    for( const std::pair<const addiction_id, int> &add : med_com->addictions ) {
        if( add.second > 0 ) {
            addictive = true;
            break;
        }
    }
    if( addictive && parts->test( iteminfo_parts::DESCRIPTION_MED_ADDICTING ) ) {
        info.emplace_back( "DESCRIPTION", _( "* Consuming this item is <bad>addicting</bad>." ) );
    }

    ccb::domains::items::rot_info( item_self,  med_item, info, parts, batch, debug );
}

namespace
{

std::string format_food_vitamin_entry( const Character &player_character,
                                       const nutrients &min_nutr,
                                       const std::pair<vitamin_id, int> &v,
                                       const bool display_vitamins )
{
    const bool is_vitamin = v.first->type() == vitamin_type::VITAMIN;
    // only display vitamins that we actually require
    if( player_character.vitamin_rate( v.first ) == 0_turns || v.second == 0 ||
        display_vitamins != is_vitamin || v.first->has_flag( flag_NO_DISPLAY ) ) {
        return std::string();
    }
    const int min_value = min_nutr.get_vitamin( v.first );
    const int max_value = v.second;
    const int min_rda = ccb::domains::character::vitamin_RDA( player_character, v.first, min_value );
    const int max_rda = ccb::domains::character::vitamin_RDA( player_character, v.first, max_value );
    std::pair<std::string, std::string> weight_and_units = v.first->mass_str_from_units( v.second );
    std::string weight_str;
    if( !weight_and_units.first.empty() ) {
        if( min_value != max_value ) {
            std::pair<std::string, std::string> min_weight_and_units = v.first->mass_str_from_units(
                        min_nutr.get_vitamin( v.first ) );
            const bool show_first_unit = ( min_value != 0 ) &&
                                         ( min_weight_and_units.second != weight_and_units.second );
            std::string first_string = string_format( !show_first_unit ? "%s" : "%s %s",
                                       min_weight_and_units.first, min_weight_and_units.second );
            weight_str = string_format( "%s-%s %s ", first_string, weight_and_units.first,
                                        weight_and_units.second );
        } else {
            weight_str = string_format( "%s %s ", weight_and_units.first, weight_and_units.second );
        }
    }
    if( is_vitamin ) {
        const char *format = min_value == max_value ? "%s%s (%i%%)" : "%s%s (%i-%i%%)";
        return string_format( format, weight_str, v.first->name(), min_rda, max_rda );
    }
    const char *format = min_value == max_value ? "%s%s (%i U)" : "%s%s (%i-%i U)";
    return string_format( format, weight_str, v.first->name(), min_value, max_value );
}

void append_food_safety_info( Character &player_character, const item *food_item,
                              std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    if( parts->test( iteminfo_parts::FOOD_ALLERGEN )
        && ccb::domains::character::allergy_type( player_character, *food_item ) != morale_type::NULL_ID() ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This food will cause an <bad>allergic reaction</bad>." ) );
    }

    if( ccb::domains::items::has_vitamin( *food_item, vitamin_human_flesh_vitamin ) &&
        parts->test( iteminfo_parts::FOOD_CANNIBALISM ) ) {
        if( !player_character.has_flag( json_flag_CANNIBAL ) &&
            !player_character.has_flag( json_flag_PSYCHOPATH ) &&
            !player_character.has_flag( json_flag_SAPIOVORE ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This food contains <bad>human flesh</bad>." ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This food contains <good>human flesh</good>." ) );
        }
    }

    if( ccb::domains::items::is_tainted( *food_item ) && parts->test( iteminfo_parts::FOOD_CANNIBALISM ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This food is <bad>tainted</bad> and will poison you." ) );
    }

    if( food_item->has_flag( flag_HIDDEN_POISON ) &&
        ccb::domains::character::get_greater_skill_or_knowledge_level( player_character, skill_survival ) >= 3 &&
        parts->test( iteminfo_parts::FOOD_POISON ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* On closer inspection, this appears to be "
                              "<bad>poisonous</bad>." ) );
    }

    if( food_item->has_flag( flag_HIDDEN_HALLU ) &&
        ccb::domains::character::get_greater_skill_or_knowledge_level( player_character, skill_survival ) >= 5 &&
        parts->test( iteminfo_parts::FOOD_HALLUCINOGENIC ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* On closer inspection, this appears to be "
                              "<neutral>hallucinogenic</neutral>." ) );
    }
}

} // namespace

void ccb::domains::items::food_info( const item &item_self,  const item *food_item, std::vector<iteminfo> &info,
                      const iteminfo_query *parts, int batch, bool debug )
{
    ccb::domains::items::food_info( item_self, food_item, info, parts, batch, debug,
                                    g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::food_info( const item &item_self,  const item *food_item, std::vector<iteminfo> &info,
                      const iteminfo_query *parts, int batch, bool debug,
                      const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    nutrients min_nutr;
    nutrients max_nutr;

    Character &player_character = world->player();
    std::string recipe_exemplar = item_self.get_var( "recipe_exemplar", std::string{} );
    if( recipe_exemplar.empty() ) {
        min_nutr = max_nutr = ccb::domains::character::compute_effective_nutrients( player_character,  *food_item );
    } else {
        std::map<recipe_id, std::pair<nutrients, nutrients>> rec_cache;
        std::tie( min_nutr, max_nutr ) =
            ccb::domains::character::compute_nutrient_range( player_character,  *food_item, recipe_id( recipe_exemplar ), rec_cache );
    }

    bool show_nutr = parts->test( iteminfo_parts::FOOD_NUTRITION ) ||
                     parts->test( iteminfo_parts::FOOD_VITAMINS );
    if( min_nutr != max_nutr && show_nutr ) {
        info.emplace_back(
            "FOOD", _( "Nutrition will <color_cyan>vary with chosen ingredients</color>." ) );
        if( recipe_dict.is_item_on_loop( food_item->typeId() ) ) {
            info.emplace_back(
                "FOOD", _( "Nutrition range cannot be calculated accurately due to "
                           "<color_red>recipe loops</color>." ) );
        }
    }

    if( max_nutr.kcal() != 0 || food_item->get_comestible()->quench != 0 ) {
        if( parts->test( iteminfo_parts::FOOD_NUTRITION ) ) {
            info.emplace_back( "FOOD", _( "<bold>Calories (kcal)</bold>: " ),
                               "", iteminfo::no_newline, min_nutr.kcal() );
            if( max_nutr.kcal() != min_nutr.kcal() ) {
                info.emplace_back( "FOOD", _( "-" ),
                                   "", iteminfo::no_newline, max_nutr.kcal() );
            }
        }
        if( parts->test( iteminfo_parts::FOOD_QUENCH ) ) {
            const std::string space = "  ";
            info.emplace_back( "FOOD", space + _( "Quench: " ),
                               food_item->get_comestible()->quench );
        }
        if( parts->test( iteminfo_parts::FOOD_SATIATION ) ) {
            if( max_nutr.kcal() == min_nutr.kcal() ) {
                info.emplace_back( "FOOD", _( "<bold>Satiety: </bold>" ),
                                   satiety_bar( ccb::domains::character::compute_calories_per_effective_volume( player_character,  *food_item ) ) );
            } else {
                info.emplace_back( "FOOD", _( "<bold>Satiety: </bold>" ),
                                   satiety_bar( ccb::domains::character::compute_calories_per_effective_volume( player_character,  *food_item, &min_nutr ) ),
                                   iteminfo::no_newline
                                 );
                info.emplace_back( "FOOD", _( " - " ),
                                   satiety_bar( ccb::domains::character::compute_calories_per_effective_volume( player_character,  *food_item, &max_nutr ) ) );
            }
        }
    }

    const std::pair<int, int> fun_for_food_item = ccb::domains::character::fun_for( player_character,  *food_item );
    if( fun_for_food_item.first != 0 && parts->test( iteminfo_parts::FOOD_JOY ) ) {
        info.emplace_back( "FOOD", _( "Enjoyability: " ), fun_for_food_item.first );
    }

    if( parts->test( iteminfo_parts::FOOD_HEALTH ) && food_item->get_comestible()->healthy != 0 ) {
        info.emplace_back( "MED", _( "Health: " ),
                           healthy_bar( food_item->get_comestible()->healthy ) );
    }

    if( food_item->get_comestible()->sensitive != 0 &&
        parts->test( iteminfo_parts::FOOD_SENSITIVE ) ) {
        info.emplace_back( "FOOD", _( "Sensitivity: " ), "",
                           iteminfo::show_plus,
                           food_item->get_comestible()->sensitive );
    }

    if( parts->test( iteminfo_parts::FOOD_PORTIONS ) ) {
        info.emplace_back( "FOOD", _( "Portions: " ),
                           std::abs( static_cast<int>( food_item->count() ) * batch ) );
    }
    if( food_item->runtime_state().corpse_ptr() != nullptr && parts->test( iteminfo_parts::FOOD_SMELL ) &&
        ( debug || ( g != nullptr && player_character.has_flag( json_flag_CARNIVORE_DIET ) ) ) ) {
        info.emplace_back( "FOOD", _( "Smells like: " ) + food_item->runtime_state().corpse_ptr()->nname() );
    }

    if( parts->test( iteminfo_parts::FOOD_CONSUME_TIME ) ) {
        info.emplace_back( "FOOD", _( "Consume time: " ),
                           to_string( ccb::domains::character::get_consume_time( player_character,  *food_item ) ) );
    }

    const auto max_nutr_vitamins = sorted_lex( max_nutr.vitamins() );
    const std::string required_vits = enumerate_as_string( max_nutr_vitamins,
    [&]( const std::pair<vitamin_id, int> &v ) {
        return format_food_vitamin_entry( player_character, min_nutr, v, true );
    } );

    const std::string effect_vits = enumerate_as_string( max_nutr_vitamins,
    [&]( const std::pair<vitamin_id, int> &v ) {
        return format_food_vitamin_entry( player_character, min_nutr, v, false );
    } );

    if( !required_vits.empty() && parts->test( iteminfo_parts::FOOD_VITAMINS ) ) {
        info.emplace_back( "FOOD", _( "Vitamins (RDA): " ), required_vits );
    }

    if( !effect_vits.empty() && parts->test( iteminfo_parts::FOOD_VIT_EFFECTS ) ) {
        info.emplace_back( "FOOD", _( "Other contents: " ), effect_vits );
    }

    insert_separation_line( info );
    append_food_safety_info( player_character, food_item, info, parts );
    ccb::domains::items::rot_info( item_self, food_item, info, parts, batch, debug, world );
}

void ccb::domains::items::rot_info( const item &item_self,  const item *const food_item, std::vector<iteminfo> &info,
                     const iteminfo_query *const parts, const int batch, const bool debug )
{
    ccb::domains::items::rot_info( item_self, food_item, info, parts, batch, debug,
                                   g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::rot_info( const item & /*item_self*/,  const item *const food_item, std::vector<iteminfo> &info,
                     const iteminfo_query *const parts, const int /*batch*/, const bool /*debug*/,
                     const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    Character &player_character = world->player();

    if( ccb::domains::items::goes_bad( *(food_item) ) && parts->test( iteminfo_parts::FOOD_ROT ) ) {
        const std::string rot_time = to_string_clipped( ccb::domains::items::get_shelf_life( *(food_item) ) );
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "* This item is <neutral>perishable</neutral>, "
                                             "and at room temperature has an estimated nominal "
                                             "shelf life of <info>%s</info>." ), rot_time ) );

        if( !ccb::domains::items::rotten( *(food_item) ) ) {
            info.emplace_back( "DESCRIPTION", get_freshness_description( *food_item, player_character ) );
        }

        if( food_item->has_flag( flag_FREEZERBURN ) && !ccb::domains::items::rotten( *(food_item) ) &&
            !food_item->has_flag( flag_MUSHY ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* Quality of this food suffers when it's frozen, and it "
                                  "<neutral>will become mushy after thawing out</neutral>." ) );
        }
        if( food_item->has_flag( flag_MUSHY ) && !ccb::domains::items::rotten( *(food_item) ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* It was frozen once and after thawing became <bad>mushy and "
                                  "tasteless</bad>.  It will rot quickly if thawed again." ) );
        }
        if( food_item->has_flag( flag_NO_PARASITES ) &&
            ccb::domains::character::get_greater_skill_or_knowledge_level( player_character,  skill_cooking ) >= 3 ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* It seems that deep freezing <good>killed all "
                                  "parasites</good>." ) );
        }
        if( ccb::domains::items::rotten( *(food_item) ) ) {
            if( player_character.has_bionic( bio_digestion ) ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "This item has started to <neutral>rot</neutral>, "
                                      "but <info>your bionic digestion can tolerate "
                                      "it</info>." ) );
            } else if( player_character.has_flag( json_flag_IMMUNE_SPOIL ) ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "This item has started to <neutral>rot</neutral>, "
                                      "but <info>you can tolerate it</info>." ) );
            } else {
                info.emplace_back( "DESCRIPTION",
                                   _( "This item has started to <bad>rot</bad>. "
                                      "<info>Eating</info> it would be a <bad>very bad "
                                      "idea</bad>." ) );
            }
        }
    }
}

void ccb::domains::items::magazine_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                          bool debug )
{
    ccb::domains::items::magazine_info( item_self, info, parts, batch, debug,
                                        g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::magazine_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /*batch*/,
                          bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    if( !item_self.is_magazine() || item_self.has_flag( flag_NO_RELOAD ) || item_self.is_tool() ) {
        return;
    }

    if( parts->test( iteminfo_parts::MAGAZINE_COMPATIBLE_GUNS ) &&
        islot_magazine::compatible_guns.find( item_self.typeId() ) != islot_magazine::compatible_guns.end() ) {
        const auto compare = []( const auto & lhs, const auto & rhs ) {
            return localized_compare( lhs, rhs );
        };
        std::set<std::string, decltype( compare )> compatible_guns( compare );

        for( const itype_id &gun_type_id : islot_magazine::compatible_guns[item_self.typeId()] ) {
            const itype &gun_type = gun_type_id.obj();
            if( options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                                   "SHOW_GUN_VARIANTS" ) ) {
                if( gun_type.variants.empty() ) {
                    compatible_guns.insert( gun_type.nname( 1 ) );
                }
                for( const itype_variant_data &variant_type : gun_type.variants ) {
                    compatible_guns.insert( variant_type.alt_name.translated() );
                }
            } else {
                compatible_guns.insert( gun_type.nname( 1 ) );
            }
        }

        if( !compatible_guns.empty() ) {
            const std::string mag_names = enumerate_as_string( compatible_guns );
            info.emplace_back( "MAGAZINE", _( "<bold>Compatible guns</bold>: " ) + mag_names );
            insert_separation_line( info );
        }
    }
    if( parts->test( iteminfo_parts::MAGAZINE_CAPACITY ) ) {
        for( const ammotype &at : item_self.ammo_types() ) {
            const std::string fmt = string_format( n_gettext( "<num> round of %s",
                "<num> rounds of %s", ccb::domains::items::ammo_capacity( item_self, at, false, world ) ),
                                                   at->name() );
            info.emplace_back( "MAGAZINE", _( "Capacity: " ), fmt, iteminfo::no_flags,
                               ccb::domains::items::ammo_capacity( item_self, at, false, world ) );
        }
    }
    if( parts->test( iteminfo_parts::MAGAZINE_COMPATABILITY ) ) {
        for( const ammotype &at : item_self.ammo_types() ) {
            std::string ammo_details = ccb::domains::items::print_ammo( item_self,  at );
            if( !ammo_details.empty() ) {
                info.emplace_back( "MAGAZINE", _( "Variants: " ), ammo_details, iteminfo::no_flags );
            }

        }
    }
    if( parts->test( iteminfo_parts::MAGAZINE_RELOAD ) && item_self.type->magazine ) {
        info.emplace_back( "MAGAZINE", _( "Reload time: " ), _( "<num> moves per round" ),
                           iteminfo::lower_is_better, item_self.type->magazine->reload_time );
    }
    insert_separation_line( info );
}



static std::string ammo_by_barrel_info( const islot_ammo &ammo )
{
    std::string info;

    const units::length small = 150_mm;
    const units::length medium = 400_mm;
    const units::length large = 600_mm;
    const int small_damage = static_cast<int>( ammo.damage.di_considering_length(
            small ).total_damage() ) ;
    const int medium_damage = static_cast<int>( ammo.damage.di_considering_length(
            medium ).total_damage() ) ;
    const int large_damage = static_cast<int>( ammo.damage.di_considering_length(
            large ).total_damage() ) ;

    const float small_dispersion = static_cast<int>( ammo.dispersion_considering_length(
            small ) ) / 100.0 ;
    const float medium_dispersion = static_cast<int>( ammo.dispersion_considering_length(
            medium ) ) / 100.0 ;
    const float large_dispersion = static_cast<int>( ammo.dispersion_considering_length(
            large ) ) / 100.0 ;

    const bool pellets = ammo.count > 1;
    const int pellet_count = ammo.count;

    if( small_damage != medium_damage || medium_damage != large_damage ||
        small_dispersion != medium_dispersion || medium_damage != large_dispersion ) {

        const std::string small_string = string_format( "<info>%d %s</info>",
            convert_length( small ), length_units( small ) );
        const std::string medium_string = string_format( "<info>%d %s</info>",
            convert_length( medium ), length_units( medium ) );
        const std::string large_string = string_format( "<info>%d %s</info>",
            convert_length( large ), length_units( large ) );
        if( pellets ) {
            const int small_shot_damage =  static_cast<int>( ammo.shot_damage.di_considering_length(
                    small ).total_damage() ) * pellet_count ;
            const int medium_shot_damage =  static_cast<int>( ammo.shot_damage.di_considering_length(
                    medium ).total_damage() ) * pellet_count ;
            const int large_shot_damage =  static_cast<int>( ammo.shot_damage.di_considering_length(
                    large ).total_damage() ) * pellet_count ;

            info += string_format( "%s;%s;%s;%s\n", _( "Length" ), _( "Point blank damage" ),
                                   _( "Total" ), _( "Dispersion" ) );
            info += string_format( "%s;<color_c_yellow>%d</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA\n",
                                   small_string, small_damage, small_shot_damage, small_dispersion );
            info += string_format( "%s;<color_c_yellow>%d</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA\n",
                                   medium_string, medium_damage, medium_shot_damage, medium_dispersion );
            info += string_format( "%s;<color_c_yellow>%d</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA",
                                   large_string, large_damage, large_shot_damage, large_dispersion );
        } else {
            info += string_format( "%s;%s;%s\n", _( "Length" ), _( "Damage" ), _( "Dispersion" ) );
            info += string_format( "<color_c_yellow>%s</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA\n",
                                   small_string, small_damage, small_dispersion );
            info += string_format( "<color_c_yellow>%s</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA\n",
                                   medium_string, medium_damage, medium_dispersion );
            info += string_format( "<color_c_yellow>%s</color>;<color_c_yellow>%d</color>;<color_c_yellow>%.2f</color> MOA",
                                   large_string, large_damage, large_dispersion );
        }
    }
    return info;
}

void ccb::domains::items::ammo_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /* batch */,
                      bool /* debug */ )
{
    // Skip this section for guns and items without ammo data
    if( item_self.is_gun() || !ccb::domains::items::has_ammo_data( item_self ) ||
        !parts->test( iteminfo_parts::AMMO_REMAINING_OR_TYPES ) ) {
        return;
    }

    const islot_ammo &ammo = *ccb::domains::items::ammo_data( item_self )->ammo;
    if( !ammo.damage.empty() || ammo.force_stat_display ) {
        if( item_self.is_ammo() ) {
            info.emplace_back( "AMMO", _( "<bold>Ammunition type</bold>: " ), item_self.ammo_type()->name() );
        } else if( item_self.ammo_remaining( ) > 0 ) {
            info.emplace_back( "AMMO", _( "<bold>Ammunition</bold>: " ),
                               ccb::domains::items::ammo_data( item_self )->nname( item_self.ammo_remaining( ) ) );
        }

        if( ( !ammo.damage.empty() && ammo.damage.damage_units.front().amount > 0 )
            ||
            ( !ammo.shot_damage.empty() && ammo.shot_damage.damage_units.front().amount > 0 ) ) {
            const int ammo_damage = ammo.damage.total_damage();
            const bool pellets = ammo.count > 1;
            const int pellet_count = ammo.count;
            const int pellet_damage = ammo.shot_damage.total_damage();

            if( parts->test( iteminfo_parts::AMMO_DAMAGE_PELLETS ) && pellets ) {
                // if shotshell, ammo_damage is your point blank damage, and anything further is pellets x damage of a single pellet
                info.emplace_back( "AMMO", _( "Point blank damage" ), ": <num>",
                                   iteminfo::no_flags, ammo_damage );
                info.emplace_back( "AMMO", "damage_per_pellet", _( "<num> per pellet" ),
                                   iteminfo::no_newline | iteminfo::no_name, pellet_damage );
                info.emplace_back( "AMMO", ", ", iteminfo::no_newline );
                info.emplace_back( "AMMO", "amount_of_pellets", _( "<num> pellets" ),
                                   iteminfo::no_newline | iteminfo::no_name, pellet_count );
                info.emplace_back( "AMMO", " = ", iteminfo::no_newline );
            } else if( parts->test( iteminfo_parts::AMMO_DAMAGE_VALUE ) ) {
                info.emplace_back( "AMMO", _( "Ranged damage" ), ": ",
                                   iteminfo::no_newline );
            }

            if( parts->test( iteminfo_parts::AMMO_DAMAGE_TOTAL ) ) {
                info.emplace_back( "AMMO", "final_damage", "<num>", iteminfo::no_name,
                                   pellets ? ( pellet_damage * pellet_count ) : ammo_damage );
            }
        }

        const std::string space = "  ";
        const float multiplier = ammo.damage.empty() ? 1.0f :
                                 ammo.damage.damage_units.front().unconditional_damage_mult;

        if( multiplier != 1.0f && parts->test( iteminfo_parts::AMMO_DAMAGE_PROPORTIONAL ) ) {
            info.emplace_back( "AMMO", _( "Damage multiplier: " ), "",
                               iteminfo::is_decimal, multiplier );
        }
        if( parts->test( iteminfo_parts::AMMO_DAMAGE_AP ) ) {
            info.emplace_back( "AMMO", _( "Armor-pierce: " ), get_ranged_pierce( ammo ) );
        }
        if( parts->test( iteminfo_parts::AMMO_DAMAGE_RANGE ) ) {
            info.emplace_back( "AMMO", _( "Range: " ), "<num>" + space,
                               iteminfo::no_newline, ammo.range );
        }
        if( ammo.range_multiplier != 1.0f && parts->test( iteminfo_parts::AMMO_DAMAGE_RANGE_MULTIPLIER ) ) {
            info.emplace_back( "AMMO", _( "Range Multiplier: " ), "<num>",
                               iteminfo::is_decimal, ammo.range_multiplier );
        }
        if( parts->test( iteminfo_parts::AMMO_DAMAGE_DISPERSION ) ) {
            info.emplace_back( "AMMO", _( "Dispersion: " ), "<num> MOA",
                               iteminfo::is_decimal | iteminfo::lower_is_better, ammo.dispersion / 100.0 );
        }
        if( parts->test( iteminfo_parts::AMMO_DAMAGE_RECOIL ) ) {
            info.emplace_back( "AMMO", _( "Recoil: " ), "<num> MOA",
                               iteminfo::is_decimal | iteminfo::lower_is_better | iteminfo::no_newline, ammo.recoil / 100.0 );
        }
        if( parts->test( iteminfo_parts::AMMO_DAMAGE_CRIT_MULTIPLIER ) ) {
            info.emplace_back( "AMMO", space + _( "Critical multiplier: " ), ammo.critical_multiplier );
        }
        if( ( ammo.damage.has_damage_by_barrel() || ammo.shot_damage.has_damage_by_barrel() ) &&
            parts->test( iteminfo_parts::AMMO_BARREL_DETAILS ) ) {
            info.emplace_back( "AMMO", _( "Damage and dispersion by barrel length: " ) );
            info.emplace_back( "AMMO", ammo_by_barrel_info( ammo ), iteminfo::is_table );
        }
    }

    std::vector<std::string> fx;
    if( ammo.ammo_effects.count( ammo_effect_RECYCLED ) &&
        parts->test( iteminfo_parts::AMMO_FX_RECYCLED ) ) {
        fx.emplace_back(
            _( "This ammo has been <bad>hand-loaded</bad>, "
               "which resulted in slightly inferior performance compared to factory-produced ammo." ) );
    }
    if( ammo.ammo_effects.count( ammo_effect_MATCHHEAD ) &&
        parts->test( iteminfo_parts::AMMO_FX_BLACKPOWDER ) ) {
        fx.emplace_back(
            _( "This ammo has been loaded with <bad>matchhead powder</bad>, and will quickly "
               "clog and rust most guns like blackpowder, but will also rarely cause the gun damage from pressure spikes." ) );
    } else if( ammo.ammo_effects.count( ammo_effect_BLACKPOWDER ) &&
               parts->test( iteminfo_parts::AMMO_FX_BLACKPOWDER ) ) {
        fx.emplace_back(
            _( "This ammo has been loaded with <bad>blackpowder</bad>, and will quickly "
               "clog up most guns, and cause rust if the gun is not cleaned." ) );
    }
    if( ammo.recovery_chance > 0 && parts->test( iteminfo_parts::AMMO_FX_RECOVER ) ) {
        if( ammo.recovery_chance <= 25 ) {
            fx.emplace_back( _( "Stands a <bad>very low</bad> chance of remaining intact once fired." ) );
        } else if( ammo.recovery_chance <= 50 ) {
            fx.emplace_back( _( "Stands a <bad>low</bad> chance of remaining intact once fired." ) );
        } else if( ammo.recovery_chance <= 75 ) {
            fx.emplace_back( _( "Stands a <bad>somewhat low</bad> chance of remaining intact once fired." ) );
        } else if( ammo.recovery_chance <= 99 ) {
            fx.emplace_back( _( "Stands a <good>decent</good> chance of remaining intact once fired." ) );
        } else  if( ammo.recovery_chance == 100 ) {
            fx.emplace_back( _( "Will remaining intact once fired." ) );
        }
    }
    if( ( ammo.ammo_effects.count( ammo_effect_INCENDIARY ) ||
          ammo.ammo_effects.count( ammo_effect_IGNITE ) ) &&
        parts->test( iteminfo_parts::AMMO_FX_INCENDIARY ) ) {
        fx.emplace_back( _( "This ammo <neutral>may start fires</neutral>." ) );
    }
    if( !fx.empty() ) {
        insert_separation_line( info );
        for( const std::string &e : fx ) {
            info.emplace_back( "AMMO", e );
        }
    }
}


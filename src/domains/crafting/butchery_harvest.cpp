#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_internal.h"
#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <list>
#include <utility>
#include "activities/activity_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_uid.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/items/inventory_transaction.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const harvest_drop_type_id harvest_drop_blood( "blood" );
static const harvest_drop_type_id harvest_drop_bone( "bone" );
static const harvest_drop_type_id harvest_drop_flesh( "flesh" );
static const harvest_drop_type_id harvest_drop_offal( "offal" );
static const harvest_drop_type_id harvest_drop_skin( "skin" );
static const itype_id itype_burnt_out_bionic( "burnt_out_bionic" );
static const itype_id itype_demihuman_flesh( "demihuman_flesh" );
static const itype_id itype_human_flesh( "human_flesh" );
static const itype_id itype_mutant_human_flesh( "mutant_human_flesh" );
static const proficiency_id proficiency_prof_butchering_adv( "prof_butchering_adv" );
static const proficiency_id proficiency_prof_butchering_basic( "prof_butchering_basic" );
static const proficiency_id proficiency_prof_dissect_humans( "prof_dissect_humans" );
static const proficiency_id proficiency_prof_physiology( "prof_physiology" );
static const proficiency_id proficiency_prof_skinning_adv( "prof_skinning_adv" );
static const proficiency_id proficiency_prof_skinning_basic( "prof_skinning_basic" );
static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );
static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_survival( "survival" );
static const species_id species_HUMAN( "HUMAN" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static bool is_human_autopsy_corpse( const mtype &corpse )
{
    // NO A BUG: don't try to be clever and "fix" it.
    if( corpse.id == mtype_id::NULL_ID() || corpse.in_species( species_HUMAN ) ) {
        for( const harvest_entry &entry : corpse.harvest->entries() ) {
            // It also counts if zombie human can be butchered out human flesh.
            if( entry.type == harvest_drop_flesh &&
                ( entry.drop == itype_human_flesh.str() ||
                  entry.drop == itype_mutant_human_flesh.str() ||
                  entry.drop == itype_demihuman_flesh.str() ) ) {
                return true;
            }
        }
    }
    return false;
}

static bool check_butcher_dissect( const int roll, const ccb::sim::WorldRuntime *world )
{
    // Failure rates for dissection rolls
    // 100% at roll 0, 66% at roll 1, 50% at roll 2, 40% @ 3, 33% @ 4, 28% @ 5, ... , 16% @ 10
    // Roll is roughly a rng(0, -3 + 1st_aid + fine_cut_quality + 1/2 electronics + small_dex_bonus)
    // Roll is reduced by corpse damage level, but to no less then 0
    add_msg_debug( debugmode::DF_ACT_BUTCHER, "Roll = %i", roll );
    add_msg_debug( debugmode::DF_ACT_BUTCHER, "Failure chance = %f%%",
                   ( 10.0f / ( 10.0f + roll * 5.0f ) ) * 100.0f );
    const bool failed = ccb::sim::random::ratio( world, 10, ( 10 + roll * 5 ) );
    return !failed;
}

static void butcher_dissect_item( const ccb::sim::WorldRuntime *const world, const item &what,
                                  const tripoint_bub_ms &pos, const time_point &age, const int roll,
                                  std::vector<butchery_product> &products )
{
    if( roll < 0 ) {
        return;
    }
    const bool success = check_butcher_dissect( roll, world );
    if( ccb::domains::items::is_bionic( what ) && !success ) {
        item burnt_out_cbm( itype_burnt_out_bionic, age );
        ccb::sim::messages::push( world, m_good, _( "You discover a %s!" ), burnt_out_cbm.tname() );
        products.push_back( { std::move( burnt_out_cbm ), pos, false, true } );
    } else if( success ) {
        ccb::sim::messages::push( world, m_good, _( "You discover a %s!" ), what.tname() );
        products.push_back( { what, pos, false, true } );
    }
}

static int corpse_damage_effect( int weight, const harvest_drop_type_id &entry_type,
                                 int damage_level )
{
    const float slight_damage = 0.9f;
    const float damage = 0.75f;
    const float high_damage = 0.5f;
    const int destroyed = 0;

    switch( damage_level ) {
        case 2:
            // "damaged"
            if( entry_type == harvest_drop_offal ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_skin ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * slight_damage );
            }
            break;
        case 3:
            // "mangled"
            if( entry_type == harvest_drop_offal ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_skin ) {
                return std::round( weight * high_damage );
            }
            if( entry_type == harvest_drop_bone ) {
                return std::round( weight * slight_damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * damage );
            }
            break;
        case 4:
            // "pulped"
            if( entry_type == harvest_drop_offal ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_skin ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_bone ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * high_damage );
            }
            break;
        default:
            // "bruised" modifier is almost impossible to avoid; also includes no modifier (zero damage)
            break;
    }
    return weight;
}

static int butchery_dissect_skill_level( Character &you, int tool_quality,
        const harvest_drop_type_id &htype )
{
    // DISSECT has special case factor calculation and results.
    if( htype.is_valid() ) {
        float sk_total = 0;
        int sk_count = 0;
        for( const skill_id &sk : htype->get_harvest_skills() ) {
            sk_total += ccb::domains::character::get_average_skill_level( you,  sk );
            sk_count++;
        }
        return round( ( sk_total + tool_quality ) / ( sk_count > 0 ? sk_count : 1 ) );
    }
    return round( ccb::domains::character::get_average_skill_level( you,  skill_survival ) );
}

int roll_butchery_dissect( int skill_level, int dex, int tool_quality,
                           const ccb::sim::WorldRuntime *world )
{
    double skill_shift = 0.0;
    ///\EFFECT_SURVIVAL randomly increases butcher rolls
    skill_shift += rng_float( world,  0, skill_level - 3 );
    ///\EFFECT_DEX >8 randomly increases butcher rolls, slightly, <8 decreases
    skill_shift += rng_float( world,  0, dex - 8 ) / 4.0;

    if( tool_quality < 0 ) {
        skill_shift -= rng_float( world,  0, -tool_quality / 5.0 );
    } else {
        skill_shift += std::min( tool_quality, 4 );
    }

    return static_cast<int>( std::round( skill_shift ) );
}

// A number between 0 and 1 that represents how much usable material can be harvested
// as a fraction of the maximum possible amount.
static double butchery_dissect_yield_mult( int skill_level, int dex, int tool_quality )
{
    const double skill_score = skill_level / 10.0;
    const double tool_score = ( tool_quality + 50.0 ) / 100.0;
    const double dex_score = dex / 20.0;
    return 0.5 * clamp( skill_score, 0.0, 1.0 ) +
           0.3 * clamp( tool_score, 0.0, 1.0 ) +
           0.2 * clamp( dex_score, 0.0, 1.0 );
}

static std::vector<item> create_charge_items( const itype *drop, int count,
        const harvest_entry &entry, const item *corpse_item, const Character &you )
{
    std::vector<item> objs;
    while( count > 0 ) {
        item obj( drop, calendar::now( you.world() ), 1 );
        obj.charges = std::min( count, default_tile_volume / obj.volume() );
        count -= obj.charges;

        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj,  corpse_item->temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj,  ccb::domains::items::get_rot( *( corpse_item ) ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::set_fault( obj,  flt, false, nullptr, true );
        }
        if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
            activity_helpers::mark_activity_item( obj, you );

        }
        objs.push_back( obj );
    }
    return objs;
}

static bool apply_harvest_entry_action_modifiers(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const harvest_entry &entry, int &roll, const ccb::sim::WorldRuntime *world )
{
    if( action == butcher_type::QUICK ) {
        if( entry.type == harvest_drop_flesh ) {
            roll /= 4;
        } else if( entry.type == harvest_drop_bone ) { // NOLINT(bugprone-branch-clone)
            roll /= 2;
        } else if( mt.size >= creature_size::medium && entry.type == harvest_drop_skin ) {
            roll /= 2;
        } else if( entry.type == harvest_drop_offal ) {
            roll /= 5;
        } else {
            return false;
        }
    }
    if( action == butcher_type::DISMEMBER ) {
        roll = 0;
    }
    if( action == butcher_type::FIELD_DRESS ) {
        if( entry.type == harvest_drop_bone ) {
            roll = ccb::sim::random::range( world,  0, roll / 2 );
        }
        if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_skin ) {
            return false;
        }
    }
    if( action == butcher_type::BLEED && entry.type != harvest_drop_blood ) {
        return false;
    }
    if( action == butcher_type::SKIN ) {
        if( entry.type != harvest_drop_skin ) {
            return false;
        }
        if( corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
            roll = ccb::sim::random::range( world,  0, roll );
        }
    }
    if( ( action == butcher_type::FULL || action == butcher_type::QUICK ) &&
        corpse_item.has_flag( flag_FIELD_DRESS ) ) {
        if( entry.type == harvest_drop_offal ) {
            return false;
        }
        if( entry.type == harvest_drop_bone ) {
            roll = ( roll / 2 ) + ccb::sim::random::range( world,  roll / 2, roll );
        }
    }
    if( ( action == butcher_type::FULL || action == butcher_type::QUICK ) &&
        corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
        if( entry.type == harvest_drop_offal ) {
            return false;
        }
        if( entry.type == harvest_drop_bone ) {
            roll = ( roll / 2 ) + ccb::sim::random::range( world,  roll / 2, roll );
        }
        if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_skin ) {
            roll = ccb::sim::random::range( world,  0, roll );
        }
    }
    if( corpse_item.has_flag( flag_QUARTERED ) ) {
        roll /= 4;
    }
    return true;
}

static void emit_harvest_drop_products(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const harvest_entry &entry, const itype *drop, int roll,
    const tripoint_bub_ms &corpse_loc, Character &you,
    std::vector<butchery_product> &products )
{
    const translation msg = action == butcher_type::FIELD_DRESS ?
                            entry.type->field_dress_msg( roll > 0 ) :
                            action == butcher_type::QUICK || action == butcher_type::FULL ||
                            action == butcher_type::DISMEMBER ? entry.type->butcher_msg( roll > 0 ) : translation();
    if( !msg.empty() ) {
        you.add_msg_if_player( m_bad, msg.translated() );
    }
    if( roll <= 0 ) {
        you.add_msg_if_player( m_bad, _( "You fail to harvest: %s" ), drop->nname( 1 ) );
        return;
    }
    if( drop->phase == phase_id::LIQUID ) {
        item obj( drop, calendar::now( you.world() ), roll );
        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj, corpse_item.temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj, ccb::domains::items::get_rot( corpse_item ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::remove_fault( obj, flt );
        }
        if( action != butcher_type::BLEED ) {
            if( !corpse_item.has_flag( flag_BLED ) ) {
                products.push_back( { std::move( obj ), corpse_loc } );
            }
        } else {
            products.push_back( { std::move( obj ), corpse_loc, true } );
        }
    } else if( drop->count_by_charges() ) {
        std::vector<item> objs = create_charge_items( drop, roll, entry, &corpse_item, you );
        for( item &obj : objs ) {
            products.push_back( { obj, corpse_loc } );
        }
    } else {
        item obj( drop, calendar::now( you.world() ) );
        ccb::domains::items::set_mtype( obj, &mt );
        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj, corpse_item.temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj, ccb::domains::items::get_rot( corpse_item ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::remove_fault( obj, flt );
        }
        if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
            activity_helpers::mark_activity_item( obj, you );
        }
        for( int i = 0; i != roll; ++i ) {
            products.push_back( { obj, corpse_loc } );
        }
    }
    if( drop->phase != phase_id::LIQUID || action == butcher_type::BLEED ) {
        you.add_msg_if_player( m_good, _( "You harvest: %s" ), drop->nname( roll ) );
    }
}

static bool train_butchery_proficiencies(
    const butcher_type action, const mtype &mt, const int practice, const int tool_quality,
    const time_duration &moves_total, Character &you, const std::function<bool()> &continuing )
{
    if( action == butcher_type::DISSECT ) {
        you.practice( skill_firstaid, std::max( 0, practice ), mt.size + std::min( tool_quality, 3 ) + 2 );
        if( !continuing() ) {
            return false;
        }
        mt.families.practice_dissect( you );
        if( !continuing() ) {
            return false;
        }
        if( is_human_autopsy_corpse( mt ) ) {
            if( you.has_proficiency( proficiency_prof_physiology ) ) {
                const time_duration dur = mt.in_species( species_ZOMBIE ) ? moves_total * 0.15 : moves_total;
                you.practice_proficiency( proficiency_prof_dissect_humans, dur );
            } else {
                you.practice_proficiency( proficiency_prof_physiology, moves_total * 0.15 );
            }
            if( !continuing() ) {
                return false;
            }
        }
    } else {
        you.practice( skill_survival, std::max( 0, practice ), std::max( mt.size - creature_size::medium,
                      0 ) + 4 );
        if( !continuing() ) {
            return false;
        }
    }

    const bool has_meat_or_offal = mt.harvest->has_entry_type( harvest_drop_flesh ) ||
                                   mt.harvest->has_entry_type( harvest_drop_offal );
    const bool has_skin = mt.harvest->has_entry_type( harvest_drop_skin );
    struct prof_step {
        butcher_type type;
        bool condition;
        const proficiency_id *basic;
        const proficiency_id *adv;
        double weight;
    };
    const std::array<prof_step, 6> steps = {{
            { butcher_type::FULL, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 0.4 },
            { butcher_type::FULL, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 0.4 },
            { butcher_type::QUICK, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 0.7 },
            { butcher_type::QUICK, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 0.15 },
            { butcher_type::FIELD_DRESS, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 1.0 },
            { butcher_type::SKIN, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 1.0 }
        }
    };
    for( const prof_step &s : steps ) {
        if( action == s.type && s.condition ) {
            const proficiency_id &target_prof = you.has_proficiency( *s.basic ) ? *s.adv : *s.basic;
            you.practice_proficiency( target_prof, s.weight == 1.0 ? moves_total : moves_total * s.weight );
            if( !continuing() ) {
                return false;
            }
        }
    }
    return true;
}

static void collect_butchery_leftovers(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const int monster_weight, int monster_weight_remaining,
    const tripoint_bub_ms &corpse_loc, Character &you,
    std::vector<butchery_product> &products )
{
    monster_weight_remaining -= monster_weight / 5;
    if( monster_weight_remaining <= 0 || action == butcher_type::BLEED ) {
        return;
    }
    monster_weight_remaining = ccb::sim::items::apply_butchery_unusable_deduction(
                                   monster_weight_remaining, monster_weight,
                                   action == butcher_type::FIELD_DRESS, action == butcher_type::SKIN,
                                   corpse_item.has_flag( flag_FIELD_DRESS ) ||
                                   corpse_item.has_flag( flag_FIELD_DRESS_FAILED ),
                                   corpse_item.has_flag( flag_QUARTERED ),
                                   corpse_item.has_flag( flag_SKINNED ) );
    const itype_id &leftover_id = mt.harvest->leftovers;
    const int item_charges = monster_weight_remaining / to_gram( item::find_type(
                                 leftover_id )->weight );
    if( item_charges <= 0 ) {
        return;
    }
    item ruined_parts( leftover_id, calendar::now( you.world() ) );
    ccb::domains::items::set_mtype( ruined_parts, &mt );
    ccb::domains::items::set_item_temperature( ruined_parts, corpse_item.temperature );
    ccb::domains::items::set_rot( ruined_parts, ccb::domains::items::get_rot( corpse_item ) );
    if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
        activity_helpers::mark_activity_item( ruined_parts, you );
    }
    for( int i = 0; i < item_charges; ++i ) {
        products.push_back( { ruined_parts, corpse_loc } );
    }
}

static void collect_butchery_hidden_items(
    const butcher_type action, item &corpse_item, const int tool_quality,
    Character &you, std::vector<butchery_product> &products )
{
    if( action == butcher_type::FIELD_DRESS || action == butcher_type::SKIN ||
        action == butcher_type::BLEED || action == butcher_type::DISMEMBER ) {
        return;
    }
    for( item *content : corpse_item.all_items_top( pocket_type::CONTAINER ) ) {
        if( ( roll_butchery_dissect( round( ccb::domains::character::get_average_skill_level( you,
                                            skill_survival ) ),
                                     you.get_dex(), tool_quality ) + 10 ) * 5 > ccb::sim::random::range( you.world(),  0, 100 ) ) {
            you.add_msg_if_player( m_good, _( "You discover a %1$s in the %2$s!" ), content->tname(),
                                   ccb::domains::items::get_mtype( corpse_item )->nname() );
            products.push_back( { *content, you.pos_bub() } );
        } else if( ccb::domains::items::is_bionic( *content ) ) {
            products.push_back( { item( itype_burnt_out_bionic, calendar::now( you.world() ) ), you.pos_bub() } );
        }
    }
}

struct butchery_harvest_loop_context {
    butcher_type action;
    const item &corpse_item;
    const mtype &mt;
    int tool_quality;
    int entry_count;
    int monster_weight;
    double butch_basic;
    double skin_basic;
    double skin_adv;
    tripoint_bub_ms corpse_loc;
    Character &you;
    std::vector<butchery_product> &products;
    int &monster_weight_remaining;
    int &practice;
};

static void collect_butchery_harvest_entry( const butchery_harvest_loop_context &ctx,
        const harvest_entry &entry )
{
    const int skill_level = butchery_dissect_skill_level( ctx.you, ctx.tool_quality, entry.type );
    const int butchery = roll_butchery_dissect( skill_level, ctx.you.get_dex(), ctx.tool_quality );
    ctx.practice += ( 4 + butchery ) / ctx.entry_count;
    const float min_num = entry.base_num.first + butchery * entry.scale_num.first;
    const float max_num = entry.base_num.second + butchery * entry.scale_num.second;

    int roll = 0;
    if( entry.mass_ratio != 0.00f ) {
        roll = static_cast<int>( std::round( entry.mass_ratio * ctx.monster_weight ) );
        roll = corpse_damage_effect( roll, entry.type, ctx.corpse_item.damage_level() );
    } else {
        roll = std::min<int>( entry.max, std::round( rng_float( ctx.you.world(), min_num, max_num ) ) );
        roll = std::max<int>( corpse_damage_effect( roll, entry.type, ctx.corpse_item.damage_level() ),
                              entry.base_num.first );
    }
    const itype *drop = entry.type->is_itype() ? item::find_type( itype_id( entry.drop ) ) : nullptr;
    if( ctx.corpse_item.has_flag( flag_GIBBED ) && ( entry.type == harvest_drop_flesh ||
            entry.type == harvest_drop_bone ) ) {
        roll /= 2;
    }
    if( ( ctx.corpse_item.has_flag( flag_SKINNED ) || ctx.corpse_item.has_flag( flag_QUARTERED ) ) &&
        entry.type == harvest_drop_skin ) {
        return;
    }
    if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_offal ) {
        roll /= 1 + ( 0.15 * ( 1 - ctx.butch_basic ) );
    }
    if( entry.type == harvest_drop_skin ) {
        roll /= 1 + ( 2 * ( 1 - ctx.skin_basic ) );
        roll /= 1 + ( 0.15 * ( 1 - ctx.skin_adv ) );
    }
    if( !apply_harvest_entry_action_modifiers( ctx.action, ctx.corpse_item, ctx.mt, entry, roll,
            ctx.you.world() ) ) {
        return;
    }
    if( drop != nullptr ) {
        if( entry.mass_ratio != 0.00f ) {
            roll *= butchery_dissect_yield_mult( skill_level, ctx.you.get_dex(), ctx.tool_quality );
            ctx.monster_weight_remaining -= roll;
            roll = std::ceil( static_cast<double>( roll ) * 1000.0 / to_milligram( drop->weight ) );
        } else {
            ctx.monster_weight_remaining -= roll * to_gram( drop->weight );
        }
        emit_harvest_drop_products( ctx.action, ctx.corpse_item, ctx.mt, entry, drop, roll,
                                    ctx.corpse_loc, ctx.you, ctx.products );
    }
    ctx.practice++;
}

static std::string_view butcher_action_name( const butcher_type action )
{
    switch( action ) {
        case butcher_type::BLEED:
            return "BLEED";
        case butcher_type::QUICK:
            return "QUICK";
        case butcher_type::FULL:
            return "FULL";
        case butcher_type::FIELD_DRESS:
            return "FIELD_DRESS";
        case butcher_type::SKIN:
            return "SKIN";
        case butcher_type::QUARTER:
            return "QUARTER";
        case butcher_type::DISMEMBER:
            return "DISMEMBER";
        case butcher_type::DISSECT:
            return "DISSECT";
        case butcher_type::NUM_TYPES:
            break;
    }
    return "FULL";
}

static void rebuild_butchery_products_from_plan(
    const butcher_type action, const item &corpse_item,
    const tripoint_bub_ms &corpse_loc, Character &you,
    const std::vector<ccb::sim::scripting::MonsterDropEntry> &entries,
    std::vector<butchery_product> &products )
{
    products.clear();
    const harvest_entry empty_entry;
    for( const ccb::sim::scripting::MonsterDropEntry &entry : entries ) {
        const itype_id drop_id( entry.item_id );
        if( entry.amount <= 0 || !drop_id.is_valid() ) {
            continue;
        }
        const itype *const drop = item::find_type( drop_id );
        const tripoint_bub_ms loc = entry.drop_at_actor ? you.pos_bub() : corpse_loc;
        if( drop->phase == phase_id::LIQUID || drop->count_by_charges() ) {
            const bool collect = action == butcher_type::BLEED && drop->phase == phase_id::LIQUID;
            for( item &obj : create_charge_items( drop, entry.amount, empty_entry, &corpse_item, you ) ) {
                products.push_back( { std::move( obj ), loc, collect } );
            }
            continue;
        }
        item obj( drop, calendar::now( you.world() ) );
        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj, corpse_item.temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj, ccb::domains::items::get_rot( corpse_item ) );
            }
        }
        if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
            activity_helpers::mark_activity_item( obj, you );
        }
        for( int i = 0; i < entry.amount; ++i ) {
            products.push_back( { obj, loc } );
        }
    }
}

template<typename ContinueFn>
static bool apply_butchery_harvest_hook(
    const butchery_data &bt, const item &corpse_item, const mtype &mt,
    const tripoint_bub_ms &corpse_loc, Character &you,
    std::vector<butchery_product> &products, ContinueFn &&continuing )
{
    ccb::sim::scripting::IDomainScriptPort &script_port =
        ccb::sim::scripting::domain_script_port( you.world() );
    if( !script_port.has_native_hook( "on_butchery_harvest" ) || !bt.corpse ||
        bt.corpse.get_item() == nullptr ) {
        return true;
    }
    std::vector<ccb::sim::scripting::MonsterDropEntry> defaults;
    defaults.reserve( products.size() );
    for( const butchery_product &prod : products ) {
        defaults.push_back( {
            prod.value.typeId().str(),
            prod.value.count_by_charges() ? std::max( 1, prod.value.charges ) : 1,
            prod.position == you.pos_bub() &&prod.position != corpse_loc
        } );
    }
    const ccb::sim::scripting::ButcheryHarvestPlan plan =
        script_port.dispatch_butchery_harvest(
            you, *bt.corpse.get_item(), mt.id.str(), butcher_action_name( bt.b_type ), defaults );
    if( !continuing() ) {
        return false;
    }
    if( !plan.allowed ) {
        products.clear();
    } else if( plan.products_replaced ) {
        rebuild_butchery_products_from_plan(
            bt.b_type, corpse_item, corpse_loc, you, plan.products, products );
    }
    return true;
}

std::optional<bool> butchery_detail::collect_butchery_products( const butchery_data &bt,
        Character &you,
        std::vector<butchery_product> &products )
{
    const character_action_guard lifetime( you );
    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    const auto origin = you.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && you.mind().activity.identity_generation() == generation &&
               you.pos_abs() == origin && bt.corpse;
    };
    const butcher_type action = bt.b_type;
    item corpse_item = *bt.corpse.get_item();
    const mtype &mt = *ccb::domains::items::get_mtype( corpse_item );
    const int tool_quality = you.max_quality( action == butcher_type::DISSECT ? qual_CUT_FINE :
                             qual_BUTCHER, pickup_range );

    if( action != butcher_type::DISSECT &&
        roll_butchery_dissect( round( ccb::domains::character::get_average_skill_level( you,
                                      skill_survival ) ),
                               you.get_dex(), tool_quality ) <= ( -15 ) && ccb::sim::random::chance( you.world(),  2 ) ) {
        return false;
    }

    you.add_msg_if_player( m_neutral, mt.harvest->message() );
    int monster_weight = to_gram( mt.weight );
    monster_weight += std::round( monster_weight * rng_float( you.world(),  -0.1, 0.1 ) );
    if( corpse_item.has_flag( flag_QUARTERED ) ) {
        monster_weight *= 0.95;
    }
    if( corpse_item.has_flag( flag_GIBBED ) ) {
        monster_weight = std::round( 0.85 * monster_weight );
        if( action != butcher_type::FIELD_DRESS ) {
            you.add_msg_if_player( m_bad,
                                   _( "You salvage what you can from the corpse, but it is badly damaged." ) );
        }
    }
    if( corpse_item.has_flag( flag_SKINNED ) ) {
        monster_weight = std::round( 0.85 * monster_weight );
    }
    if( mt.harvest.is_null() ) {
        debugmsg( "ERROR: %s has no harvest entry.", mt.id.c_str() );
        return false;
    }

    const int entry_count = ( action == butcher_type::DISSECT &&
                              !mt.dissect.is_empty() ) ? mt.dissect->entries().size() : mt.harvest->entries().size();
    int monster_weight_remaining = monster_weight;
    int practice = 0;

    if( action == butcher_type::DISSECT ) {
        int dissectable_practice = 0;
        int dissectable_num = 0;
        for( item *it : corpse_item.all_items_top( pocket_type::CORPSE ) ) {
            dissectable_num++;
            const int skill_level = butchery_dissect_skill_level( you, tool_quality,
                                    it->runtime_state().dropped_from_id() );
            const int butchery = roll_butchery_dissect( skill_level, you.get_dex(), tool_quality );
            dissectable_practice += ( 4 + butchery );
            const int roll = std::max( 0, butchery - corpse_item.damage_level() );
            add_msg_debug( debugmode::DF_ACT_BUTCHER, "Roll penalty for corpse damage = %s",
                           0 - corpse_item.damage_level() );
            butcher_dissect_item( you.world(), *it, you.pos_bub(), calendar::now( you.world() ), roll,
                                  products );
        }
        if( dissectable_num > 0 ) {
            practice += dissectable_practice / dissectable_num;
        }
    }

    const tripoint_bub_ms corpse_loc = bt.corpse.pos_bub( here );
    const butchery_harvest_loop_context loop_ctx {
        action,
        corpse_item,
        mt,
        tool_quality,
        entry_count,
        monster_weight,
        you.get_proficiency_practice( proficiency_prof_butchering_basic ),
        you.get_proficiency_practice( proficiency_prof_skinning_basic ),
        you.get_proficiency_practice( proficiency_prof_skinning_adv ),
        corpse_loc,
        you,
        products,
        monster_weight_remaining,
        practice
    };

    for( const harvest_entry &entry : ( action == butcher_type::DISSECT &&
                                        !mt.dissect.is_empty() ) ? *mt.dissect : *mt.harvest ) {
        collect_butchery_harvest_entry( loop_ctx, entry );
    }

    collect_butchery_leftovers( action, corpse_item, mt, monster_weight, monster_weight_remaining,
                                corpse_loc, you, products );
    if( !train_butchery_proficiencies( action, mt, practice, tool_quality, bt.time_to_butcher, you,
                                       continuing ) ) {
        return std::nullopt;
    }
    collect_butchery_hidden_items( action, corpse_item, tool_quality, you, products );
    if( !apply_butchery_harvest_hook( bt, corpse_item, mt, corpse_loc, you, products, continuing ) ) {
        return std::nullopt;
    }
    you.invalidate_crafting_inventory();
    return true;
}

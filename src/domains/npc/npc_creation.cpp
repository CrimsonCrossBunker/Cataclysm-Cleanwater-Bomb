#include "npc_internal.h"
#include "domains/game/world_ops.h"
#include "domains/game/init.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/game/sim_world.h"
#include "domains/systems/options.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/npc/npc.h"

static const faction_id faction_no_faction( "no_faction" );
static const item_group_id Item_spawn_data_npc_eyes( "npc_eyes" );
static const itype_id itype_molotov( "molotov" );
static const npc_class_id NC_ARSONIST( "NC_ARSONIST" );
static const npc_class_id NC_BOUNTY_HUNTER( "NC_BOUNTY_HUNTER" );
static const npc_class_id NC_COWBOY( "NC_COWBOY" );
static const npc_class_id NC_EVAC_SHOPKEEP( "NC_EVAC_SHOPKEEP" );
static const npc_class_id NC_NONE( "NC_NONE" );
static const npc_class_id NC_NONE_HARDENED( "NC_NONE_HARDENED" );

static void starting_clothes( npc &who, const npc_class_id &type, bool male );
static void starting_inv( npc &who, const npc_class_id &type );
static void starting_inv_ammo( npc &who, std::list<item> &res, int multiplier );

static void apply_npc_class_traits_and_abilities( npc &who )
{
    ccb::domains::character::clear_mutations( who );
    for( const trait_and_var &cur : trait_group::traits_from( who.myclass->traits, who.world() ) ) {
        who.set_mutation( cur.trait, cur.trait->variant( cur.variant ) );
    }
    who.generate_personality_traits();
    for( const auto &mr : who.myclass->mutation_rounds ) {
        const int rounds = mr.second.roll();
        for( int i = 0; i < rounds; ++i ) {
            ccb::domains::character::mutate_category( who,  mr.first );
        }
    }
    for( const auto &bl : who.myclass->bionic_list ) {
        if( ccb::sim::random::range( who.world(),  0, 100 ) <= bl.second ) {
            who.add_bionic( bl.first );
        }
    }
    for( const proficiency_id &prof : who.myclass->_starting_proficiencies ) {
        who.add_proficiency( prof, false, true );
    }
    if( who.myclass->is_common() ) {
        ccb::domains::character::add_default_background( who );
        ccb::domains::character::set_skills_from_hobbies( who, true );
        ccb::domains::character::set_proficiencies_from_hobbies( who );
        ccb::domains::character::set_recipes_from_hobbies( who );
        ccb::domains::character::set_bionics_from_hobbies( who );
    }
    who.learn_ma_styles_from_traits();
    for( const std::pair<const spell_id, int> &spell_pair : who.myclass->_starting_spells ) {
        who.progression().magic->learn_spell( spell_pair.first, who, true );
        spell &sp = who.progression().magic->get_spell( spell_pair.first );
        while( sp.get_level( who.world() ) < spell_pair.second && !sp.is_max_level( who ) ) {
            sp.gain_level( who );
        }
    }
}

void npc::randomize( const npc_class_id &type, const npc_template_id &tem_id )
{
    if( world() != nullptr ) {
        last_updated = calendar::now( world() );
    }
    if( !getID().is_valid() ) {
        if( ccb::sim::WorldRuntime *const rt = world(); rt != nullptr ) {
            ccb::domains::character::setID( *this, ccb::domains::game::assign_npc_id( *rt ) );
        }
    }
    const bool previous_gender = get_gender();
    const character_action_guard lifetime( *this );
    if( type.is_null() || type == NC_NONE ) {
        Character::randomize( false );
        starting_inv_passtime();
        if( lifetime.get() ) {
            ccb::domains::character::notify_gender_change( *this,  previous_gender );
        }
        return;
    }

    set_wielded_item( item( itype_id::NULL_ID(), calendar::turn_zero ) );
    inventory_.inv->clear();
    randomize_personality();
    moves = 100;
    mission = NPC_MISSION_NULL;
    set_gender( ccb::sim::random::chance( world(), 2 ) );
    if( !lifetime.get() ) {
        return;
    }
    ccb::domains::character::pick_name( *this );
    ccb::domains::character::randomize_height( *this );
    ccb::domains::character::randomize_blood( *this );
    ccb::domains::character::set_base_age( *this, ccb::sim::random::range( world(),  NPC_RAND_AGE_MIN,
                                           NPC_RAND_AGE_MAX ) );
    int str_base = dice( world(),  4, 3 );
    int dex_base = dice( world(),  4, 3 );
    int int_base = dice( world(),  4, 3 );
    int per_base = dice( world(),  4, 3 );

    if( tem_id.is_valid() ) {
        const npc_template &tem = tem_id.obj();
        if( tem.personality.has_value() ) {
            personality = *tem.personality;
        }
        str_base = tem.str.value_or( str_base );
        dex_base = tem.dex.value_or( dex_base );
        int_base = tem.intl.value_or( int_base );
        per_base = tem.per.value_or( per_base );
        if( tem.height.has_value() ) {
            ccb::domains::character::set_base_height( *this,  *tem.height );
        }
        if( tem.age.has_value() ) {
            ccb::domains::character::set_base_age( *this, *tem.age );
        }
    }

    if( !type.is_valid() ) {
        debugmsg( "Invalid NPC class %s", type.c_str() );
        myclass = npc_class_id::NULL_ID();
    } else {
        myclass = type;
    }

    set_str_base( str_base + myclass->roll_strength( world() ) );
    set_dex_base( dex_base + myclass->roll_dexterity( world() ) );
    set_int_base( int_base + myclass->roll_intelligence( world() ) );
    set_per_base( per_base + myclass->roll_perception( world() ) );
    personality.aggression = std::clamp<int8_t>( personality.aggression + myclass->roll_aggression(
                                 world() ),
                             NPC_PERSONALITY_MIN, NPC_PERSONALITY_MAX );
    personality.bravery = std::clamp<int8_t>( personality.bravery + myclass->roll_bravery( world() ),
                          NPC_PERSONALITY_MIN, NPC_PERSONALITY_MAX );
    personality.collector = std::clamp<int8_t>( personality.collector + myclass->roll_collector(
                                world() ),
                            NPC_PERSONALITY_MIN, NPC_PERSONALITY_MAX );
    personality.altruism = std::clamp<int8_t>( personality.altruism + myclass->roll_altruism( world() ),
                           NPC_PERSONALITY_MIN, NPC_PERSONALITY_MAX );

    for( Skill &skill : Skill::skills ) {
        set_skill_level( skill.ident(), myclass->roll_skill( skill.ident(), world() ) );
    }

    catchup_skills();
    set_body();
    ccb::domains::character::recalc_hp( *this );
    const int days_since_cata = to_days<int>(
                                    calendar::now( world() ) - calendar::start_of_cataclysm_for( world() ) );
    const double time_influence =
        days_since_cata >= 180 ? 3.0 : 6.0 - 3.0 * days_since_cata / 180.0;
    const double weight_percent = std::clamp<double>( chi_squared_roll( world(),
                                  time_influence ) / 5.0,
                                  0.2, 5.0 );
    set_stored_kcal( ccb::domains::character::needs_food( *this )
                     ? weight_percent * get_healthy_kcal()
                     : get_healthy_kcal() );
    starting_weapon( myclass );
    starting_clothes( *this, myclass, get_gender() );
    starting_inv( *this, myclass );
    has_new_items = true;
    apply_npc_class_traits_and_abilities( *this );
    ccb::domains::character::init_new_character( *this );
}

void npc::catchup_skills()
{
    const int cataclysm_days = to_days<int>(
                                   calendar::now( world() ) - calendar::start_of_cataclysm_for( world() ) );
    const options_manager *const opts = world() != nullptr && world()->options() != nullptr ?
                                        world()->options() :
                                        DynamicDataLoader::get_instance().options();
    const int level_cap = options_manager::get_option<int>( opts, "EXTRA_NPC_SKILL_LEVEL_CAP" );
    const SkillLevelMap &skills_map = ccb::domains::character::get_all_skills( *this );
    // Exp actually multiplied by 100 in Character::practice
    const int min_exp = options_manager::get_option<int>( opts, "MIN_CATCHUP_EXP_PER_POST_CATA_DAY" );
    const int max_exp = options_manager::get_option<int>( opts, "MAX_CATCHUP_EXP_PER_POST_CATA_DAY" );

    for( int i = 0; i < cataclysm_days; i++ ) {
        const int npc_exp_gained = ccb::sim::random::range( world(),  min_exp, max_exp );
        const std::pair<const skill_id, SkillLevel> &pair = random_entry( world(),  skills_map );

        // This resets focus to equilibrium before every practice, so NPCs with bonus learning/focus
        // will have that reflected by the *actual* gained exp.
        mod_focus( ccb::domains::character::calc_focus_equilibrium( *this,  true ) - get_focus() );

        practice( pair.first, npc_exp_gained, level_cap, false, true );
    }
}

void npc::clear_personality_traits()
{
    for( const trait_id &trait : ccb::domains::character::get_functioning_mutations( *this ) ) {
        if( trait.obj().personality_score ) {
            unset_mutation( trait );
        }
    }
}

void npc::generate_personality_traits()
{
    npc_personality &ur = personality;
    for( const mutation_branch &mdata : mutation_branch::get_all() ) {
        if( mdata.personality_score ) {
            const auto &required = mdata.personality_score;
            // This looks intimidating, but it's really just a bounds check, repeated for every personality score.
            if( ( required->min_aggression <= ur.aggression && ur.aggression <= required->max_aggression ) &&
                ( required->min_bravery <= ur.bravery && ur.bravery <= required->max_bravery ) &&
                ( required->min_collector <= ur.collector && ur.collector <= required->max_collector ) &&
                ( required->min_altruism <= ur.altruism && ur.altruism <= required->max_altruism ) ) {
                set_mutation( mdata.id );
            } else if( has_trait( mdata.id ) ) {
                unset_mutation( mdata.id );
            }
        }
    }
}

void npc::randomize_personality()
{
    personality.aggression = ccb::sim::random::range( world(),  NPC_PERSONALITY_MIN,
                             NPC_PERSONALITY_MAX );
    personality.bravery = ccb::sim::random::range( world(),  -3, NPC_PERSONALITY_MAX );
    personality.collector = ccb::sim::random::range( world(),  -1, NPC_PERSONALITY_MAX );
    // Normal distribution. Mean = 0, stddev = 3, clamp at NPC_PERSONALITY_MIN and NPC_PERSONALITY_MAX. Rounded to return integer value.
    personality.altruism = std::round( std::clamp( normal_roll( world(),  0, 3 ),
                                       static_cast<double>( NPC_PERSONALITY_MIN ), static_cast<double>( NPC_PERSONALITY_MAX ) ) );
}

void npc::learn_ma_styles_from_traits()
{
    for( const trait_id &iter : ccb::domains::character::get_functioning_mutations( *this ) ) {
        if( !iter->initial_ma_styles.empty() ) {
            std::vector<matype_id> shuffled_trait_styles = iter->initial_ma_styles;
            std::shuffle( shuffled_trait_styles.begin(), shuffled_trait_styles.end(),
                          ccb::sim::random::engine( world() ) );

            for( const matype_id &style : shuffled_trait_styles ) {
                if( !progression_.martial_arts_data->has_martialart( style ) ) {
                    progression_.martial_arts_data->learn_style( style, false );
                    break;
                }
            }
        }
    }
}

void npc::randomize_from_faction( faction *fac )
{
    // Personality = aggression, bravery, altruism, collector
    set_fac( fac->id );
    randomize( npc_class_id::NULL_ID() );
}

void npc::set_fac( const faction_id &id )
{
    if( identity_.my_fac ) {
        identity_.my_fac->remove_member( getID() );
    }
    if( const ccb::sim::WorldRuntime *const rt = world(); rt != nullptr && rt->factions() != nullptr ) {
        identity_.my_fac = rt->factions()->get( id );
    } else {
        identity_.my_fac = nullptr;
    }
    if( identity_.my_fac ) {
        if( !is_fake() && !is_hallucination() ) {
            identity_.my_fac->add_to_membership( getID(), disp_name(), known_to_u );
        }
        identity_.fac_id = identity_.my_fac->id;
    } else {
        return;
    }
    apply_ownership_to_inv();
}

void npc::apply_ownership_to_inv()
{
    for( item *&e : inv_dump() ) {
        e->set_owner( *this );
    }
}

faction_id npc::get_fac_id() const
{
    return identity_.fac_id;
}

faction *npc::get_faction() const
{
    if( !identity_.my_fac ) {
        if( const ccb::sim::WorldRuntime *const rt = world();
            rt != nullptr && rt->factions() != nullptr ) {
            return rt->factions()->get( faction_no_faction );
        }
        return nullptr;
    }
    return identity_.my_fac;
}

// item id from "<class-name>_<what>_<gender>" or from "npc_<what>_<gender>"
static item get_clothing_item( const time_point &now, const npc_class_id &type,
                               const std::string &what, bool male,
                               const ccb::sim::WorldRuntime *const world = nullptr )
{
    item result;
    //Check if class has gendered clothing
    //Then check if it has an ungendered version
    //Only if all that fails, grab from the default class.
    if( male ) {
        result = ccb::internal::npc_split::random_item_from( now, type, what + "_male",
                 item_group_id::NULL_ID(), world );
    } else {
        result = ccb::internal::npc_split::random_item_from( now, type, what + "_female",
                 item_group_id::NULL_ID(), world );
    }
    if( result.is_null() ) {
        if( male ) {
            result = ccb::internal::npc_split::random_item_from( now, type, what,
                     item_group_id( "npc_" + what + "_male" ), world );
        } else {
            result = ccb::internal::npc_split::random_item_from( now, type, what,
                     item_group_id( "npc_" + what + "_female" ), world );
        }
    }

    return result;
}

void starting_clothes( npc &who, const npc_class_id &type, bool male )
{
    std::vector<item> ret;
    if( item_group::group_is_defined( type->worn_override ) ) {
        ret = item_group::items_from( type->worn_override, who.world() );
    } else {
        const time_point now = calendar::now( who.world() );
        ret.reserve( 18 );
        ret.push_back( get_clothing_item( now, type, "pants", male, who.world() ) );
        ret.push_back( get_clothing_item( now, type, "shirt", male, who.world() ) );
        ret.push_back( get_clothing_item( now, type, "underwear_top", male, who.world() ) );
        ret.push_back( get_clothing_item( now, type, "underwear_bottom", male, who.world() ) );
        ret.push_back( get_clothing_item( now, type, "underwear_feet", male, who.world() ) );
        ret.push_back( get_clothing_item( now, type, "shoes", male, who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "gloves", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "coat", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "vest", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "masks", who.world() ) );
        // Why is the alternative group not named "npc_glasses" but "npc_eyes"?
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "glasses",
                       Item_spawn_data_npc_eyes, who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "hat", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "scarf", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "storage", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "holster", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "belt", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "wrist", who.world() ) );
        ret.push_back( ccb::internal::npc_split::random_item_from( now, type, "extra", who.world() ) );
    }

    who.inventory_state().worn.on_takeoff( who );
    ccb::domains::character::clear_worn( who );
    for( item &it : ret ) {
        if( it.has_flag( flag_VARSIZE ) ) {
            it.set_flag( flag_FIT );
        }
        if( who.can_wear( it ).success() ) {
            ccb::domains::items::on_wear( it,  who );
            who.inventory_state().worn.wear_item( who, it, false, false, true, true );
            it.set_owner( who );
        }
    }
}

void starting_inv( npc &who, const npc_class_id &type )
{
    std::list<item> res;
    who.inventory_state().inv->clear();
    if( item_group::group_is_defined( type->carry_override ) ) {
        *who.inventory_state().inv += item_group::items_from( type->carry_override, who.world() );
        return;
    }

    // TODO: Move to npc_class
    // NC_COWBOY and NC_BOUNTY_HUNTER get double
    int multiplier = ( type == NC_COWBOY || type == NC_BOUNTY_HUNTER ) ? 2 : 1;
    starting_inv_ammo( who, res, multiplier );

    if( type == NC_ARSONIST ) {
        res.emplace_back( itype_molotov );
    }

    int qty = ( type == NC_EVAC_SHOPKEEP ) ? 5 : 2;
    qty = ccb::sim::random::range( who.world(),  qty, qty * 3 );

    while( qty-- != 0 ) {
        item tmp = ccb::domains::items::in_its_container( ccb::internal::npc_split::random_item_from(
                       calendar::now( who.world() ), type, "misc", who.world() ) );
        if( !tmp.is_null() ) {
            if( !ccb::sim::random::chance( who.world(),  3 ) && tmp.has_flag( flag_VARSIZE ) ) {
                tmp.set_flag( flag_FIT );
            }
            if( who.can_pickVolume( tmp ) ) {
                res.push_back( tmp );
            }
        }
    }

    res.erase( std::remove_if( res.begin(), res.end(), [&]( const item & e ) {
        return e.has_flag( flag_TRADER_AVOID );
    } ), res.end() );
    for( item &it : res ) {
        it.set_owner( who );
    }
    *who.inventory_state().inv += res;
}

/**
Give npc ammo for ranged weapon
@param res - list of items to return
@param multiplier - magazine/ammo quantity multiplier
*/
void starting_inv_ammo( npc &who, std::list<item> &res, int multiplier )
{
    // If wielding a gun, get some additional ammo for it
    const item_location weapon = who.get_wielded_item();
    int ammo_quantity;
    item ammo = item();
    ammo_quantity = ccb::sim::random::range( who.world(),  1, 2 ) * multiplier;
    if( weapon && weapon->is_gun() ) {
        const std::vector<itype_id> well_defaults = ccb::domains::items::magazines_default( *( weapon ) );
        std::vector<itype_id> non_null_defaults;
        for( const itype_id &mag_id : well_defaults ) {
            if( !mag_id.is_null() ) {
                non_null_defaults.push_back( mag_id );
            }
        }
        if( !non_null_defaults.empty() ) {
            // One filled mag per well, cycling until count met or no carry space.
            for( int i = 0; i < ammo_quantity; ++i ) {
                ammo = item( non_null_defaults[i % non_null_defaults.size()] );
                ammo.ammo_set( ammo.ammo_default() );
                if( !ccb::domains::character::can_stash( who,  ammo ) ) {
                    break;
                }
                res.push_back( ammo );
            }
        } else if( !weapon->ammo_default().is_null() ) {
            ammo = item( weapon->ammo_default() );
            while( ammo_quantity-- != 0 && ccb::domains::character::can_stash( who,  ammo ) ) {
                res.push_back( ammo );
            }
        }
    }
}

void npc::starting_inv_passtime()
{
    static const int max_time = to_days<int>( 180_days );
    auto found_good_item = [this]( int day ) {
        return ( ccb::sim::random::ratio( world(),  day, max_time ) ? NC_NONE_HARDENED : NC_NONE );
    };

    std::map<const bodypart_id, int> starting_coverage;
    for( const bodypart_id &part : get_all_body_parts() ) {
        starting_coverage.emplace( part, inventory_.worn.get_coverage( part ) );
    }

    const time_point now = calendar::now( world() );
    int days_since_cata = std::min( to_days<int>( now - calendar::start_of_cataclysm_for( world() ) ),
                                    max_time );
    //give storage item if too little volume
    if( inventory_.worn.volume_capacity() < 10000_ml ) {
        item storage = ccb::internal::npc_split::random_item_from( now, found_good_item( days_since_cata ),
                       "storage", world() );
        starting_inv_wear_item( this, storage );
    }
    //damage worn starting equipment
    ccb::domains::character::starting_inv_damage_worn( *this,  days_since_cata );
    //replace equipment for basic coverage
    for( const bodypart_id &part : get_all_body_parts() ) {
        int cov = inventory_.worn.get_coverage( part );
        if( cov < starting_coverage[part] || cov == 0 ) {
            item clothing = ccb::internal::npc_split::random_item_from( now, found_good_item( days_since_cata ),
                            io::enum_to_string( part->primary_limb_type() ), world() );
            if( ccb::sim::random::chance( world(),  2 ) ) {
                ccb::domains::items::inc_damage( clothing ); //lightly used equipment
            }
            starting_inv_wear_item( this, clothing );
        }
    }
    //if no weapon on person, give one based on best weapon skill
    npc_class_id found_weapon_quality = found_good_item( days_since_cata );
    bool found_great_weapon = found_weapon_quality == NC_NONE_HARDENED;
    std::vector<item_location> items = all_items_loc();
    bool has_ranged_weapon = false;
    bool has_melee_weapon = false;
    for( const item_location &i : items ) {
        if( i->is_melee() && !i->is_armor() ) {
            //if a great weapon was selected, poor weapons don't count
            if( !found_great_weapon ||
                ccb::domains::items::base_damage_melee( *( i ) ).total_damage() >= MELEE_STAT * 2 ) {
                has_melee_weapon = true;
            }
            break;
        } else if( i->is_gun() ) {
            has_ranged_weapon = true;
            break;
        }
    }
    if( !has_melee_weapon && !has_ranged_weapon ) {
        starting_weapon( found_weapon_quality );
        //additional ammo guaranteed if given a weapon
        std::list<item> res;
        starting_inv_ammo( *this, res, 1 );
        for( item &ammo : res ) {
            try_add( ammo, nullptr, nullptr, false );
        }
    }

    //extra items if storage allows
    int items_added = 0;
    int items_limit = 2 + rng_normal( world(),  4 * ( static_cast<double>( std::min( days_since_cata,
                                      max_time ) ) / static_cast<double>( max_time ) ) );
    if( ccb::sim::random::chance( world(),  16 ) ) {
        items_limit += ccb::sim::random::range( world(),  8, 12 );
    } else if( ccb::sim::random::chance( world(),  16 ) ) {
        items_limit = ccb::sim::random::range( world(),  1, 2 );
    }
    do {
        item next_to_add = ccb::internal::npc_split::random_item_from( now,
                           found_good_item( days_since_cata ),
                           "extra", world() );
        if( ccb::domains::character::can_stash( *this,  next_to_add ) ) {
            if( !next_to_add.has_flag( flag_TRADER_AVOID ) ) {
                next_to_add.set_owner( *this );
                try_add( next_to_add, nullptr, nullptr, false );
            }
        } else {
            break;
        }
        items_added++;
    } while( items_added <= items_limit );
}

void npc::starting_inv_wear_item( npc *who, item &it )
{
    if( it.has_flag( flag_VARSIZE ) ) {
        it.set_flag( flag_FIT );
    }
    if( who->can_wear( it ).success() ) {
        ccb::domains::items::on_wear( it,  *who );
        who->inventory_state().worn.wear_item( *who, it, false, false );
        it.set_owner( *who );
    }
}

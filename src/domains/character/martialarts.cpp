#include "domains/character/martialarts.h"

#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/messages.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/systems/rng.h"
#include "domains/character/martialarts_split_internal.h"

static const skill_id skill_unarmed( "unarmed" );

namespace
{
generic_factory<weapon_category> weapon_category_factory( "weapon category" );
generic_factory<martialart> martialarts( "martial art style" );
generic_factory<ma_buff> ma_buffs( "martial art buff" );
generic_factory<attack_vector> attack_vector_factory( "attack vector" );
} // namespace

generic_factory<weapon_category> &ccb::domains::registries::weapon_category_registry()
{
    return weapon_category_factory;
}

generic_factory<attack_vector> &ccb::domains::registries::attack_vector_registry()
{
    return attack_vector_factory;
}

generic_factory<martialart> &ccb::domains::registries::martialart_registry()
{
    return martialarts;
}

/** @relates string_id */
template<>
const attack_vector &string_id<attack_vector>::obj() const
{
    return attack_vector_factory.obj( *this );
}

template<>
bool attack_vector_id::is_valid() const
{
    return attack_vector_factory.is_valid( *this );
}

void attack_vector::load_attack_vectors( const JsonObject &jo, const std::string &src )
{
    attack_vector_factory.load( jo, src );
}

void attack_vector::reset()
{
    attack_vector_factory.reset();
}

void attack_vector::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "id", id );
    optional( jo, was_loaded, "weapon", weapon, false );
    optional( jo, was_loaded, "limbs", limbs );
    optional( jo, was_loaded, "strict_limb_definition", strict_limb_definition, false );
    optional( jo, was_loaded, "contact_area", contact_area );
    optional( jo, was_loaded, "limb_req", limb_req );
    optional( jo, was_loaded, "armor_bonus", armor_bonus, true );
    optional( jo, was_loaded, "encumbrance_limit", encumbrance_limit, 100 );
    optional( jo, was_loaded, "bp_hp_limit", bp_hp_limit, 10 );
    optional( jo, was_loaded, "required_limb_flags", required_limb_flags );
    optional( jo, was_loaded, "forbidden_limb_flags", forbidden_limb_flags );
    authored_limbs = limbs;
    authored_contact_area = contact_area;
}

template<>
const weapon_category &weapon_category_id::obj() const
{
    return weapon_category_factory.obj( *this );
}

/** @relates string_id */
template<>
bool weapon_category_id::is_valid() const
{
    return weapon_category_factory.is_valid( *this );
}

void weapon_category::load_weapon_categories( const JsonObject &jo, const std::string &src )
{
    weapon_category_factory.load( jo, src );
}

void weapon_category::finalize_all()
{
    weapon_category_factory.finalize();
}

void weapon_category::reset()
{
    weapon_category_factory.reset();
}

void weapon_category::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name_ );
    optional( jo, was_loaded, "proficiencies", proficiencies_ );
}

void weapon_category::verify_weapon_categories()
{
    weapon_category_factory.check();
}

void weapon_category::check() const
{
    for( const proficiency_id &prof : proficiencies_ ) {
        if( !prof.is_valid() ) {
            debugmsg( "Proficiency %s does not exist in weapon category %s", prof.str(), id.str() );
        }
    }
}

const std::vector<weapon_category> &weapon_category::get_all()
{
    return weapon_category_factory.get_all();
}

matype_id martial_art_learned_from( const itype &type )
{
    if( !type.can_use( "MA_MANUAL" ) ) {
        return {};
    }

    if( !type.book || type.book->martial_art.is_null() ) {
        debugmsg( "Item '%s' which claims to teach a martial art is missing martial_art",
                  type.get_id().str() );
        return {};
    }

    return type.book->martial_art;
}

void ma_buff::load( const JsonObject &jo, std::string_view src )
{
    mandatory( jo, was_loaded, "name", name );
    mandatory( jo, was_loaded, "description", description );

    optional( jo, was_loaded, "buff_duration", buff_duration, 2_turns );
    optional( jo, was_loaded, "max_stacks", max_stacks, 1 );
    optional( jo, was_loaded, "persists", persists, false );

    optional( jo, was_loaded, "bonus_dodges", dodges_bonus, 0 );
    optional( jo, was_loaded, "free_dodges", free_dodges, 0 );
    optional( jo, was_loaded, "bonus_blocks", blocks_bonus, 0 );

    optional( jo, was_loaded, "quiet", quiet, false );
    optional( jo, was_loaded, "stealthy", stealthy, false );
    optional( jo, was_loaded, "melee_bash_damage_cap_bonus", melee_bash_damage_cap_bonus, false );

    optional( jo, was_loaded, "flags", flags );

    reqs.load( jo, src );
    bonuses.load( jo );
}

// Not implemented on purpose (martialart objects have no integer id)
// int_id<T> string_id<mabuff>::id() const;

/** @relates string_id */
template<>
const ma_buff &string_id<ma_buff>::obj() const
{
    return ma_buffs.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<ma_buff>::is_valid() const
{
    return ma_buffs.is_valid( *this );
}

// Not implemented on purpose (martialart objects have no integer id)
// int_id<T> string_id<martialart>::id() const;

/** @relates string_id */
template<>
const martialart &string_id<martialart>::obj() const
{
    return martialarts.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<martialart>::is_valid() const
{
    return martialarts.is_valid( *this );
}

void load_martial_art( const JsonObject &jo, const std::string &src )
{
    martialarts.load( jo, src );
}

void set_ordered_martial_art_handler( const matype_id &id, const std::string &phase,
                                      std::string_view owner, const std::string &handler )
{
    if( !id.is_valid() ) {
        throw std::invalid_argument( "set_martial_art_handler requires an already loaded style: " +
                                     id.str() );
    }
    martialart style = id.obj();
    style.set_lua_phase_handler( phase, owner, handler );
    martialarts.restore( style );
}

bool martialart::is_lifecycle_phase( const std::string_view phase )
{
    static constexpr std::array<std::string_view, 11> phases = {
        "static", "move", "pause", "hit", "attack", "dodge", "block", "gethit", "miss", "crit", "kill"
    };
    return std::find( phases.begin(), phases.end(), phase ) != phases.end();
}

void martialart::set_lua_phase_handler( const std::string &phase, std::string_view owner,
                                        const std::string &handler )
{
    if( !is_lifecycle_phase( phase ) ) {
        throw std::invalid_argument( "unknown martial-art phase '" + phase + "'" );
    }
    if( handler.empty() || handler.find( '#' ) != std::string::npos ||
        handler.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( "martial-art phase requires a named Lua handler" );
    }
    lua_phase_handlers.insert_or_assign( phase, lua_phase_handler{ std::string( owner ), handler } );
}

void martialart::finalize_all()
{
    martialarts.finalize();
}

namespace
{
class ma_buff_reader : public generic_typed_reader<ma_buff_reader>
{
    public:
        mabuff_id get_next( const JsonValue &jin ) const {
            if( jin.test_string() ) {
                return mabuff_id( jin.get_string() );
            }
            JsonObject jsobj = jin.get_object();
            ma_buffs.load( jsobj, "" );
            return mabuff_id( jsobj.get_string( "id" ) );
        }
};
} // namespace

void martialart::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name );
    mandatory( jo, was_loaded, "description", description );
    mandatory( jo, was_loaded, "initiate", initiate );
    for( JsonArray skillArray : jo.get_array( "autolearn" ) ) {
        std::string skill_name = skillArray.get_string( 0 );
        int skill_level = skillArray.get_int( 1 );
        autolearn_skills.emplace_back( skill_name, skill_level );
    }
    optional( jo, was_loaded, "priority", priority, 0 );
    optional( jo, was_loaded, "primary_skill", primary_skill, skill_unarmed );
    optional( jo, was_loaded, "learn_difficulty", learn_difficulty );
    optional( jo, was_loaded, "teachable", teachable, true );

    optional( jo, was_loaded, "static_buffs", static_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onmove_buffs", onmove_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onpause_buffs", onpause_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onhit_buffs", onhit_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onattack_buffs", onattack_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "ondodge_buffs", ondodge_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onblock_buffs", onblock_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "ongethit_buffs", ongethit_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onmiss_buffs", onmiss_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "oncrit_buffs", oncrit_buffs, ma_buff_reader{} );
    optional( jo, was_loaded, "onkill_buffs", onkill_buffs, ma_buff_reader{} );

    for( const char *key : {
             "static_eocs", "onmove_eocs", "onpause_eocs", "onhit_eocs",
             "onattack_eocs", "ondodge_eocs", "onblock_eocs", "ongethit_eocs",
             "onmiss_eocs", "oncrit_eocs", "onkill_eocs"
         } ) {
        if( jo.has_member( key ) ) {
            static_cast<void>( jo.get_member( key ) );
        }
    }

    optional( jo, was_loaded, "techniques", techniques, string_id_reader<::ma_technique> {} );
    optional( jo, was_loaded, "weapons", weapons, string_id_reader<::itype> {} );
    optional( jo, was_loaded, "weapon_category", weapon_category, auto_flags_reader<weapon_category_id> {} );

    optional( jo, was_loaded, "strictly_melee", strictly_melee, false );
    optional( jo, was_loaded, "strictly_unarmed", strictly_unarmed, false );
    optional( jo, was_loaded, "allow_all_weapons", allow_all_weapons, false );
    optional( jo, was_loaded, "force_unarmed", force_unarmed, false );
    optional( jo, was_loaded, "prevent_weapon_blocking", prevent_weapon_blocking, false );

    optional( jo, was_loaded, "leg_block", leg_block, 99 );
    optional( jo, was_loaded, "arm_block", arm_block, 99 );
    optional( jo, was_loaded, "nonstandard_block", nonstandard_block, 99 );

    optional( jo, was_loaded, "arm_block_with_bio_armor_arms", arm_block_with_bio_armor_arms, false );
    optional( jo, was_loaded, "leg_block_with_bio_armor_legs", leg_block_with_bio_armor_legs, false );
}

std::vector<matype_id> all_martialart_types()
{
    std::vector<matype_id> result;
    std::vector<martialart> martial_arts = martialarts.get_all();
    result.reserve( martial_arts.size() );
    for( const martialart &ma : martial_arts ) {
        result.push_back( ma.id );
    }
    return result;
}

std::vector<matype_id> autolearn_martialart_types()
{
    std::vector<matype_id> result;
    for( const martialart &ma : martialarts.get_all() ) {
        if( ma.autolearn_skills.empty() ) {
            continue;
        }
        result.push_back( ma.id );
    }
    return result;
}

static void check( const ma_requirements &req, const std::string &display_text )
{
    for( const mabuff_id &r : req.req_buffs_all ) {
        if( !r.is_valid() ) {
            debugmsg( "ma buff %s of %s does not exist", r.c_str(), display_text );
        }
    }

    for( const mabuff_id &r : req.req_buffs_any ) {
        if( !r.is_valid() ) {
            debugmsg( "ma buff %s of %s does not exist", r.c_str(), display_text );
        }
    }

    for( const mabuff_id &r : req.forbid_buffs_all ) {
        if( !r.is_valid() ) {
            debugmsg( "ma buff %s of %s does not exist", r.c_str(), display_text );
        }
    }

    for( const mabuff_id &r : req.forbid_buffs_any ) {
        if( !r.is_valid() ) {
            debugmsg( "ma buff %s of %s does not exist", r.c_str(), display_text );
        }
    }
}

void check_martialarts()
{
    for( const martialart &ma : martialarts.get_all() ) {
        for( auto technique = ma.techniques.cbegin();
             technique != ma.techniques.cend(); ++technique ) {
            if( !technique->is_valid() ) {
                debugmsg( "Technique with id %s in style %s doesn't exist.",
                          technique->c_str(), ma.name );
            }
        }
        for( auto weapon = ma.weapons.cbegin();
             weapon != ma.weapons.cend(); ++weapon ) {
            if( !item::type_is_defined( *weapon ) ) {
                debugmsg( "Weapon %s in style %s doesn't exist.",
                          weapon->c_str(), ma.name );
            }
        }
    }
    for( const ma_technique &t : ma_technique::get_all() ) {
        ::check( t.reqs, string_format( "technique %s", t.id.c_str() ) );
    }
    for( const ma_buff &b : ma_buffs.get_all() ) {
        ::check( b.reqs, string_format( "buff %s", b.id.c_str() ) );
    }
}

/**
 * This is a wrapper class to get access to the protected members of effect_type, it creates
 * the @ref effect_type that is used to store a @ref ma_buff in the creatures effect map.
 * Note: this class must not contain any new members, it will be converted to a plain
 * effect_type later and that would slice the new members of.
 */
namespace
{
class ma_buff_effect_type : public effect_type
{
    public:
        explicit ma_buff_effect_type( const ma_buff &buff ) {
            id = buff.get_effect_id();
            max_intensity = buff.max_stacks;
            // add_effect add the duration to an existing effect, but it must never be
            // above buff_duration, this keeps the old ma_buff behavior
            max_duration = buff.buff_duration;
            dur_add_perc = 100;
            show_intensity = true;
            // each add_effect call increases the intensity by 1
            int_add_val = 1;
            // effect intensity increases by -1 each turn.
            int_decay_step = -1;
            int_decay_tick = 1;
            int_dur_factor = 0_turns;
            int_decay_remove = false;
            name.push_back( buff.name );
            desc.push_back( buff.description );
            apply_msgs.emplace_back( no_translation( "" ), m_good );
        }
};
} // namespace

void ccb::domains::registries::refresh_attack_vector_registry()
{
    attack_vector_factory.finalize();
    for( attack_vector &vector : attack_vector_factory.get_all_mod() ) {
        vector.limbs = vector.authored_limbs;
        vector.contact_area = vector.authored_contact_area;
        if( vector.strict_limb_definition ) {
            continue;
        }
        std::vector<bodypart_str_id> similar_bp;
        for( const bodypart_str_id &bp : vector.authored_limbs ) {
            for( const bodypart_str_id &similar : bp->get_all_combined_similar_bodyparts() ) {
                similar_bp.emplace_back( similar );
            }
        }
        vector.limbs.insert( vector.limbs.end(), similar_bp.begin(), similar_bp.end() );

        std::vector<sub_bodypart_str_id> similar_sbp;
        for( const sub_bodypart_str_id &sbp : vector.authored_contact_area ) {
            for( const sub_bodypart_str_id &similar :
                 sbp->get_all_combined_similar_sub_bodyparts() ) {
                similar_sbp.emplace_back( similar );
            }
        }
        vector.contact_area.insert( vector.contact_area.end(), similar_sbp.begin(),
                                    similar_sbp.end() );
    }
}

void finalize_martial_arts()
{
    // This adds an effect type for each ma_buff, so we can later refer to it and don't need a
    // redundant definition of those effects in json.
    for( const ma_buff &buff : ma_buffs.get_all() ) {
        const ma_buff_effect_type new_eff( buff );
        // Note the slicing here: new_eff is converted to a plain effect_type, but this doesn't
        // bother us because ma_buff_effect_type does not have any members that can be sliced.
        effect_type::register_ma_buff_effect( new_eff );
    }
    ccb::domains::registries::refresh_attack_vector_registry();
    ma_buffs.finalize();
}

std::string martialart_difficulty( const matype_id &mstyle )
{
    std::string diff;
    if( mstyle->learn_difficulty <= 2 ) {
        diff = _( "easy" );
    } else if( mstyle->learn_difficulty <= 4 ) {
        diff = _( "moderately hard" );
    } else if( mstyle->learn_difficulty <= 6 ) {
        diff = _( "hard" );
    } else if( mstyle->learn_difficulty <= 8 ) {
        diff = _( "very hard" );
    } else {
        diff = _( "extremely hard" );
    }
    return diff;
}

void clear_techniques_and_martial_arts()
{
    attack_vector::reset();
    martialarts.reset();
    ma_buffs.reset();
    ccb::internal::martialarts_split::reset_techniques();
}

ma_buff::ma_buff()
    : buff_duration( 1_turns )
{
    max_stacks = 1; // total number of stacks this buff can have

    dodges_bonus = 0; // extra dodges, like karate
    free_dodges = 0; // number of dodges that won't consume stamina
    blocks_bonus = 0; // extra blocks, like karate

}

efftype_id ma_buff::get_effect_id() const
{
    return efftype_id( std::string( "mabuff:" ) + id.str() );
}

const ma_buff *ma_buff::from_effect( const effect &eff )
{
    const std::string &id = eff.get_effect_type()->id.str();
    // Same as in get_effect_id!
    if( id.compare( 0, 7, "mabuff:" ) != 0 ) {
        return nullptr;
    }
    return &mabuff_id( id.substr( 7 ) ).obj();
}

void ma_buff::apply_buff( Character &u ) const
{
    u.add_effect( get_effect_id(), time_duration::from_turns( buff_duration ) );
}

bool ma_buff::is_valid_character( const Character &u ) const
{
    return reqs.is_valid_character( u );
}

void ma_buff::apply_character( Character &u ) const
{
    // Note: MAs typically have multiple buffs, using a setter here is probably a mistake!
    u.mod_num_dodges_bonus( dodges_bonus );
    // This uses a setter, but it's actually just mod() because it unnecessarily gets the existing bonus.
    u.set_num_blocks_bonus( u.get_num_blocks_bonus() + blocks_bonus );
    u.mod_free_dodges( free_dodges );
}

int ma_buff::hit_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::HIT );
}
int ma_buff::critical_hit_chance_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::CRITICAL_HIT_CHANCE );
}
int ma_buff::dodge_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::DODGE );
}
int ma_buff::block_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::BLOCK );
}
int ma_buff::arpen_bonus( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_flat( u, affected_stat::ARMOR_PENETRATION, dt );
}
int ma_buff::block_effectiveness_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::BLOCK_EFFECTIVENESS );
}
int ma_buff::speed_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::SPEED );
}
int ma_buff::armor_bonus( const Character &guy, const damage_type_id &dt ) const
{
    return bonuses.get_flat( guy, affected_stat::ARMOR, dt );
}
float ma_buff::damage_bonus( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_flat( u, affected_stat::DAMAGE, dt );
}
float ma_buff::damage_mult( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_mult( u, affected_stat::DAMAGE, dt );
}
bool ma_buff::is_melee_bash_damage_cap_bonus() const
{
    return melee_bash_damage_cap_bonus;
}
bool ma_buff::is_quiet() const
{
    return quiet;
}
bool ma_buff::is_stealthy() const
{
    return stealthy;
}

bool ma_buff::has_flag( const json_character_flag &flag ) const
{
    for( const json_character_flag &q : flags ) {
        if( q == flag ) {
            return true;
        }
    }
    return false;
}

bool ma_buff::can_melee() const
{
    return melee_allowed;
}

std::string ma_buff::get_description( const Character *const u, bool passive ) const
{
    std::string dump;
    dump += string_format( _( "<bold>Buff technique:</bold> %s" ), name ) + "\n";

    std::string temp = bonuses.get_description();
    if( !temp.empty() ) {
        dump += std::string( npgettext( "martial arts buff desc", "<bold>Bonus:</bold> ",
                                        "<bold>Bonus/stack:</bold> ", max_stacks ) ) + "\n" + temp;
    }

    dump += reqs.get_description( u, true );

    if( max_stacks > 1 ) {
        dump += string_format( _( "* Will <info>stack</info> up to <stat>%d</stat> times" ),
                               max_stacks ) + "\n";
    }

    const int turns = to_turns<int>( buff_duration );
    if( !passive && turns ) {
        dump += string_format( n_gettext( "* Will <info>last</info> for <stat>%d turn</stat>",
                                          "* Will <info>last</info> for <stat>%d turns</stat>",
                                          turns ),
                               turns ) + "\n";
    }

    if( dodges_bonus > 0 ) {
        dump += string_format( _( "* Can dodge <good>%d</good> extra times per turn" ),
                               dodges_bonus ) + "\n";
    } else if( dodges_bonus < 0 ) {
        dump += string_format( _( "* Can dodge <bad>%d</bad> fewer times per turn" ),
                               std::abs( dodges_bonus ) ) + "\n";
    }

    if( free_dodges > 0 ) {
        dump += string_format( _( "* <good>%d</good> dodges each turn will not consume stamina" ),
                               free_dodges ) + "\n";
    }

    if( blocks_bonus > 0 ) {
        dump += string_format( _( "* Can block <good>%d</good> extra times per turn" ),
                               blocks_bonus ) + "\n";
    } else if( blocks_bonus < 0 ) {
        dump += string_format( _( "* Can block <bad>%d</bad> fewer times per turn" ),
                               std::abs( blocks_bonus ) ) + "\n";
    }

    if( quiet ) {
        dump += _( "* Attacks will be completely <info>silent</info>" ) + std::string( "\n" );
    }

    if( stealthy ) {
        dump += _( "* Movement will make <info>less noise</info>" ) + std::string( "\n" );
    }

    return dump;
}

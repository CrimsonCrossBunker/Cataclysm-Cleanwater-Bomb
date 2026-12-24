#include "domains/character/martialarts.h"

#include "domains/combat/bonuses.h"
#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/messages.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/character/pimpl.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/systems/rng.h"
#include "domains/character/martialarts_internal.h"
#include "domains/character/character.h"

static const efftype_id effect_downed( "downed" );
static const efftype_id effect_incorporeal( "incorporeal" );
static const efftype_id effect_martial_grapple( "martial_grapple" );

namespace
{
generic_factory<ma_technique> ma_techniques( "martial art technique" );
} // namespace

namespace ccb::internal::martialarts_split
{
void reset_techniques()
{
    ma_techniques.reset();
}
} // namespace ccb::internal::martialarts_split


generic_factory<ma_technique> &ccb::domains::registries::ma_technique_registry()
{
    return ma_techniques;
}

void load_technique( const JsonObject &jo, const std::string &src )
{
    ma_techniques.load( jo, src );
}

void ma_technique::finalize_all()
{
    ma_techniques.finalize();
}

namespace
{
class ma_skill_reader : public generic_typed_reader<ma_skill_reader>
{
    public:
        std::pair<skill_id, int> get_next( const JsonObject &jo ) const {
            return std::pair<skill_id, int>( skill_id( jo.get_string( "name" ) ), jo.get_int( "level" ) );
        }
        template<typename C>
        void erase_next( std::string &&skill_id_str, C &container ) const {
            const skill_id id = skill_id( std::move( skill_id_str ) );
            reader_detail::handler<C>().erase_if( container, [&id]( const std::pair<skill_id, int> &e ) {
                return e.first == id;
            } );
        }
};

class ma_weapon_damage_reader : public generic_typed_reader<ma_weapon_damage_reader>
{
    public:
        std::pair<damage_type_id, int> get_next( const JsonObject &jo ) const {
            return std::pair<damage_type_id, int>( jo.get_string( "type" ), jo.get_int( "min" ) );
        }
        template<typename C>
        void erase_next( const JsonObject &jo, C &container ) const {
            damage_type_id id( jo.get_string( "type" ) );
            reader_detail::handler<C>().erase_if( container,
            [&id]( const std::pair<const damage_type_id, int> &e ) {
                return e.first == id;
            } );
        }
};
bool load_combat_predicate( const JsonObject &definition, std::string_view source,
                            std::function<bool( const const_dialogue & )> &condition )
{
    const auto field = definition.get_member_opt( "//ccb_lua_combat_predicate" );
    if( !field ) {
        if( definition.has_member( "condition" ) ) {
            definition.throw_error_at(
                "condition", "Martial arts JSON technique conditions are retired; use Lua predicates" );
        }
        return false;
    }
    if( field->has_source_file() || definition.has_member( "condition" ) ) {
        field->throw_error( "combat predicate metadata is reserved for ordered Lua definitions" );
    }
    const std::string handler = field->get_string();
    if( handler.empty() || handler.find( '\0' ) != std::string::npos ||
        handler.find( '#' ) != std::string::npos ) {
        field->throw_error( "combat predicate requires a named Lua handler" );
    }
    condition = [owner = std::string( source ), handler]( const const_dialogue & d ) {
        const Character *const attacker = d.const_actor( false )->get_const_character();
        const Creature *const target = d.const_actor( true )->get_const_creature();
        return attacker && target &&
               ccb::sim::scripting::active_domain_script_port(
                   attacker->world() ).invoke_technique_combat_predicate(
                   owner, handler, *attacker, *target );
    };
    return true;
}

class tech_effect_reader : public generic_typed_reader<tech_effect_reader>
{
    public:
        explicit tech_effect_reader( std::string_view source ) : source( source ) {}
        tech_effect_data get_next( JsonValue &jv ) const {
            JsonObject e = jv.get_object();
            return load_tech_effect_data( e, source );
        }
        template<typename C>
        void erase_next( std::string &&eff_str, C &container ) const {
            const efftype_id id = efftype_id( std::move( eff_str ) );
            reader_detail::handler<C>().erase_if( container, [&id]( const tech_effect_data & e ) {
                return e.id == id;
            } );
        }
    private:
        std::string_view source;
};
} // namespace

tech_effect_data load_tech_effect_data( const JsonObject &e, std::string_view source )
{
    tech_effect_data ret( efftype_id( e.get_string( "id" ) ), e.get_int( "duration", 0 ),
                          e.get_bool( "permanent", false ), e.get_bool( "on_damage", true ),
                          e.get_int( "chance", 100 ), e.get_string( "message", "" ),
                          json_character_flag( e.get_string( "req_flag", "NULL" ) ) );
    ret.has_condition = load_combat_predicate( e, source, ret.condition );
    return ret;
}

void ma_requirements::load( const JsonObject &jo, std::string_view )
{
    optional( jo, was_loaded, "unarmed_allowed", unarmed_allowed, false );
    optional( jo, was_loaded, "melee_allowed", melee_allowed, false );
    if( jo.has_string( "weapon_categories_allowed" ) ) {
        weapon_category_id tmp_id;
        mandatory( jo, was_loaded, "weapon_categories_allowed", tmp_id );
        weapon_categories_allowed.emplace_back( tmp_id );
    } else {
        optional( jo, was_loaded, "weapon_categories_allowed", weapon_categories_allowed );
    }
    optional( jo, was_loaded, "strictly_unarmed", strictly_unarmed, false );
    optional( jo, was_loaded, "wall_adjacent", wall_adjacent, false );

    optional( jo, was_loaded, "required_buffs_all", req_buffs_all, string_id_reader<::ma_buff> {} );
    optional( jo, was_loaded, "required_buffs_any", req_buffs_any, string_id_reader<::ma_buff> {} );
    optional( jo, was_loaded, "forbidden_buffs_all", forbid_buffs_all, string_id_reader<::ma_buff> {} );
    optional( jo, was_loaded, "forbidden_buffs_any", forbid_buffs_any, string_id_reader<::ma_buff> {} );

    optional( jo, was_loaded, "req_flags", req_flags, string_id_reader<::json_flag> {} );
    optional( jo, was_loaded, "required_char_flags", req_char_flags );
    optional( jo, was_loaded, "required_char_flags_all", req_char_flags_all );
    optional( jo, was_loaded, "forbidden_char_flags", forbidden_char_flags );

    optional( jo, was_loaded, "skill_requirements", min_skill, ma_skill_reader {} );
    optional( jo, was_loaded, "weapon_damage_requirements", min_damage, ma_weapon_damage_reader {} );
    was_loaded = true;
}

void ma_technique::load( const JsonObject &jo, std::string_view src )
{
    mandatory( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "description", description, translation() );

    if( jo.has_member( "messages" ) ) {
        JsonArray jsarr = jo.get_array( "messages" );
        jsarr.read( 0, avatar_message );
        jsarr.read( 1, npc_message );
    }

    optional( jo, was_loaded, "crit_tec", crit_tec, false );
    optional( jo, was_loaded, "crit_ok", crit_ok, false );
    optional( jo, was_loaded, "wall_adjacent", wall_adjacent, false );
    optional( jo, was_loaded, "reach_tec", reach_tec, false );
    optional( jo, was_loaded, "reach_ok", reach_ok, false );
    optional( jo, was_loaded, "manual_activation", manual_activation, false );
    optional( jo, was_loaded, "cooldown", cooldown, 0_turns );
    if( cooldown < 0_turns || cooldown > 1_days ) {
        jo.throw_error( "cooldown must be between zero and one day" );
    }

    optional( jo, was_loaded, "grapple_action", grapple_action, "" );
    optional( jo, was_loaded, "grapple_power", grapple_power, 100 );
    optional( jo, was_loaded, "grapple_stamina", grapple_stamina, 0 );
    optional( jo, was_loaded, "grapple_cooldown", grapple_cooldown, 0_turns );

    optional( jo, was_loaded, "needs_ammo", needs_ammo, false );

    optional( jo, was_loaded, "defensive", defensive, false );
    optional( jo, was_loaded, "disarms", disarms, false );
    optional( jo, was_loaded, "take_weapon", take_weapon, false );
    optional( jo, was_loaded, "side_switch", side_switch, false );
    optional( jo, was_loaded, "dummy", dummy, false );
    optional( jo, was_loaded, "dodge_counter", dodge_counter, false );
    optional( jo, was_loaded, "block_counter", block_counter, false );
    optional( jo, was_loaded, "miss_recovery", miss_recovery, false );
    optional( jo, was_loaded, "grab_break", grab_break, false );

    optional( jo, was_loaded, "weighting", weighting, 1 );

    optional( jo, was_loaded, "repeat_min", repeat_min, 1 );
    optional( jo, was_loaded, "repeat_max", repeat_max, 1 );
    optional( jo, was_loaded, "down_dur", down_dur, 0 );
    optional( jo, was_loaded, "stun_dur", stun_dur, 0 );
    optional( jo, was_loaded, "knockback_dist", knockback_dist, 0 );
    optional( jo, was_loaded, "knockback_spread", knockback_spread, 0 );
    optional( jo, was_loaded, "knockback_follow", knockback_follow, false );

    optional( jo, was_loaded, "aoe", aoe, "" );
    optional( jo, was_loaded, "flags", flags, auto_flags_reader<> {} );
    optional( jo, was_loaded, "tech_effects", tech_effects, tech_effect_reader{ src } );

    if( jo.has_member( "eocs" ) ) {
        static_cast<void>( jo.get_member( "eocs" ) );
    }

    if( const auto on_apply = jo.get_member_opt( "//ccb_lua_technique_on_apply" ) ) {
        if( on_apply->has_source_file() ) {
            on_apply->throw_error( "technique callback metadata is reserved for ordered Lua definitions" );
        }
        const std::string handler = on_apply->get_string();
        if( handler.empty() || handler.find( '\0' ) != std::string::npos ||
            handler.find( '#' ) != std::string::npos ) {
            on_apply->throw_error( "technique callback requires a named Lua handler" );
        }
        lua_platform_apply_mod = std::string( src );
        lua_platform_apply_handler = handler;
    }

    if( load_combat_predicate( jo, src, condition ) ) {
        optional( jo, was_loaded, "condition_desc", condition_desc );
        has_condition = true;
    }

    optional( jo, was_loaded, "attack_vectors", attack_vectors );
    reqs.load( jo, src );
    bonuses.load( jo );

    if( manual_activation && !can_activate() ) {
        jo.throw_error( "manual_activation requires an offensive technique with an attack vector and no critical-only or counterattack trigger" );
    }
    if( !grapple_action.empty() &&
        ( ( grapple_action != "hold" && grapple_action != "throw" && grapple_action != "drag" ) ||
          !manual_activation || !reqs.strictly_unarmed || reach_tec || reach_ok || grapple_power <= 0 ||
          grapple_stamina <= 0 || grapple_cooldown <= 0_turns ) ) {
        jo.throw_error( "grapple_action requires hold, throw or drag, manual activation, strictly_unarmed, and positive power, stamina and cooldown" );
    }
}

void ma_technique::verify_ma_techniques()
{
    ma_techniques.check();
}

const std::vector<ma_technique> &ma_technique::get_all()
{
    return ma_techniques.get_all();
}

void ma_technique::check() const
{
    if( attack_vectors.empty() && !dummy && !defensive && !grab_break && !miss_recovery ) {
        debugmsg( "MA technique %s is missing an attack vector", id.c_str() );
    }
}

// Not implemented on purpose (martialart objects have no integer id)
// int_id<T> string_id<mabuff>::id() const;

/** @relates string_id */
template<>
const ma_technique &string_id<ma_technique>::obj() const
{
    return ma_techniques.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<ma_technique>::is_valid() const
{
    return ma_techniques.is_valid( *this );
}

ma_technique::ma_technique()
{
    crit_tec = false;
    crit_ok = false;
    defensive = false;
    side_switch = false; // moves the target behind user
    dummy = false;

    down_dur = 0;
    stun_dur = 0;
    knockback_dist = 0;
    knockback_spread = 0; // adding randomness to knockback, like tec_throw
    knockback_follow = false; // player follows the knocked-back party into their former tile

    // offensive
    disarms = false; // like tec_disarm
    take_weapon = false; // disarms and equips weapon if hands are free
    dodge_counter = false; // like tec_grab
    block_counter = false; // like tec_counter

    // conditional
    wall_adjacent = false;    // only works near a wall

    needs_ammo = false;       // technique only works if the item is loaded with ammo

    miss_recovery = false; // reduces the total move cost of a miss by 50%, post stumble modifier
    grab_break = false; // allows grab_breaks, like tec_break
}

bool ma_technique::is_valid_character( const Character &u ) const
{
    return reqs.is_valid_character( u );
}

bool ma_technique::can_activate() const
{
    return !crit_tec && !dummy && !defensive && !dodge_counter && !block_counter &&
           !miss_recovery && !grab_break && !attack_vectors.empty();
}

bool ma_technique::activation_allowed( const Character &character,
                                       const std::string_view phase ) const
{
    return activation_allowed( character, phase, nullptr );
}

bool ma_technique::targets_position() const
{
    return flags.count( "LUA_POSITION_TECHNIQUE" ) != 0;
}

bool ma_technique::activation_allowed( const Character &character,
                                       const std::string_view phase, const Creature *target ) const
{
    if( phase == "start" &&
        ccb::domains::character::technique_cooldown_remaining( character,  id ) > 0_turns ) {
        return false;
    }
    if( phase != "menu" && !grapple_action.empty() &&
        ( character.has_effect( grapple_cooldown_effect() ) || character.is_mounted() ||
          character.get_wielded_item() || ccb::domains::character::get_working_arm_count( character ) < 2 ||
          !ccb::domains::character::has_two_arms_lifting( character ) ||
          character.worn_with_flag( flag_RESTRICT_HANDS ) ||
          character.has_effect( effect_incorporeal ) ||
          character.has_effect( effect_downed ) || character.in_sleep_state() ||
          character.get_stamina() < grapple_stamina ) ) {
        return false;
    }
    if( lua_platform_condition_handler.empty() ) {
        return true;
    }
    return ccb::sim::scripting::active_domain_script_port(
               character.world() ).invoke_technique_condition_handler(
               id.str(), lua_platform_mod, lua_platform_condition_handler,
               character, phase, target ).value_or( false );
}

time_duration ma_technique::activation_cooldown( const Character &character ) const
{
    if( lua_platform_cooldown_handler.empty() ) {
        return cooldown;
    }
    const std::optional<double> seconds =
        ccb::sim::scripting::active_domain_script_port(
            character.world() ).invoke_technique_cooldown_handler(
            id.str(), lua_platform_mod, lua_platform_cooldown_handler, character,
            to_seconds<double>( cooldown ) );
    return seconds ? time_duration::from_seconds( static_cast<int>( std::ceil( *seconds ) ) ) :
           cooldown;
}

float ma_technique::charge_damage_multiplier( const Character &character,
        const mounted_charge_profile &profile, const int completed_steps ) const
{
    const double speed = ccb::domains::character::mount_speed( character );
    const float fallback = mounted_charge_multiplier( profile, completed_steps, speed );
    if( lua_platform_charge_damage_handler.empty() || completed_steps <= 0 || speed <= 0.0 ) {
        return fallback;
    }
    return static_cast<float>(
               ccb::sim::scripting::active_domain_script_port(
                   character.world() ).invoke_mounted_charge_damage_handler(
                   id.str(), lua_platform_mod, lua_platform_charge_damage_handler,
                   character, profile, completed_steps, speed ).value_or( fallback ) );
}

bool martial_grapple_blocks_movement( Creature &target )
{
    if( !target.has_effect( effect_martial_grapple ) ) {
        return false;
    }
    Creature *const source = target.get_effect(
                                 effect_martial_grapple ).get_source().resolve_creature( target.world() );
    Character *const holder = source ? source->as_character() : nullptr;
    if( holder && !holder->is_dead_state() && target.is_adjacent( holder, false ) &&
        !holder->is_mounted() && !holder->get_wielded_item() &&
        ccb::domains::character::get_working_arm_count( *holder ) >= 2 &&
        ccb::domains::character::has_two_arms_lifting( *( holder ) ) &&
        !holder->worn_with_flag( flag_RESTRICT_HANDS ) &&
        !holder->has_effect( effect_incorporeal ) &&
        !holder->has_effect( effect_downed ) && !holder->in_sleep_state() &&
        holder->get_stamina() >= 100 ) {
        return true;
    }
    target.remove_effect( effect_martial_grapple );
    return false;
}

efftype_id ma_technique::grapple_cooldown_effect() const
{
    return efftype_id( "martial_grapple_" + grapple_action + "_cooldown" );
}

float ma_technique::damage_bonus( const Character &u, const damage_type_id &type ) const
{
    return bonuses.get_flat( u, affected_stat::DAMAGE, type );
}

float ma_technique::damage_multiplier( const Character &u, const damage_type_id &type ) const
{
    return bonuses.get_mult( u, affected_stat::DAMAGE, type );
}

float ma_technique::hit_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::HIT );
}

float ma_technique::move_cost_multiplier( const Character &u ) const
{
    return bonuses.get_mult( u, affected_stat::MOVE_COST );
}

float ma_technique::move_cost_penalty( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::MOVE_COST );
}

float ma_technique::armor_penetration( const Character &u, const damage_type_id &type ) const
{
    return bonuses.get_flat( u, affected_stat::ARMOR_PENETRATION, type );
}

namespace
{
void append_technique_aoe_and_control_desc( std::string &dump, const std::string &aoe,
        int knockback_dist, bool knockback_follow,
        int down_dur, int stun_dur,
        bool disarms, bool take_weapon )
{
    if( aoe == "wide" ) {
        dump += _( "* Will attack in a <info>wide arc</info> in front of you" ) + std::string( "\n" );
    } else if( aoe == "spin" ) {
        dump += _( "* Will attack <info>adjacent</info> enemies around you" ) + std::string( "\n" );
    } else if( aoe == "impale" ) {
        dump += _( "* Will <info>attack</info> your target and another <info>one behind</info> it" ) +
                std::string( "\n" );
    }
    if( knockback_dist ) {
        dump += string_format( n_gettext( "* Will <info>knock back</info> enemies <stat>%d tile</stat>",
                                          "* Will <info>knock back</info> enemies <stat>%d tiles</stat>",
                                          knockback_dist ),
                               knockback_dist ) + "\n";
    }
    if( knockback_follow ) {
        dump += _( "* Will <info>follow</info> enemies after knockback." ) + std::string( "\n" );
    }
    if( down_dur ) {
        dump += string_format( n_gettext( "* Will <info>down</info> enemies for <stat>%d turn</stat>",
                                          "* Will <info>down</info> enemies for <stat>%d turns</stat>",
                                          down_dur ),
                               down_dur ) + "\n";
    }
    if( stun_dur ) {
        dump += string_format( n_gettext( "* Will <info>stun</info> target for <stat>%d turn</stat>",
                                          "* Will <info>stun</info> target for <stat>%d turns</stat>",
                                          stun_dur ),
                               stun_dur ) + "\n";
    }
    if( disarms ) {
        dump += _( "* Will <info>disarm</info> the target" ) + std::string( "\n" );
    }
    if( take_weapon ) {
        dump += _( "* Will <info>disarm</info> the target and <info>take their weapon</info>" ) +
                std::string( "\n" );
    }
}
} // namespace

std::string ma_technique::get_description( const Character *const u ) const
{
    std::string dump;
    std::string type;

    if( block_counter ) {
        type = _( "Block Counter" );
    } else if( dodge_counter ) {
        type = _( "Dodge Counter" );
    } else if( miss_recovery ) {
        type = _( "Miss Recovery" );
    } else if( grab_break ) {
        type = _( "Grab Break" );
    } else if( defensive ) {
        type = _( "Defensive" );
    } else {
        type = _( "Offensive" );
    }

    dump += string_format( _( "<bold>Type:</bold> %s" ), type ) + "\n";

    if( can_activate() ) {
        dump += _( "* Can be selected as an active technique" ) + std::string( "\n" );
        if( cooldown > 0_turns || !lua_platform_cooldown_handler.empty() ) {
            dump += string_format( _( "* Base active cooldown: %s" ),
                                   to_string( u != nullptr ? u->world() : nullptr, cooldown ) ) + "\n";
        }
        if( !lua_platform_cooldown_handler.empty() ) {
            dump += _( "* Cooldown is adjusted when the technique is used" ) + std::string( "\n" );
        }
    }
    if( !grapple_action.empty() ) {
        dump += string_format( _( "* Stamina: at least %d (increases with target weight)\n" ),
                               grapple_stamina );
        dump += string_format( _( "* Cooldown: %s (shared by grappling actions of the same kind)\n" ),
                               to_string( u != nullptr ? u->world() : nullptr, grapple_cooldown ) );
        dump += _( "* Requires two free, working arms.  Size and weight limit control and throw strength.\n" );
    }

    std::string temp = bonuses.get_description();
    if( !temp.empty() ) {
        dump += _( "<bold>Bonus:</bold> " ) + std::string( "\n" ) + temp;
    }

    dump += reqs.get_description( u );

    dump += string_format( _( condition_desc ) ) + "\n";

    if( weighting > 1 ) {
        dump += string_format( _( "* <info>Greater chance</info> to activate: <stat>+%d%%</stat>" ),
                               ( 100 * ( weighting - 1 ) ) ) + "\n";
    } else if( weighting < -1 ) {
        dump += string_format( _( "* <info>Lower chance</info> to activate: <stat>1/%d</stat>" ),
                               std::abs( weighting ) ) + "\n";
    }

    if( crit_ok ) {
        dump += _( "* Can activate on a <info>normal</info> or a <info>crit</info> hit" ) +
                std::string( "\n" );
    } else if( crit_tec ) {
        dump += _( "* Will only activate on a <info>crit</info>" ) + std::string( "\n" );
    }

    if( reach_ok ) {
        dump += _( "* Can activate on a <info>normal</info> or a <info>reach attack</info> hit" ) +
                std::string( "\n" );
    } else if( reach_tec ) {
        dump += _( "* Will only activate on a <info>reach attack</info>" ) + std::string( "\n" );
    }

    if( side_switch ) {
        dump += _( "* Moves target <info>behind</info> you" ) + std::string( "\n" );
    }

    if( wall_adjacent ) {
        dump += _( "* Will only activate while <info>near</info> to a <info>wall</info>" ) +
                std::string( "\n" );
    }

    if( dodge_counter ) {
        dump += _( "* Will <info>counterattack</info> when you <info>dodge</info>" ) + std::string( "\n" );
    }

    if( block_counter ) {
        dump += _( "* Will <info>counterattack</info> when you <info>block</info>" ) + std::string( "\n" );
    }

    if( miss_recovery ) {
        dump += _( "* Reduces the time of a <info>miss</info> by <info>half</info>" ) +
                std::string( "\n" );
    }

    if( grab_break ) {
        dump += _( "* Will <info>break</info> a <info>grab</info>" ) + std::string( "\n" );
    }

    append_technique_aoe_and_control_desc(
        dump, aoe, knockback_dist, knockback_follow, down_dur, stun_dur, disarms, take_weapon );

    return dump;
}

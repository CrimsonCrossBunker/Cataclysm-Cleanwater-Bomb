#pragma once
#ifndef CATA_SRC_MTYPE_HDR_TYPES_H
#define CATA_SRC_MTYPE_HDR_TYPES_H

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/magic.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class Creature;
class JsonObject;
class monster;
struct const_dialogue;
struct dealt_projectile_attack;
template <typename E> struct enum_traits;

using mon_action_death  = void ( * )( monster & );
using mon_action_attack = bool ( * )( monster * );
using mon_action_defend = void ( * )( monster &, Creature *, dealt_projectile_attack const * );
using bodytype_id = std::string;

// These are triggers which may affect the monster's anger or morale.
// They are handled in monster::check_triggers(), in monster.cpp
enum class mon_trigger : int {
    STALK,              // Increases when following the player
    HOSTILE_WEAK,       // Hurt hostile player/npc/monster seen
    HOSTILE_CLOSE,      // Hostile creature within a few tiles
    HOSTILE_SEEN,       // Hostile creature in visual range
    HURT,               // We are hurt
    FIRE,               // Fire nearby
    FRIEND_DIED,        // A monster of the same type died
    FRIEND_ATTACKED,    // A monster of the same type attacked
    SOUND,              // Heard a sound
    PLAYER_NEAR_BABY,   // Player/npc is near a baby monster of this type
    MATING_SEASON,      // It's the monster's mating season (defined by baby_flags)
    BRIGHT_LIGHT,       // Illumination in the monster's tile is 75% of full daylight or higher

    LAST               // This item must always remain last.
};

template<>
struct enum_traits<mon_trigger> {
    static constexpr mon_trigger last = mon_trigger::LAST;
};

struct mon_flag {
    mon_flag_str_id id = mon_flag_str_id::NULL_ID();
    bool was_loaded = false;

    void load( const JsonObject &jo, std::string_view src );
    static void load_mon_flags( const JsonObject &jo, const std::string &src );
    static void finalize_all();
    static void reset();
    static const std::vector<mon_flag> &get_all();
};

// Fast access to monster flags used in game logic.
//
// These are only safe to use after set_mon_flag_ids is called during game load.
// NOLINTNEXTLINE(cata-static-int_id-constants)
extern mon_flag_id mon_flag_ACIDPROOF,
       mon_flag_ACIDTRAIL,
       mon_flag_ACID_BLOOD,
       mon_flag_ALL_SEEING,
       mon_flag_ALWAYS_SEES_YOU,
       mon_flag_ALWAYS_VISIBLE,
       mon_flag_ANIMAL,
       mon_flag_APPEARS_NEUTRAL,
       mon_flag_AQUATIC,
       mon_flag_ARTHROPOD_BLOOD,
       mon_flag_ATTACKMON,
       mon_flag_ATTACK_LOWER,
       mon_flag_ATTACK_UPPER,
       mon_flag_BADVENOM,
       mon_flag_BASHES,
       mon_flag_BILE_BLOOD,
       mon_flag_BORES,
       mon_flag_CAMOUFLAGE,
       mon_flag_CANPLAY,
       mon_flag_CAN_BE_CULLED,
       mon_flag_CAN_DIG,
       mon_flag_CAN_OPEN_DOORS,
       mon_flag_CLIMBS,
       mon_flag_CLUMSY_ATTACKS,
       mon_flag_COMBAT_MOUNT,
       mon_flag_CONSOLE_DESPAWN,
       mon_flag_CONVERSATION,
       mon_flag_COPY_SUMMONER_LOOK,
       mon_flag_COPY_AVATAR_LOOK,
       mon_flag_CORNERED_FIGHTER,
       mon_flag_DEADLY_VIRUS,
       mon_flag_DESTROYS,
       mon_flag_DIGS,
       mon_flag_DOGFOOD,
       mon_flag_DORMANT,
       mon_flag_DRACULIN_IMMUNE,
       mon_flag_GEN_DORMANT,
       mon_flag_DRIPS_GASOLINE,
       mon_flag_DRIPS_NAPALM,
       mon_flag_DROPS_AMMO,
       mon_flag_EATS,
       mon_flag_ELECTRIC,
       mon_flag_ELECTRIC_FIELD,
       mon_flag_ELECTRONIC,
       mon_flag_FAE_CREATURE,
       mon_flag_FILTHY,
       mon_flag_FIREPROOF,
       mon_flag_FIREY,
       mon_flag_FISHABLE,
       mon_flag_FLASHBANGPROOF,
       mon_flag_FLIES,
       mon_flag_GOODHEARING,
       mon_flag_GRABS,
       mon_flag_GROUP_BASH,
       mon_flag_GROUP_MORALE,
       mon_flag_GUILT_ANIMAL,
       mon_flag_GUILT_CHILD,
       mon_flag_GUILT_HUMAN,
       mon_flag_GUILT_OTHERS,
       mon_flag_HARDTOSHOOT,
       mon_flag_HAS_MIND,
       mon_flag_HEARS,
       mon_flag_HIT_AND_RUN,
       mon_flag_HUMAN,
       mon_flag_ID_CARD_DESPAWN,
       mon_flag_IMMOBILE,
       mon_flag_INFRARED_VISION,
       mon_flag_INSECTICIDEPROOF,
       mon_flag_INTERIOR_AMMO,
       mon_flag_KEENNOSE,
       mon_flag_KEEP_DISTANCE,
       mon_flag_LOCKS_ON,
       mon_flag_LOUDMOVES,
       mon_flag_MECH_DEFENSIVE,
       mon_flag_MECH_RECON_VISION,
       mon_flag_MILKABLE,
       mon_flag_MIND_SEEING,
       mon_flag_NEMESIS,
       mon_flag_NEVER_WANDER,
       mon_flag_NIGHT_INVISIBILITY,
       mon_flag_NOGIB,
       mon_flag_NOHEAD,
       mon_flag_NOT_HALLUCINATION,
       mon_flag_NO_BREATHE,
       mon_flag_NO_BREED,
       mon_flag_NO_FUNG_DMG,
       mon_flag_NO_NECRO,
       mon_flag_ONE_DIMENSIONAL_X,
       mon_flag_ONE_DIMENSIONAL_Y,
       mon_flag_ONE_DIMENSIONAL_Z,
       mon_flag_PACIFIST,
       mon_flag_PARALYZEVENOM,
       mon_flag_PATH_AVOID_DANGER,
       mon_flag_PATH_AVOID_FALL,
       mon_flag_PATH_AVOID_FIRE,
       mon_flag_PAY_BOT,
       mon_flag_PERMANENT_INVISIBILITY,
       mon_flag_PET_HARNESSABLE,
       mon_flag_PET_MOUNTABLE,
       mon_flag_PET_WONT_FOLLOW,
       mon_flag_PHOTOPHOBIC,
       mon_flag_PLANT_BLOOD,
       mon_flag_PLASTIC,
       mon_flag_POISON,
       mon_flag_PRIORITIZE_TARGETS,
       mon_flag_PULP_PRYING,
       mon_flag_PUSH_MON,
       mon_flag_PUSH_VEH,
       mon_flag_QUEEN,
       mon_flag_QUIETDEATH,
       mon_flag_QUIETMOVES,
       mon_flag_RANGED_ATTACKER,
       mon_flag_REVIVES,
       mon_flag_REVIVES_HEALTHY,
       mon_flag_RIDEABLE_MECH,
       mon_flag_SEES,
       mon_flag_SHORTACIDTRAIL,
       mon_flag_SILENT_DISAPPEAR,
       mon_flag_SILENTMOVES,
       mon_flag_SLUDGEPROOF,
       mon_flag_SLUDGETRAIL,
       mon_flag_SMALLSLUDGETRAIL,
       mon_flag_SMALL_HIDER,
       mon_flag_SMELLS,
       mon_flag_STUMBLES,
       mon_flag_STUN_IMMUNE,
       mon_flag_SUNDEATH,
       mon_flag_SWARMS,
       mon_flag_SWIMS,
       mon_flag_TEEP_IMMUNE,
       mon_flag_TRUESIGHT,
       mon_flag_UNBREAKABLE_MORALE,
       mon_flag_VAMP_VIRUS,
       mon_flag_VENOM,
       mon_flag_WARM,
       mon_flag_WATER_CAMOUFLAGE,
       mon_flag_WEBWALK,
       mon_flag_WIELDED_WEAPON;

// Initializes all hardcoded flags above. String flags must already be loaded.
void set_mon_flag_ids();

/** Used to store monster effects placed on attack */
struct mon_effect_data {
    // The type of the effect.
    efftype_id id;
    // The percent chance of causing the effect.
    float chance;
    // Whether the effect is permanent.
    bool permanent;
    bool affect_hit_bp;
    bodypart_str_id bp;
    // The range of the durations (in turns) of the effect.
    std::pair<int, int> duration;
    // The range of the intensities of the effect.
    std::pair<int, int> intensity;
    // The message to print, if the player causes the effect.
    std::string message;

    mon_effect_data();
    void load( const JsonObject &jo );
    void deserialize( const JsonObject &jo ) {
        load( jo );
    }
};

/** Pet food data */
struct pet_food_data {
    std::set<std::string> food;
    std::string pet;
    std::string feed;

    bool was_loaded = false;
    void load( const JsonObject &jo );
    void deserialize( const JsonObject &data );
};

struct monster_block_data {
    int chance = 0;
    int effectiveness = 0;
    int count = 0;
    bool ranged = false;
};

/** movement data */
struct move_skills_data {
    // 10 means max movecost of 500 * terrain-difficulty with 0 skill
    const static int max_movemod_penalty = 10;
    std::optional<int> climb;
    std::optional<int> dig;
    std::optional<int> swim;

    bool was_loaded = false;
    void load( const JsonObject &jo );
    void deserialize( const JsonObject &data );
    bool handle_extend( const JsonValue &jv );
    bool handle_delete( const JsonValue &jv );
};

enum class mdeath_type {
    NORMAL,
    SPLATTER,
    BROKEN,
    NO_CORPSE,
    LAST
};

template<>
struct enum_traits<mdeath_type> {
    static constexpr mdeath_type last = mdeath_type::LAST;
};

struct monster_death_effect {
    bool was_loaded = false;
    bool has_effect = false;
    fake_spell sp;
    std::optional<effect_on_condition_id> eoc;
    translation death_message;
    mdeath_type corpse_type = mdeath_type::NORMAL;
    std::string lua_platform_mod;
    std::string lua_platform_handler;

    void load( const JsonObject &jo );
    void deserialize( const JsonObject &data );
};

struct mount_item_data {
    /**
     * If this monster is a rideable mount that spawns with a tied item (leash), this is the tied item id
     */
    itype_id tied;
    /**
     * If this monster is a rideable mount that spawns with a tack item, this is the tack item id
     */
    itype_id tack;
    /**
     * If this monster is a rideable mount that spawns with armor, this is the armor item id
     */
    itype_id armor;
    /**
     * If this monster is a rideable mount that spawns with storage bags, this is the storage item id
     */
    itype_id storage;

    void deserialize( const JsonObject &jo );
};

struct reproduction_type {
    mtype_id baby_monster = mtype_id::NULL_ID();
    mongroup_id baby_monster_group = mongroup_id::NULL_ID();
    itype_id baby_egg = itype_id::NULL_ID();
    item_group_id baby_egg_group = item_group_id::NULL_ID();
};

struct revive_type {
    std::function<bool( const_dialogue const & )> condition;
    mtype_id revive_mon = mtype_id::NULL_ID();
    mongroup_id revive_monster_group = mongroup_id::NULL_ID();

    void deserialize( const JsonObject &jo );
};

#endif // CATA_SRC_MTYPE_HDR_TYPES_H

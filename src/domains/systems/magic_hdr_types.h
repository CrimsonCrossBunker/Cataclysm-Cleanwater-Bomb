#pragma once
#ifndef CATA_SRC_MAGIC_HDR_TYPES_H
#define CATA_SRC_MAGIC_HDR_TYPES_H

#include <optional>
#include <string>

#include "core/world_services_fwd.h"
#include "domains/systems/event_subscriber.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"

class Creature;
class JsonObject;
class JsonOut;
class spell;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

template <typename E> struct enum_traits;

enum class spell_flag : int {
    PERMANENT, // items or creatures spawned with this spell do not disappear and die as normal
    PERMANENT_ALL_LEVELS, // items spawned with this spell do not disappear even if the spell is not max level
    PERCENTAGE_DAMAGE, //the spell deals damage based on the targets current hp.
    SPLIT_DAMAGE, // spell apply damage across all limbs. Works only with characters, for monsters do not have limbs
    IGNORE_WALLS, // spell's aoe goes through walls
    NO_PROJECTILE, // spell's original targeting area can be targeted through walls
    SWAP_POS, // a projectile spell swaps the positions of the caster and target
    HOSTILE_SUMMON, // summon spell always spawns a hostile monster
    HOSTILE_50, // summoned monster spawns friendly 50% of the time
    POLYMORPH_GROUP, // polymorph spell chooses a monster from a group
    FRIENDLY_POLY, // polymorph spell makes the monster friendly
    SILENT, // spell makes no noise at target
    NO_EXPLOSION_SFX, // spell has no visual explosion
    LOUD, // spell makes extra noise at target
    VERBAL, // spell makes noise at caster location, mouth encumbrance affects fail %
    SOMATIC, // arm encumbrance affects fail % and casting time (slightly)
    NO_HANDS, // hands do not affect spell energy cost
    UNSAFE_TELEPORT, // teleport spell risks killing the caster or others
    TARGET_TELEPORT, // aoe is teleport variance from target
    NO_LEGS, // legs do not affect casting time
    CONCENTRATE, // focus affects spell fail %
    TOUCH_REQUIRED, // attack spell requires an attack roll vs dodge to successfully affect the target
    RANDOM_AOE, // picks random number between min+increment*level and max instead of normal behavior
    RANDOM_DAMAGE, // picks random number between min+increment*level and max instead of normal behavior
    RANDOM_DURATION, // picks random number between min+increment*level and max instead of normal behavior
    RANDOM_TARGET, // picks a random valid target within your range instead of normal behavior.
    RANDOM_CRITTER, // same as RANDOM_TARGET but ignores ground
    MUTATE_TRAIT, // overrides the mutate spell_effect to use a specific trait_id instead of a category
    WONDER, // instead of casting each of the extra_spells, it picks N of them and casts them (where N is std::min( damage(), number_of_spells ))
    EXTRA_EFFECTS_FIRST, // the extra effects are cast before the main spell.
    PAIN_NORESIST, // pain altering spells can't be resisted (like with the deadened trait)
    NO_FAIL, // this spell cannot fail when you cast it
    HIDDEN_SPELL, // this spell never shows any message when cast
    SPAWN_GROUP, // spawn or summon from an item or monster group, instead of individual item/monster ID
    IGNITE_FLAMMABLE, // if spell effect area has any thing flammable, a fire will be produced
    MUST_HAVE_CLASS_TO_LEARN, // you can't learn the spell unless you already have the class.
    SPAWN_WITH_DEATH_DROPS, // allow summoned monsters to drop their usual death drops
    NO_CORPSE_QUIET, // allow summoned monsters to vanish/leave without leaving a corpse
    NON_MAGICAL, // ignores spell resistance
    PSIONIC, // psychic powers instead of traditional magic
    RECHARM, // charm_monster spell adds to duration of existing charm_monster effect
    CHARM_PET, // Applies the pet friendliness adjustment to a monster when charming them
    EVOCATION_SPELL, // Evocation spell category, used for Magiclysm proficiencies
    CHANNELING_SPELL, // Channeling spell category, used for Magiclysm proficiencies
    CONJURATION_SPELL, // Conjuration spell category, used for Magiclysm proficiencies
    ENHANCEMENT_SPELL, // Enhancement spell category, used for Magiclysm proficiencies
    ENERVATION_SPELL, // Enervation spell category, used for Magiclysm proficiencies
    CONVEYANCE_SPELL, // Conveyance spell category, used for Magiclysm proficiencies
    RESTORATION_SPELL, // Restoration spell category, used for Magiclysm proficiencies
    TRANSFORMATION_SPELL, // Transformation spell category, used for Magiclysm proficiencies
    LAST
};

enum class spell_target : int {
    ally,
    hostile,
    self,
    ground,
    none,
    item,
    field,
    vehicle,
    num_spell_targets
};

enum class spell_shape : int {
    // circular blast area
    blast,
    // hits anything in a line from the caster to the target with a width
    line,
    // aoe is radius of the arc
    cone,
    num_shapes
};

template<>
struct enum_traits<spell_shape> {
    static constexpr spell_shape last = spell_shape::num_shapes;
};

template<>
struct enum_traits<spell_target> {
    static constexpr spell_target last = spell_target::num_spell_targets;
};

template<>
struct enum_traits<spell_flag> {
    static constexpr spell_flag last = spell_flag::LAST;
};

struct fake_spell {
    spell_id id;

    static const std::optional<int> max_level_default;
    // max level this spell can be
    // if null pointer, spell can be up to its own max level
    std::optional<int> max_level;

    static const int level_default;
    // level for things that need it
    int level = level_default;

    static const bool self_default;
    // target tripoint is source (true) or target (false)
    bool self = self_default;

    static const int trigger_once_in_default;
    // a chance to trigger the enchantment spells
    int trigger_once_in = trigger_once_in_default;
    // a message when the enchantment is triggered
    translation trigger_message; // NOLINT(cata-serialize)
    // a message when the enchantment is triggered and is on npc
    translation npc_trigger_message; // NOLINT(cata-serialize)

    fake_spell() = default;
    explicit fake_spell( const spell_id &sp_id, bool hit_self = false,
                         const std::optional<int> &max_level = std::nullopt ) : id( sp_id ),
        max_level( max_level ), self( hit_self ) {}

    bool operator==( const fake_spell &rhs ) const {
        return id == rhs.id &&
               max_level == rhs.max_level &&
               level == rhs.level &&
               self == rhs.self &&
               trigger_once_in == rhs.trigger_once_in &&
               trigger_message == rhs.trigger_message &&
               npc_trigger_message == rhs.npc_trigger_message;
    }

    // gets the spell with an additional override for minimum level (default 0)
    spell get_spell( const Creature &caster, int min_level_override = 0 ) const;
    spell get_spell() const;

    bool is_valid() const;
    void load( const JsonObject &jo );
    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &data );
};

class spell_events : public event_subscriber
{
    public:
        using event_subscriber::notify;
        bool needs_talker() const override {
            return false;
        }
        void notify( const cata::event & ) override;
        void bind_world( ccb::sim::WorldRuntime *w ) noexcept {
            world_.bind( w );
        }
        ccb::sim::WorldRuntime *world() const noexcept {
            return world_.get();
        }
    private:
        ccb::sim::WorldBinding world_;
};

#endif // CATA_SRC_MAGIC_HDR_TYPES_H

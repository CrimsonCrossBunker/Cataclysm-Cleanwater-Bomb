#include "domains/combat/melee.h"
#include "sim/session/viewport_presentation_port.h"

#include "combat_internal.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/anatomy.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/world/choice_session.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monattack.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"

static const efftype_id effect_venom_dmg( "venom_dmg" );
static const efftype_id effect_venom_weaken( "venom_weaken" );
static const efftype_id effect_venom_player1( "venom_player1" );
static const efftype_id effect_venom_player2( "venom_player2" );
static const material_id material_steel( "steel" );

void Creature::apply_character_venom( const bool strong )
{
    add_effect( effect_venom_dmg, strong ? 15_minutes : 10_minutes );
    if( strong ) {
        add_effect( effect_venom_weaken, 5_minutes );
    }
}

void monster::apply_character_venom( const bool strong )
{
    add_effect( strong ? effect_venom_player2 : effect_venom_player1, 1_minutes );
}

void Creature::emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const
{
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return;
    }
    sfx::generate_melee_sound( world(), weapon, attacker_pos, pos_bub(), true, false, "flesh" );
}

void monster::emit_melee_hit_sfx( const item &weapon, const tripoint_bub_ms &attacker_pos ) const
{
    if( world() == nullptr || world()->active_map_context() == nullptr ) {
        return;
    }
    sfx::generate_melee_sound( world(), weapon, attacker_pos, pos_bub(), true, true,
                               made_of( material_steel ) ? "steel" : "flesh" );
}

void Character::on_after_character_melee( map &here, Character &attacker )
{
    dealt_projectile_attack dp = dealt_projectile_attack();
    on_hit( &here, &attacker, bodypart_str_id::NULL_ID().id(), 0.0f, &dp );
}

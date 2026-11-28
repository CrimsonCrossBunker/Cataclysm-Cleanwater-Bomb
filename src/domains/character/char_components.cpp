#include "domains/character/character_components.h"

#include <algorithm>

#include "addiction.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_martial_arts.h"
#include "craft_command.h"
#include "inventory.h"
#include "item.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "morale.h"
#include "pathfinding.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "skill.h"
#include "temp_crafting_inventory.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

consumption_event::consumption_event( const item &food ) : time( calendar::turn )
{
    type_id = food.typeId();
    component_hash = ccb::domains::items::make_component_hash( food );
}

namespace ccb::domains::character
{

namespace
{

ccb::sim::body::body_part_tag map_body_part_tag( const body_part_type &bpt ) noexcept
{
    const bp_type limb_type = bpt.primary_limb_type();
    if( limb_type == bp_type::leg || limb_type == bp_type::foot || limb_type == bp_type::wing ) {
        return ccb::sim::body::body_part_tag::locomotion;
    }
    if( limb_type == bp_type::arm || limb_type == bp_type::hand || limb_type == bp_type::tail ) {
        return ccb::sim::body::body_part_tag::manipulator;
    }
    if( limb_type == bp_type::sensor ) {
        return ccb::sim::body::body_part_tag::sensor;
    }
    return ( limb_type == bp_type::head || limb_type == bp_type::torso || bpt.is_vital )
           ? ccb::sim::body::body_part_tag::vital
           : ccb::sim::body::body_part_tag::organ;
}

} // namespace

CharacterIdentity::CharacterIdentity() = default;
CharacterIdentity::~CharacterIdentity() = default;
CharacterIdentity::CharacterIdentity( CharacterIdentity && ) noexcept( map_is_noexcept ) = default;
CharacterIdentity &CharacterIdentity::operator=( CharacterIdentity && )
noexcept( list_is_noexcept ) = default;

CharacterBody::CharacterBody() : size_class( creature_size::medium ) {}
CharacterBody::~CharacterBody() = default;
CharacterBody::CharacterBody( CharacterBody && ) noexcept( map_is_noexcept ) = default;
CharacterBody &CharacterBody::operator=( CharacterBody && ) noexcept( list_is_noexcept ) = default;

std::vector<ccb::sim::body::body_part_state> CharacterBody::read_sim_parts( const Character &actor )
{
    std::vector<ccb::sim::body::body_part_state> out;
    const std::vector<bodypart_id> parts = actor.get_all_body_parts();
    out.reserve( parts.size() );
    for( const bodypart_id &bp : parts ) {
        const body_part_type &bpt = bp.obj();
        out.push_back( {
            bp.id().str(),
            map_body_part_tag( bpt ),
            actor.get_part_hp_cur( bp ),
            actor.get_part_hp_max( bp ),
            std::max( 0.1f, bpt.hit_size ),
        } );
    }
    return out;
}

float CharacterBody::capability_factor( const Character &actor,
                                        const ccb::sim::body::body_part_tag tag )
{
    return ccb::sim::body::compute_capability_factor( read_sim_parts( actor ), tag );
}

CharacterMetabolism::CharacterMetabolism() = default;
CharacterMetabolism::~CharacterMetabolism() = default;
CharacterMetabolism::CharacterMetabolism( CharacterMetabolism && )
noexcept( map_is_noexcept ) = default;
CharacterMetabolism &CharacterMetabolism::operator=( CharacterMetabolism && )
noexcept( list_is_noexcept ) = default;

CharacterInventoryAndWorn::CharacterInventoryAndWorn() = default;
CharacterInventoryAndWorn::~CharacterInventoryAndWorn() = default;
CharacterInventoryAndWorn::CharacterInventoryAndWorn( CharacterInventoryAndWorn && )
noexcept( map_is_noexcept ) = default;
CharacterInventoryAndWorn &CharacterInventoryAndWorn::operator=(
    CharacterInventoryAndWorn && ) noexcept( list_is_noexcept ) = default;

CharacterProgression::CharacterProgression() = default;
CharacterProgression::~CharacterProgression() = default;
CharacterProgression::CharacterProgression( CharacterProgression && )
noexcept( map_is_noexcept ) = default;
CharacterProgression &CharacterProgression::operator=( CharacterProgression && )
noexcept( list_is_noexcept ) = default;

CharacterMind::CharacterMind() = default;
CharacterMind::~CharacterMind() = default;
CharacterMind::CharacterMind( CharacterMind && ) noexcept( map_is_noexcept ) = default;
CharacterMind &CharacterMind::operator=( CharacterMind && ) noexcept( list_is_noexcept ) = default;

bool CharacterHasMissionItemFilter::operator()( const item &it ) const
{
    return it.mission_id == mission_id || ccb::domains::items::has_any_with( it,  [&]( const item & sub ) {
        return sub.mission_id == mission_id;
    }, pocket_type::E_FILE_STORAGE );
}

} // namespace ccb::domains::character

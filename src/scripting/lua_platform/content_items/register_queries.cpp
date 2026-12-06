#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool items_content_transaction::was_applied() const
{
    return pimpl_->applied;
}

bool items_content_transaction::has_requirements() const
{
    return !pimpl_->requirements.empty();
}

bool items_content_transaction::has_requirement_changes() const
{
    return pimpl_->requirement_changes;
}

bool items_content_transaction::defines_tool_quality( const std::string_view id ) const
{
    return defines_registration( pimpl_->tool_qualities, id );
}

items_content_staged_ids items_content_transaction::staged_ids() const
{
    items_content_staged_ids result;
    const auto collect = []( const auto & registrations, std::set<std::string> &ids ) {
        for( const auto &entry : registrations ) {
            ids.insert( entry.definition->id );
        }
    };
    collect( pimpl_->tool_qualities, result.tool_qualities );
    collect( pimpl_->skill_displays, result.skill_displays );
    collect( pimpl_->skills, result.skills );
    collect( pimpl_->vitamins, result.vitamins );
    collect( pimpl_->json_flags, result.json_flags );
    collect( pimpl_->math_functions, result.math_functions );
    collect( pimpl_->damage_types, result.damage_types );
    collect( pimpl_->materials, result.materials );
    collect( pimpl_->proficiencies, result.proficiencies );
    collect( pimpl_->proficiency_categories, result.proficiency_categories );
    collect( pimpl_->weapon_categories, result.weapon_categories );
    collect( pimpl_->ammunition_types, result.ammunition_types );
    collect( pimpl_->item_categories, result.item_categories );
    collect( pimpl_->crafting_categories, result.crafting_categories );
    for( const item_registration &entry : pimpl_->items ) {
        if( !entry.definition->is_abstract ) {
            result.items.insert( entry.definition->id );
        }
    }
    collect( pimpl_->item_groups, result.item_groups );
    collect( pimpl_->recipes, result.recipes );
    collect( pimpl_->requirements, result.requirements );
    collect( pimpl_->scent_types, result.scent_types );
    collect( pimpl_->ammo_effects, result.ammo_effects );
    collect( pimpl_->butchery_requirement_entries, result.butchery_requirements );
    collect( pimpl_->item_actions, result.item_actions );
    return result;
}
bool items_content_transaction::defines_skill( const std::string_view id ) const
{
    return defines_registration( pimpl_->skills, id );
}
bool items_content_transaction::defines_vitamin( const std::string_view id ) const
{
    return defines_registration( pimpl_->vitamins, id );
}
bool items_content_transaction::defines_json_flag( const std::string_view id ) const
{
    return defines_registration( pimpl_->json_flags, id );
}
bool items_content_transaction::defines_math_function( const std::string_view id ) const
{
    return defines_registration( pimpl_->math_functions, id );
}
bool items_content_transaction::defines_damage_type( const std::string_view id ) const
{
    return defines_registration( pimpl_->damage_types, id );
}
bool items_content_transaction::defines_material( const std::string_view id ) const
{
    return defines_registration( pimpl_->materials, id );
}
bool items_content_transaction::defines_proficiency( const std::string_view id ) const
{
    return defines_registration( pimpl_->proficiencies, id );
}
bool items_content_transaction::defines_item( const std::string_view id ) const
{
    return std::any_of( pimpl_->items.begin(),
    pimpl_->items.end(), [id]( const item_registration & entry ) {
        return !entry.definition->is_abstract && entry.definition->id == id;
    } );
}
bool items_content_transaction::defines_item_group( const std::string_view id ) const
{
    return defines_registration( pimpl_->item_groups, id );
}
bool items_content_transaction::defines_recipe( const std::string_view id ) const
{
    return defines_registration( pimpl_->recipes, id );
}
bool items_content_transaction::defines_requirement( const std::string_view id ) const
{
    return defines_registration( pimpl_->requirements, id );
}
bool items_content_transaction::defines_scent_type( const std::string_view id ) const
{
    return defines_registration( pimpl_->scent_types, id );
}

bool items_content_transaction::find_item_handler( const std::string_view item_id,
        const std::string_view phase, std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->items.rbegin(), pimpl_->items.rend(),
    [item_id]( const item_registration & entry ) {
        return entry.definition->id == item_id;
    } );
    if( found == pimpl_->items.rend() ) {
        handler_id.clear();
        return false;
    }
    handler_id = phase == "use" ? found->definition->use_handler :
                 phase == "consume" ? found->definition->consume_handler : std::string();
    return true;
}

bool items_content_transaction::find_damage_handler( const std::string_view damage_id,
        const std::string_view phase, std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->damage_types.rbegin(), pimpl_->damage_types.rend(),
    [damage_id]( const damage_type_registration & entry ) {
        return entry.definition->id == damage_id;
    } );
    if( found == pimpl_->damage_types.rend() ) {
        return false;
    }
    handler_id = phase == "on_hit" ? found->definition->on_hit_handler :
                 phase == "on_damage" ? found->definition->on_damage_handler : std::string();
    return true;
}

bool items_content_transaction::find_ammo_effect_handler( const std::string_view ammo_effect_id,
        std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->ammo_effects.rbegin(), pimpl_->ammo_effects.rend(),
    [ammo_effect_id]( const ammo_effect_registration & entry ) {
        return entry.definition->id == ammo_effect_id;
    } );
    if( found == pimpl_->ammo_effects.rend() ) {
        return false;
    }
    handler_id = found->definition->impact_handler;
    return true;
}

bool items_content_transaction::find_plant_lifecycle_handler( const std::string_view target,
        const std::string_view target_id, const std::string_view phase,
        std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->plant_lifecycles.rbegin(), pimpl_->plant_lifecycles.rend(),
    [target, target_id]( const plant_lifecycle_registration & entry ) {
        return entry.definition->target == target && entry.definition->id == target_id;
    } );
    if( found == pimpl_->plant_lifecycles.rend() ) {
        handler_id.clear();
        return false;
    }
    const auto handler = found->definition->handlers.find( std::string( phase ) );
    handler_id = handler == found->definition->handlers.end() ? std::string() : handler->second;
    return true;
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_items.h"

namespace cata::lua_platform
{

bool items_content_transaction::was_applied() const
{
    return false;
}
bool items_content_transaction::has_requirements() const
{
    return false;
}
bool items_content_transaction::has_requirement_changes() const
{
    return false;
}
items_content_staged_ids items_content_transaction::staged_ids() const
{
    return {};
}
bool items_content_transaction::defines_tool_quality( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_skill( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_vitamin( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_json_flag( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_math_function( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_damage_type( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_material( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_proficiency( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_item( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_item_group( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_recipe( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_requirement( std::string_view ) const
{
    return false;
}
bool items_content_transaction::defines_scent_type( std::string_view ) const
{
    return false;
}
bool items_content_transaction::find_item_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool items_content_transaction::find_damage_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool items_content_transaction::find_ammo_effect_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool items_content_transaction::find_plant_lifecycle_handler( std::string_view, std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#include "domains/worldgen/overmap_internal.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/game/world_ops.h"
#include "domains/systems/options.h"
#include "domains/npc/npc.h"
void overmap::insert_npc( const shared_ptr_fast<npc> &who )
{
    if( !who ) {
        return;
    }
    who->bind_world( world() );
    overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
    for( shared_ptr_fast<npc> &entry : npcs ) {
        if( !entry || entry->getID() != who->getID() ) {
            continue;
        }
        if( entry.get() == who.get() ) {
            return;
        }

        // A different object with the same stable id is an explicit
        // replacement, not an ordinary overmap relocation.  Retire the old
        // task records before publishing the replacement instance.
        const shared_ptr_fast<npc> &replaced = entry;
        if( omb != nullptr ) {
            omb->foreach_loaded_camp( [&replaced]( basecamp & camp ) {
                camp.platform_retire_tasks_for_worker( *replaced );
            } );
            omb->platform_unregister_npc( replaced );
        }
        ccb::sim::scripting::domain_script_port( world() ).retire_npc_handle_identity( *replaced );
        entry = who;
        if( omb != nullptr ) {
            omb->platform_register_npc( who );
        }
        if( world() != nullptr ) {
            ccb::domains::game::set_npcs_dirty( *world() );
        }
        if( omb != nullptr ) {
            omb->reconcile_platform_camp_tasks();
        }
        return;
    }
    npcs.push_back( who );
    if( omb != nullptr ) {
        omb->platform_register_npc( who );
    }
    if( world() != nullptr ) {
        ccb::domains::game::set_npcs_dirty( *world() );
    }
    if( omb != nullptr ) {
        omb->reconcile_platform_camp_tasks();
    }
}

shared_ptr_fast<npc> overmap::erase_npc( const character_id &id )
{
    const auto iter = std::find_if( npcs.begin(),
    npcs.end(), [id]( const shared_ptr_fast<npc> &n ) {
        return n->getID() == id;
    } );
    if( iter == npcs.end() ) {
        return nullptr;
    }
    auto ptr = *iter;
    npcs.erase( iter );
    if( world() != nullptr && world()->overmaps() != nullptr ) {
        world()->overmaps()->platform_unregister_npc( ptr );
    }
    if( world() != nullptr ) {
        ccb::domains::game::set_npcs_dirty( *world() );
    }
    return ptr;
}

std::vector<shared_ptr_fast<npc>> overmap::get_npcs( const
                               std::function<bool( const npc & )>
                               &predicate ) const
{
    std::vector<shared_ptr_fast<npc>> result;
    for( const auto &guy : npcs ) {
        if( predicate( *guy ) ) {
            result.push_back( guy );
        }
    }
    return result;
}

bool overmap::has_note( const tripoint_om_omt &p ) const
{
    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        return false;
    }

    for( const om_note &i : layer[p.z() + OVERMAP_DEPTH].notes ) {
        if( i.p == p.xy() ) {
            return true;
        }
    }
    return false;
}

bool overmap::is_marked_dangerous( const tripoint_om_omt &p ) const
{
    if( !inbounds( p ) ) {
        return false;
    }
    for( const om_note &i : layer[p.z() + OVERMAP_DEPTH].notes ) {
        if( !i.dangerous ) {
            continue;
        } else if( p.xy() == i.p ) {
            return true;
        }
        const int radius = i.danger_radius;
        if( i.danger_radius == 0 && i.p != p.xy() ) {
            continue;
        }

        int dist = rl_dist( i.p, p.xy() );
        if( dist <= radius ) {
            return true;
        }
    }
    return false;
}

const std::string &overmap::note( const tripoint_om_omt &p ) const
{
    static const std::string fallback {};

    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        return fallback;
    }

    const auto &notes = layer[p.z() + OVERMAP_DEPTH].notes;
    const auto it = std::find_if( begin( notes ), end( notes ), [&]( const om_note & n ) {
        return n.p == p.xy();
    } );

    return ( it != std::end( notes ) ) ? it->text : fallback;
}

void overmap::add_note( const tripoint_om_omt &p, std::string message )
{
    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        debugmsg( "Attempting to add not to overmap for blank layer %d", p.z() );
        return;
    }

    auto &notes = layer[p.z() + OVERMAP_DEPTH].notes;
    const auto it = std::find_if( begin( notes ), end( notes ), [&]( const om_note & n ) {
        return n.p == p.xy();
    } );

    if( it == std::end( notes ) ) {
        notes.emplace_back( om_note{ std::move( message ), p.xy() } );
    } else if( !message.empty() ) {
        it->text = std::move( message );
    } else {
        notes.erase( it );
    }
    mark_view_dirty();
}

void overmap::mark_note_dangerous( const tripoint_om_omt &p, int radius, bool is_dangerous )
{
    if( !inbounds( p ) ) {
        return;
    }
    for( om_note &i : layer[p.z() + OVERMAP_DEPTH].notes ) {
        if( p.xy() == i.p ) {
            i.dangerous = is_dangerous;
            i.danger_radius = radius;
            mark_view_dirty();
            return;
        }
    }
}

int overmap::note_danger_radius( const tripoint_om_omt &p ) const
{
    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        return -1;
    }

    const auto &notes = layer[p.z() + OVERMAP_DEPTH].notes;
    const auto it = std::find_if( begin( notes ), end( notes ), [&]( const om_note & n ) {
        return n.p == p.xy();
    } );

    return ( it != std::end( notes ) ) && it->dangerous ? it->danger_radius : -1;
}

void overmap::delete_note( const tripoint_om_omt &p )
{
    add_note( p, std::string{} );
}

std::vector<point_abs_omt> overmap::find_notes( const int z, const std::string &text )
{
    std::vector<point_abs_omt> note_locations;
    if( !inbounds( tripoint_om_omt( 0, 0, z ) ) ) {
        return note_locations;
    }
    map_layer &this_layer = layer[z + OVERMAP_DEPTH];
    for( const om_note &note : this_layer.notes ) {
        if( match_include_exclude( note.text, text ) ) {
            note_locations.push_back( project_combine( pos(), note.p ) );
        }
    }
    return note_locations;
}

bool overmap::has_extra( const tripoint_om_omt &p ) const
{
    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        return false;
    }

    for( const om_map_extra &i : layer[p.z() + OVERMAP_DEPTH].extras ) {
        if( i.p == p.xy() ) {
            return true;
        }
    }
    return false;
}

const map_extra_id &overmap::extra( const tripoint_om_omt &p ) const
{
    static const map_extra_id fallback{};

    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        return fallback;
    }

    const auto &extras = layer[p.z() + OVERMAP_DEPTH].extras;
    const auto it = std::find_if( begin( extras ),
    end( extras ), [&]( const om_map_extra & n ) {
        return n.p == p.xy();
    } );

    return ( it != std::end( extras ) ) ? it->id : fallback;
}

void overmap::add_extra( const tripoint_om_omt &p, const map_extra_id &id )
{
    if( p.z() < -OVERMAP_DEPTH || p.z() > OVERMAP_HEIGHT ) {
        debugmsg( "Attempting to add not to overmap for blank layer %d", p.z() );
        return;
    }

    auto &extras = layer[p.z() + OVERMAP_DEPTH].extras;
    const auto it = std::find_if( begin( extras ),
    end( extras ), [&]( const om_map_extra & n ) {
        return n.p == p.xy();
    } );

    if( it == std::end( extras ) ) {
        extras.emplace_back( om_map_extra{ id, p.xy() } );
        add_extra_note( p );
    } else if( !id.is_null() ) {
        it->id = id;
        add_extra_note( p );
    } else {
        extras.erase( it );
    }
    mark_view_dirty();
}

void overmap::add_extra_note( const tripoint_om_omt &p, bool force_add )
{
    if( !inbounds( p ) ) {
        return;
    }
    // overmap::add_extra_note is called from overmap::set_seen - to add notes for already generated,
    // but as yet unseen, tiles.
    const std::vector<om_map_extra> &layer_extras = layer[p.z() + OVERMAP_DEPTH].extras;
    auto extrait = std::find_if( layer_extras.begin(),
    layer_extras.end(), [&p]( const om_map_extra & extra ) {
        return extra.p == p.xy();
    } );
    if( extrait == layer_extras.end() ) {
        return;
    }
    const map_extra_id &extra = extrait->id;

    if( !force_add && !extra->potentially_visible_at( seen( p ) ) ) {
        return;
    }

    if( !force_add && extra->visibility == map_extra_visibility::same_tile ) {
        tripoint_abs_omt target = project_combine( this->pos(), p );
        const Character *const u = world() != nullptr ? world()->primary_avatar() : nullptr;
        if( u == nullptr || target != u->pos_abs_omt() ) {
            return;
        }
    }


    auto_notes::auto_note_settings &auto_note_settings = get_auto_notes_settings();

    // The player has discovered a map extra of this type.
    auto_note_settings.set_discovered( extra );

    if( options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "AUTO_NOTES" ) &&
        options_manager::get_option<bool>( world() != nullptr ? world()->options() : nullptr,
                                           "AUTO_NOTES_MAP_EXTRAS" ) ) {
        // Only place note if the user has not disabled it via the auto note manager
        if( !auto_note_settings.has_auto_note_enabled( extra, true ) ) {
            return;
        }

        const std::optional<auto_notes::custom_symbol> &symbol =
            auto_note_settings.get_custom_symbol( extra );
        const std::string note_symbol = symbol ? ( *symbol ).get_symbol_string() : extra->get_symbol();
        const nc_color note_color = symbol ? ( *symbol ).get_color() : extra->color;
        const std::string mx_note =
            string_format( "%s:%s;<color_yellow>%s</color>: <color_white>%s</color>",
                           note_symbol,
                           get_note_string_from_color( note_color ),
                           extra->name(),
                           extra->description() );
        add_note( p, mx_note );
    }
}

void overmap::delete_extra( const tripoint_om_omt &p )
{
    add_extra( p, map_extra_id::NULL_ID() );
}

std::vector<point_abs_omt> overmap::find_extras( const int z, const std::string &text )
{
    std::vector<point_abs_omt> extra_locations;
    if( !inbounds( tripoint_om_omt( 0, 0, z ) ) ) {
        return extra_locations;
    }
    map_layer &this_layer = layer[z + OVERMAP_DEPTH];
    for( const om_map_extra &extra : this_layer.extras ) {
        const std::string extra_text = extra.id.c_str();
        if( match_include_exclude( extra_text, text ) ) {
            extra_locations.push_back( project_combine( pos(), extra.p ) );
        }
    }
    return extra_locations;
}

std::optional<mapgen_arguments> overmap::get_existing_omt_stack_arguments(
    const point_abs_omt &p ) const
{
    auto it_args = omt_stack_arguments_map.find( p );
    if( it_args != omt_stack_arguments_map.end() ) {
        return it_args->second;
    }
    return std::nullopt;
}

std::optional<cata_variant> overmap::get_existing_omt_stack_argument( const point_abs_omt &p,
        const std::string &param_name ) const
{
    auto it_args = omt_stack_arguments_map.find( p );
    if( it_args != omt_stack_arguments_map.end() ) {
        const std::unordered_map<std::string, cata_variant> &args_map = it_args->second.map;
        auto it_arg = args_map.find( param_name );
        if( it_arg != args_map.end() ) {
            return it_arg->second;
        }
    }
    return std::nullopt;
}

void overmap::add_omt_stack_argument( const point_abs_omt &p, const std::string &param_name,
                                      const cata_variant &value )
{
    omt_stack_arguments_map[p].add( param_name, value );
    mark_mapgen_args_dirty();
}

shared_ptr_fast<npc> overmap::find_npc( const character_id &id ) const
{
    for( const auto &guy : npcs ) {
        if( guy->getID() == id ) {
            return guy;
        }
    }
    return nullptr;
}

shared_ptr_fast<npc> overmap::find_npc_by_unique_id( const std::string &id ) const
{
    for( const auto &guy : npcs ) {
        if( guy->get_unique_id() == id ) {
            return guy;
        }
    }
    return nullptr;
}

void overmap::add_camp( const point_abs_omt &p, const basecamp &camp )
{
    const auto bind_added_camp = [this]( basecamp & target ) {
        if( world() != nullptr ) {
            target.bind_world( world() );
        }
    };
    const auto inserted = camps.emplace( p, camp );
    if( inserted.second ) {
        bind_added_camp( inserted.first->second );
        ccb::sim::scripting::domain_script_port( world() )
        .register_camp_handle_identity( inserted.first->second );
        return;
    }
    if( inserted.first->second.platform_id() == camp.platform_id() ) {
        bind_added_camp( inserted.first->second );
        return;
    }
    std::string removal_error;
    if( !inserted.first->second.platform_can_remove( removal_error ) ) {
        return;
    }
    if( !inserted.first->second.platform_retire_tasks_for_camp() ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( world() )
    .retire_camp_handle_identity( inserted.first->second );
    inserted.first->second = camp;
    bind_added_camp( inserted.first->second );
    ccb::sim::scripting::domain_script_port( world() )
    .register_camp_handle_identity( inserted.first->second );
}

std::optional<basecamp *> overmap::find_camp( const point_abs_omt &p )
{
    const auto it = camps.find( p );
    if( it != camps.end() ) {
        return &( it->second );
    }
    return std::nullopt;
}

void overmap::remove_camp( const point_abs_omt &p )
{
    const auto it = camps.find( p );
    if( it != camps.end() ) {
        std::string removal_error;
        if( !it->second.platform_can_remove( removal_error ) ) {
            return;
        }
        if( !it->second.platform_retire_tasks_for_camp() ) {
            return;
        }
        ccb::sim::scripting::domain_script_port( world() )
        .retire_camp_handle_identity( it->second );
        camps.erase( it );
    }
}

void overmap::clear_camps()
{
    auto iter = camps.begin();
    while( iter != camps.end() ) {
        // A Platform recipe escrow is an owned Item value.  The camp removal
        // boundary refuses until an explicit holder has claimed/refunded it;
        // retain a refused entry instead of erasing its only durable owner.
        std::string removal_error;
        if( !iter->second.platform_can_remove( removal_error ) ) {
            ++iter;
            continue;
        }
        if( !iter->second.platform_retire_tasks_for_camp() ) {
            ++iter;
            continue;
        }
        iter->second.remove_camp( false );
        iter = camps.erase( iter );
    }
}

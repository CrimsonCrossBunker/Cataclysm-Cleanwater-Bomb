#include "domains/savegame/savegame_internal.h"

#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

#include "domains/character/bodypart.h"
#include "domains/character/effect.h"
#include "domains/character/morale.h"
#include "domains/character/pimpl.h"
#include "domains/combat/damage.h"
#include "domains/creatures/creature.h"
#include "domains/game/world_ops.h"
#include "domains/items/itype.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "sim/world/world_runtime.h"

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_cut( "cut" );

void Creature::store( JsonOut &jsout ) const
{
    jsout.member( "location", location );
    if( color_grading_override ) {
        jsout.member( "color_grading_mask", *color_grading_override );
    }

    jsout.member( "moves", moves );
    jsout.member( "pain", pain );

    // killer is not stored, it's temporary anyway, any creature that has a non-null
    // killer is dead (as per definition) and should not be stored.

    jsout.member( "effects", *effects );

    jsout.member( "damage_over_time_map", damage_over_time_map );
    jsout.member( "values", values );

    jsout.member( "blocks_left", num_blocks );
    jsout.member( "dodges_left", num_dodges );
    jsout.member( "num_blocks_bonus", num_blocks_bonus );
    jsout.member( "num_dodges_bonus", num_dodges_bonus );

    jsout.member( "armor_bonus", armor_bonus );

    jsout.member( "speed", speed_base );

    jsout.member( "speed_bonus", speed_bonus );
    jsout.member( "dodge_bonus", dodge_bonus );
    jsout.member( "block_bonus", block_bonus );
    jsout.member( "hit_bonus", hit_bonus );
    jsout.member( "bash_bonus", bash_bonus );
    jsout.member( "cut_bonus", cut_bonus );

    jsout.member( "bash_mult", bash_mult );
    jsout.member( "cut_mult", cut_mult );
    jsout.member( "melee_quiet", melee_quiet );

    jsout.member( "throw_resist", throw_resist );

    jsout.member( "archery_aim_counter", archery_aim_counter );

    jsout.member( "last_updated", last_updated );

    jsout.member( "body", body );
    jsout.member( "lifespan_end", lifespan_end );
    // fake is not stored, it's temporary anyway, only used to fire with a gun.
}

namespace
{
template<typename Callback>
void load_creature_effects_json( const JsonObject &jsin, effects_map &effects_ref,
                                 const Callback &on_int_change )
{
    // TEMPORARY until 0.F
    if( savegame_loading_version >= 31 ) {
        if( effects_map loaded_effects; jsin.read( "effects", loaded_effects ) ) {
            effects_ref = std::move( loaded_effects );
        }
        return;
    }
    if( !jsin.has_object( "effects" ) ) {
        return;
    }
    // Because JSON requires string keys we need to convert back to our bp keys
    std::unordered_map<std::string, std::unordered_map<std::string, effect>> tmp_map;
    jsin.read( "effects", tmp_map );
    int key_num = 0;
    for( const auto &maps : tmp_map ) {
        const efftype_id id( maps.first );
        if( !id.is_valid() ) {
            const effect_migration *migration = effect_migration::find_migration( id );
            if( !migration || migration->id_new ) {
                debugmsg( "Invalid effect: %s", id.c_str() );
            }
            continue;
        }
        for( const auto &i : maps.second ) {
            const effect &e = i.second;
            if( e.is_null() ) {
                continue;
            }
            if( !( std::istringstream( i.first ) >> key_num ) ) {
                key_num = 0;
            }
            const bodypart_str_id &bp = convert_bp( static_cast<body_part>( key_num ) );
            effects_ref[id][bp] = e;
            on_int_change( id, e.get_intensity(), bp );
        }
    }
}
} // namespace

void Creature::load( const JsonObject &jsin )
{
    jsin.allow_omitted_members();
    if( world() != nullptr && jsin.world() == nullptr ) {
        jsin.bind_world( world() );
    } else if( world() == nullptr && jsin.world() != nullptr ) {
        bind_world( jsin.world() );
    }
    jsin.read( "location", location );
    color_grading_override.reset();
    load_color_grading_mask( jsin, color_grading_override );
    jsin.read( "moves", moves );
    jsin.read( "pain", pain );

    killer = nullptr; // see Creature::load

    load_creature_effects_json( jsin, *effects,
    [this]( const efftype_id & id, int intensity, const bodypart_id & bp ) {
        on_effect_int_change( id, intensity, bp );
    } );

    migrate_effects();

    // u/npc variables
    jsin.read( "values", values );
    // potentially migrate some values
    if( world() != nullptr && world()->global_vars() != nullptr ) {
        for( std::pair<std::string, std::string> migration : world()->global_vars()->migrations ) {
            if( values.count( migration.first ) != 0 ) {
                auto extracted = values.extract( migration.first );
                extracted.key() = migration.second;
                values.insert( std::move( extracted ) );
            }
        }
    }

    ccb::domains::game::legacy_migrate_npctalk_var_prefix( values );
    bump_values_revision();

    jsin.read( "damage_over_time_map", damage_over_time_map );

    // FIXME? dodges_left and blocks_left (members of Character, not Creature!) are not stored or read
    jsin.read( "blocks_left", num_blocks );
    jsin.read( "dodges_left", num_dodges );
    jsin.read( "num_blocks_bonus", num_blocks_bonus );
    jsin.read( "num_dodges_bonus", num_dodges_bonus );

    if( jsin.has_object( "armor_bonus" ) ) {
        jsin.read( "armor_bonus", armor_bonus );
    } else {
        // Legacy load conversion, remove after 0.H releases
        float bash_bonus = 0;
        float cut_bonus = 0;
        float bullet_bonus = 0;
        jsin.read( "armor_bash_bonus", bash_bonus );
        jsin.read( "armor_cut_bonus", cut_bonus );
        jsin.read( "armor_bullet_bonus", bullet_bonus );
        armor_bonus.clear();
        armor_bonus.emplace( damage_bash, bash_bonus );
        armor_bonus.emplace( damage_cut, cut_bonus );
        armor_bonus.emplace( damage_bullet, bullet_bonus );
    }

    jsin.read( "speed", speed_base );

    jsin.read( "speed_bonus", speed_bonus );
    jsin.read( "dodge_bonus", dodge_bonus );
    jsin.read( "block_bonus", block_bonus );
    jsin.read( "hit_bonus", hit_bonus );
    jsin.read( "bash_bonus", bash_bonus );
    jsin.read( "cut_bonus", cut_bonus );

    jsin.read( "bash_mult", bash_mult );
    jsin.read( "cut_mult", cut_mult );
    jsin.read( "melee_quiet", melee_quiet );

    jsin.read( "throw_resist", throw_resist );

    jsin.read( "archery_aim_counter", archery_aim_counter );

    if( !jsin.read( "last_updated", last_updated ) ) {
        last_updated = calendar::now( world() );
    }

    jsin.read( "underwater", underwater );

    jsin.read( "body", body );
    normalize_onfire_effects();

    fake = false; // see Creature::load
    jsin.read( "lifespan_end", lifespan_end );
    on_stat_change( "pain", pain );
}

void player_morale::morale_point::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "type", type );
    itype_id tmpitype;
    if( jo.read( "item_type", tmpitype ) && item::type_is_defined( tmpitype ) ) {
        item_type = item::find_type( tmpitype );
    }
    jo.read( "bonus", bonus );
    jo.read( "duration", duration );
    jo.read( "decay_start", decay_start );
    jo.read( "age", age );
}

void player_morale::morale_point::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "type", type );
    if( item_type != nullptr ) {
        // TODO: refactor player_morale to not require this hack
        json.member( "item_type", item_type->get_id() );
    }
    json.member( "bonus", bonus );
    json.member( "duration", duration );
    json.member( "decay_start", decay_start );
    json.member( "age", age );
    json.end_object();
}

void player_morale::store( JsonOut &jsout ) const
{
    jsout.member( "morale", points );
}

void player_morale::load( const JsonObject &jsin )
{
    jsin.allow_omitted_members();
    jsin.read( "morale", points );
    invalidate();
}

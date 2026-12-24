#include "domains/movement/grappling.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "mon_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/game/world_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

#include "domains/systems/options.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_dripping_mechanical_fluid( "dripping_mechanical_fluid" );
static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_nemesis_buff( "nemesis_buff" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_photophobia( "photophobia" );
static const efftype_id effect_run( "run" );
static const efftype_id effect_spooked( "spooked" );
static const efftype_id effect_spooked_recent( "spooked_recent" );
static const efftype_id effect_tied( "tied" );
static const efftype_id effect_webbed( "webbed" );
static const efftype_id effect_worked_on( "worked_on" );
static const efftype_id effect_weather_cold( "weather_cold" );
static const efftype_id effect_weather_torpor( "weather_torpor" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_GRAB( "GRAB" );
static const flag_id json_flag_GRAB_FILTER( "GRAB_FILTER" );
static const itype_id itype_beartrap( "beartrap" );
static const itype_id itype_rope_6( "rope_6" );
static const itype_id itype_snare_trigger( "snare_trigger" );
static const json_character_flag json_flag_BLIND( "BLIND" );
static const material_id material_bone( "bone" );
static const material_id material_flesh( "flesh" );
static const material_id material_hflesh( "hflesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_veggy( "veggy" );
static const species_id species_FISH( "FISH" );
static const species_id species_FUNGUS( "FUNGUS" );
static const species_id species_MOLLUSK( "MOLLUSK" );
static const species_id species_ROBOT( "ROBOT" );
static const species_id species_ZOMBIE( "ZOMBIE" );

bool monster::movement_impaired()
{
    return effect_cache[MOVEMENT_IMPAIRED];
}

static void monster_try_escape_tied( monster &mon, map &here, const bool u_see_me )
{
    if( mon.friendly == -1 ) {
        return;
    }
    const bool immediate_break = mon.type->in_species( species_FISH ) ||
                                 mon.type->in_species( species_MOLLUSK ) ||
                                 mon.type->in_species( species_ROBOT ) ||
                                 mon.type->bodytype == "snake" || mon.type->bodytype == "blob";
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    const options_manager *const opts = rt != nullptr ? rt->options() : nullptr;
    if( !immediate_break &&
        ccb::sim::random::range( here.world(),  0,
                                 900 ) > mon.type->melee_dice * mon.type->melee_sides * 1.5 ) {
        if( u_see_me &&
            options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
            ccb::sim::messages::push( here.world(),  _( "The %s struggles to break free of its bonds." ),
                                      mon.name() );
        }
    } else if( immediate_break ) {
        mon.remove_effect( effect_tied );
        if( mon.tied_item ) {
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s easily slips out of its bonds." ), mon.name() );
            }
            here.add_item_or_charges( mon.pos_bub(), *mon.tied_item );
            mon.tied_item.reset();
        }
    } else {
        if( mon.tied_item ) {
            const bool broken = ccb::sim::random::range( here.world(),
                                mon.type->melee_dice * mon.type->melee_sides,
                                std::min( 10000, mon.type->melee_dice * mon.type->melee_sides * 250 ) ) > 800;
            if( !broken ) {
                here.add_item_or_charges( mon.pos_bub(), *mon.tied_item );
            }
            mon.tied_item.reset();
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),
                                          broken ? _( "The %s snaps the bindings holding it down." ) :
                                          _( "The %s breaks free of the bindings holding it down." ), mon.name() );
            }
        }
        mon.remove_effect( effect_tied );
    }
}

static bool monster_try_escape_grabs( monster &mon, map &here, const bool u_see_me )
{
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const options_manager *const opts = rt->options();
    creature_tracker &creatures = *rt->creatures();
    const tripoint_range<tripoint_bub_ms> &surrounding = here.points_in_radius( mon.pos_bub(), 1, 0 );
    if( !ccb::domains::grappling::escape( mon ) ) {
        return false;
    }
    for( const effect &grab : mon.get_effects_with_flag( json_flag_GRAB ) ) {
        if( grab.get_id() == efftype_id( "grappled" ) ) {
            continue;
        }
        monster *grabber = nullptr;
        for( const tripoint_bub_ms loc : surrounding ) {
            if( loc == mon.pos_bub() ) {
                continue;
            }
            monster *other = creatures.creature_at<monster>( loc );
            if( other && other->has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
                add_msg_debug( debugmode::DF_MATTACK, "Grabber %s found", other->name() );
                grabber = other;
                break;
            }
        }
        if( grabber == nullptr ) {
            mon.remove_effect( grab.get_id() );
            add_msg_debug( debugmode::DF_MATTACK, "Orphan grab found and removed" );
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s is no longer grabbed!" ), mon.name() );
            }
            continue;
        }
        const int mon_power = mon.type->melee_skill + mon.type->melee_damage.total_damage();
        const int grab_str = mon.get_effect_int( grab.get_id() );
        add_msg_debug( debugmode::DF_MONSTER, "%s attempting to break grab %s, success %d in intensity %d",
                       mon.get_name(), grab.get_id().c_str(), mon_power, grab_str );
        if( !ccb::sim::random::ratio( here.world(),  mon_power, grab_str ) ) {
            return false;
        }
        if( u_see_me &&
            options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
            ccb::sim::messages::push( here.world(),  _( "The %s breaks free from the %s's grab!" ), mon.name(),
                                      grabber->name() );
        }
        mon.remove_effect( grab.get_id() );
    }
    return true;
}

bool monster::move_effects( bool )
{
    if( martial_grapple_blocks_movement( *this ) ) {
        return false;
    }
    if( !effect_cache[MOVEMENT_IMPAIRED] ) {
        return true;
    }
    if( has_effect_with_flag( json_flag_CANNOT_MOVE ) ) {
        return false;
    }

    map &here = target_map( *this );
    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : here.world();
    cata_assert( rt != nullptr && rt->player_view() != nullptr );
    const viewer &player_view = *rt->player_view();
    const options_manager *const opts = rt->options();
    const bool u_see_me = player_view.sees( here, *this );
    if( has_effect( effect_tied ) ) {
        monster_try_escape_tied( *this, here, u_see_me );
        return false;
    }
    const int melee_power = type->melee_dice * type->melee_sides;
    if( has_effect( effect_downed ) ) {
        if( ccb::sim::random::range( here.world(),  0, 40 ) > melee_power * 1.5 ) {
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s struggles to stand." ), name() );
            }
        } else {
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s climbs to its feet!" ), name() );
            }
            remove_effect( effect_downed );
        }
        return false;
    }
    if( has_effect( effect_webbed ) ) {
        if( ccb::sim::random::ratio( here.world(),  melee_power, 6 * get_effect_int( effect_webbed ) ) ) {
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s breaks free of the webs!" ), name() );
            }
            remove_effect( effect_webbed );
        }
        return false;
    }
    if( has_effect( effect_lightsnare ) ) {
        if( ccb::sim::random::ratio( here.world(),  melee_power, 12 ) ) {
            remove_effect( effect_lightsnare );
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s escapes the light snare!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_heavysnare ) ) {
        if( melee_power >= 7 && ccb::sim::random::ratio( here.world(),  melee_power, 32 ) ) {
            remove_effect( effect_heavysnare );
            here.spawn_item( pos_bub(), itype_rope_6 );
            here.spawn_item( pos_bub(), itype_snare_trigger );
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s escapes the heavy snare!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_beartrap ) ) {
        if( melee_power >= 18 && ccb::sim::random::ratio( here.world(),  melee_power, 200 ) ) {
            remove_effect( effect_beartrap );
            here.spawn_item( pos_bub(), itype_beartrap );
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s escapes the bear trap!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_crushed ) ) {
        if( ccb::sim::random::ratio( here.world(),  melee_power, 100 ) ) {
            remove_effect( effect_crushed );
            if( u_see_me &&
                options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                ccb::sim::messages::push( here.world(),  _( "The %s frees itself from the rubble!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_worked_on ) ) {
        return false;
    }
    if( has_effect( effect_in_pit ) ) {
        if( ccb::sim::random::range( here.world(),  0, 40 ) > melee_power ) {
            return false;
        }
        if( u_see_me &&
            options_manager::get_option<bool>( opts, "LOG_MONSTER_MOVE_EFFECTS" ) ) {
            ccb::sim::messages::push( here.world(),  _( "The %s escapes the pit!" ), name() );
        }
        remove_effect( effect_in_pit );
    }
    if( has_effect_with_flag( json_flag_GRAB ) ) {
        return monster_try_escape_grabs( *this, here, u_see_me );
    }
    return true;
}

std::string ccb::domains::creatures::get_effect_status( const monster &mon )
{
    std::vector<std::string> effect_status;
    for( auto &elem : mon.get_effects_map() ) {
        for( auto &_it : elem.second ) {
            if( elem.first->is_show_in_info() ) {
                effect_status.push_back( _it.second.disp_name() );
            }
        }
    }

    return enumerate_as_string( effect_status );
}

namespace
{
void handle_monster_cold_cough( const monster &self, map *const here,
                                ccb::sim::WorldRuntime *const effect_rt, const bool is_flu )
{
    if( effect_rt != nullptr && here != nullptr &&
        calendar::once_every( effect_rt,
                              time_duration::from_seconds( ccb::sim::random::range( effect_rt, 30, 300 ) ) ) &&
        ccb::sim::random::chance( effect_rt, 2 ) ) {
        sounds::sound( effect_rt, self.pos_bub( *here ), 4, sounds::sound_t::speech,
                       _( "a hacking cough." ),
                       false, "misc", "cough" );
    }
    if( effect_rt != nullptr && here != nullptr && effect_rt->primary_character() != nullptr ) {
        Character &you = effect_rt->player(); // No NPCs for now.
        if( rl_dist( self.pos_bub( *here ), you.pos_bub( *here ) ) <= 1 ) {
            ccb::domains::character::get_sick( you, is_flu );
        }
    }
}

void dispatch_monster_effect_lua_hooks( const monster &self, const effect &it,
                                        ccb::sim::WorldRuntime *const effect_rt )
{
    if( effect_rt == nullptr ) {
        return;
    }
    const std::string body_part =
        it.get_bp() == bodypart_str_id::NULL_ID() ? std::string() : it.get_bp().id().str();
    const ccb::sim::scripting::DomainCallbackArgs payload = {
        { "monster", static_cast<const Creature *>( &self ) },
        { "effect", ccb::sim::scripting::DomainCallbackId { "effect", it.get_id().str() } },
        { "body_part", ccb::sim::scripting::DomainCallbackId { "body_part", body_part } },
        { "intensity", std::int64_t { it.get_intensity() } }
    };
    if( it.has_flag( flag_EFFECT_LUA_ON_ADDED ) &&
        ccb::sim::scripting::domain_script_port( effect_rt ).has_native_hook( "on_mon_effect_added" ) ) {
        ccb::sim::scripting::domain_script_port( effect_rt ).dispatch_native_hook(
            "on_mon_effect_added", payload );
    }
    if( it.has_flag( flag_EFFECT_LUA_ON_TICK ) &&
        ccb::sim::scripting::domain_script_port( effect_rt ).has_native_hook( "on_mon_effect" ) ) {
        ccb::sim::scripting::domain_script_port( effect_rt ).dispatch_native_hook(
            "on_mon_effect", payload );
    }
}
} // namespace

void monster::process_one_effect( effect &it, bool is_new )
{
    ccb::sim::WorldRuntime *const effect_rt = world();
    map *const here = ( effect_rt != nullptr && effect_rt->active_map_context() != nullptr ) ?
                      &effect_rt->current_map() : nullptr;

    const bool reduced = resists_effect( it );
    const auto get_effect = [&it, is_new]( const std::string & arg, bool is_reduced ) {
        return is_new ? it.get_amount( arg, is_reduced ) : it.get_mod( arg, is_reduced );
    };

    mod_speed_bonus( get_effect( "SPEED", reduced ) );
    mod_dodge_bonus( get_effect( "DODGE", reduced ) );
    mod_hit_bonus( get_effect( "HIT", reduced ) );
    mod_bash_bonus( get_effect( "BASH", reduced ) );
    mod_cut_bonus( get_effect( "CUT", reduced ) );
    mod_size_bonus( get_effect( "SIZE", reduced ) );

    const int val = get_effect( "HURT", reduced );
    if( val > 0 && ( is_new || it.activated( calendar::now( effect_rt ), "HURT", val, reduced, 1 ) ) ) {
        apply_damage( it.get_source().resolve_creature( effect_rt ), bodypart_id( "torso" ), val );
    }

    const efftype_id &id = it.get_id();
    if( it.impairs_movement() ) {
        effect_cache[MOVEMENT_IMPAIRED] = true;
    } else if( id == effect_onfire ) {
        int dam = made_of( material_veggy ) ? ccb::sim::random::range( effect_rt, 10, 20 ) :
                  ( made_of( material_flesh ) || made_of( material_iflesh ) ) ?
                  ccb::sim::random::range( effect_rt, 5, 10 ) : 0;
        dam -= get_armor_type( damage_heat, bodypart_id( "torso" ) );
        if( dam > 0 ) {
            apply_damage( it.get_source().resolve_creature( effect_rt ), bodypart_id( "torso" ), dam );
        } else {
            it.set_duration( 0_turns );
        }
    } else if( id == effect_run ) {
        effect_cache[FLEEING] = true;
    } else if( id == effect_no_sight || id == effect_blind ||
               has_effect_with_flag( json_flag_BLIND ) ) {
        effect_cache[VISION_IMPAIRED] = true;
    } else if( ( id == effect_bleed || id == effect_dripping_mechanical_fluid ) &&
               ccb::sim::random::ratio( effect_rt, it.get_intensity(), it.get_max_intensity() ) ) {
        if( here != nullptr ) {
            bleed( *here );
        }
        if( id == effect_bleed ) {
            apply_damage( it.get_source().resolve_creature( effect_rt ), bodypart_id( "torso" ), 1 );
        }
    } else if( id == effect_fake_common_cold || id == effect_fake_flu ) {
        handle_monster_cold_cough( *this, here, effect_rt, id == effect_fake_flu );
    }

    enchantment_cache->clear();
    for( const auto &elem : *effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this ) && ench.is_monster_relevant() ) {
                enchantment_cache->force_add( ench, *this );
            }
        }
    }
    set_speed_bonus( calculate_by_enchantment( get_speed_base(), enchant_vals::mod::SPEED,
                     true ) - get_speed_base() );

    if( is_new ) {
        dispatch_monster_effect_lua_hooks( *this, it, effect_rt );
    }
}

static void monster_apply_regeneration( monster &mon, map &here )
{
    int regeneration_amount = mon.type->regenerates;
    for( const auto &regeneration_modifier : mon.type->regeneration_modifiers ) {
        if( mon.has_effect( regeneration_modifier.first ) ) {
            regeneration_amount += regeneration_modifier.second;
        }
    }
    regeneration_amount = std::max( 0, static_cast<int>( mon.calculate_by_enchantment(
                                        regeneration_amount, enchant_vals::mod::REGEN_HP, true ) ) );
    const int healed_amount = mon.heal( regeneration_amount );
    if( healed_amount > 0 && ccb::sim::random::chance( here.world(),  2 ) ) {
        std::string healing_format_string;
        if( healed_amount >= 50 ) {
            healing_format_string = _( "The %s is visibly regenerating!" );
        } else if( healed_amount >= 10 ) {
            healing_format_string = _( "The %s seems a little healthier." );
        } else {
            healing_format_string = _( "The %s is healing slowly." );
        }
        add_msg_if_player_sees( mon, m_warning, healing_format_string, mon.name() );
    }

    ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    cata_assert( rt != nullptr );
    if( mon.type->regenerates_in_dark && !ccb::domains::game::is_in_sunlight( *rt, mon.pos_bub() ) ) {
        const float light = here.ambient_light_at( mon.pos_bub() );
        const float dHP = 50.0 * std::exp( -light * light / 10000 );
        if( mon.heal( static_cast<int>( dHP ) ) > 0 && ccb::sim::random::chance( here.world(),  2 ) ) {
            add_msg_if_player_sees( mon, m_warning, _( "The %s uses the darkness to regenerate." ),
                                    mon.name() );
        }
    }
}

static void monster_apply_morale_and_cornered( monster &mon, map &here,
        Character &player_character, const int cur_hp )
{
    if( mon.type->regen_morale && cur_hp >= mon.type->hp ) {
        if( mon.is_fleeing( player_character ) ) {
            mon.morale = mon.type->morale;
            mon.anger = mon.type->agro;
        }
        if( mon.morale < mon.type->morale ) {
            mon.morale += 1;
        }
        if( mon.anger < mon.type->agro ) {
            mon.anger += 1;
        }
        if( mon.morale < 0 && mon.morale < mon.type->morale ) {
            mon.morale = std::min( mon.morale + 5, mon.type->morale );
        }
        if( mon.anger < 0 && mon.anger < mon.type->agro ) {
            mon.anger = std::min( mon.anger + 5, mon.type->agro );
        }
    }

    if( mon.has_flag( mon_flag_UNBREAKABLE_MORALE ) ) {
        mon.morale += 100;
    }

    if( !mon.has_flag( mon_flag_CORNERED_FIGHTER ) ) {
        return;
    }
    const auto apply_cornered = [&]() {
        if( !mon.has_effect( effect_spooked_recent ) ) {
            mon.add_effect( effect_spooked, 3_turns, false );
            mon.add_effect( effect_spooked_recent, 9_turns, false );
        } else if( mon.morale < mon.type->morale ) {
            mon.morale = mon.type->morale;
            mon.anger = mon.type->agro;
        }
    };
    const ccb::sim::WorldRuntime *const rt = mon.world() != nullptr ? mon.world() : here.world();
    if( rt == nullptr || rt->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : here.points_in_radius( mon.pos_bub( here ), 2 ) ) {
        const monster *const other = creatures.creature_at<monster>( p );
        const Character *const guy = creatures.creature_at<Character>( p );
        if( other && other != &mon && other->faction->attitude( mon.faction ) != MFA_FRIENDLY &&
            !mon.has_effect( effect_spooked ) && mon.morale <= 0 ) {
            apply_cornered();
        }
        if( guy ) {
            const monster_attitude att = mon.attitude( guy );
            if( mon.friendly == 0 && ( att == MATT_FOLLOW || att == MATT_FLEE ) &&
                !mon.has_effect( effect_spooked ) ) {
                apply_cornered();
            }
        }
    }
}

bool monster::process_effects()
{
    ccb::sim::WorldRuntime *const rt = world();
    map *const here = ( rt != nullptr && rt->active_map_context() != nullptr ) ?
                      &rt->current_map() : nullptr;
    if( get_effect_int( effect_weather_cold ) == 1 ) {
        mod_speed_bonus( -get_speed_base() / 4 );
    }
    if( get_effect_int( effect_weather_torpor ) == 1 ) {
        mod_speed_bonus( -get_speed_base() / 2 );
    }
    if( here != nullptr && rt != nullptr && rt->weather() != nullptr &&
        here->is_outside( pos_bub( *here ) ) && !is_likely_underwater( *here ) &&
        ( in_species( species_ZOMBIE ) || has_flag( mon_flag_ANIMAL ) ) ) {
        const weather_manager &weather = *rt->weather();
        int penalty = static_cast<int>( weather.weather_id->precip ) * 2 +
                      std::clamp( ( weather.windspeed - 20 ) / 3, 0, 12 );
        if( is_warm() && !in_species( species_ZOMBIE ) ) {
            penalty /= 2;
        }
        mod_speed_bonus( -get_speed_base() * penalty / 100 );
    }

    struct lua_effect_tick {
        std::string effect;
        std::string body_part;
        int intensity;
    };
    const bool has_lua_effect_hook =
        rt != nullptr && ccb::sim::scripting::domain_script_port( rt ).has_native_hook( "on_mon_effect" );
    std::vector<lua_effect_tick> lua_effect_ticks;
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            process_one_effect( _effect_it.second, false );
            if( has_lua_effect_hook && _effect_it.second.has_flag( flag_EFFECT_LUA_ON_TICK ) ) {
                const bodypart_id body_part = _effect_it.second.get_bp();
                lua_effect_ticks.push_back( {
                    _effect_it.second.get_id().str(),
                    body_part == bodypart_str_id::NULL_ID() ? std::string() : body_part.id().str(),
                    _effect_it.second.get_intensity()
                } );
            }
        }
    }
    if( rt != nullptr ) {
        for( const lua_effect_tick &tick : lua_effect_ticks ) {
            ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
            "on_mon_effect", {
                { "monster", static_cast<const Creature *>( this ) },
                { "effect", ccb::sim::scripting::DomainCallbackId{ "effect", tick.effect } },
                { "body_part", ccb::sim::scripting::DomainCallbackId{ "body_part", tick.body_part } },
                { "intensity", std::int64_t{ tick.intensity } }
            } );
        }
    }

    const int min_speed_bonus = -0.75 * get_speed_base();
    if( get_speed_bonus() < min_speed_bonus ) {
        set_speed_bonus( min_speed_bonus );
    }

    if( here != nullptr ) {
        monster_apply_regeneration( *this, *here );
        if( rt != nullptr && rt->primary_character() != nullptr ) {
            monster_apply_morale_and_cornered( *this, *here, rt->player(), hp );
        }
    }

    if( is_nemesis() ) {
        add_effect( effect_nemesis_buff, 1000_turns, true );
    }
    if( here != nullptr && has_flag( mon_flag_PHOTOPHOBIC ) &&
        here->ambient_light_at( pos_bub( *here ) ) >= 30.0f ) {
        add_msg_if_player_sees( *this, m_good, _( "The shadow withers in the light!" ), name() );
        add_effect( effect_photophobia, 5_turns, true );
    }
    if( rt != nullptr && here != nullptr && has_flag( mon_flag_SUNDEATH ) &&
        ccb::domains::game::is_in_sunlight( *rt, pos_bub( *here ) ) ) {
        add_msg_if_player_sees( *this, m_good, _( "The %s burns horribly in the sunlight!" ), name() );
        apply_damage( nullptr, bodypart_id( "torso" ), 100 );
        if( hp < 0 ) {
            hp = 0;
        }
    }
    if( here != nullptr && !will_be_cramped_in_vehicle_tile( *here, pos_abs() ) ) {
        remove_effect( effect_cramped_space );
    }

    return Creature::process_effects();
}

bool ccb::domains::creatures::make_fungus( monster &mon )
{
    if( mon.is_hallucination() ) {
        return true;
    }
    if( mon.type->in_species( species_FUNGUS ) ) { // No friendly-fungalizing ;-)
        return true;
    }
    if( !mon.made_of( material_flesh ) && !mon.made_of( material_hflesh ) &&
        !mon.made_of( material_veggy ) && !mon.made_of( material_iflesh ) &&
        !mon.made_of( material_bone ) ) {
        // No fungalizing robots or weird stuff (mi-gos are technically fungi, blobs are goo)
        return true;
    }
    if( mon.type->has_flag( mon_flag_NO_FUNG_DMG ) ) {
        return true; // Return true when monster is immune to fungal damage.
    }
    if( mon.type->fungalize_into.is_empty() ) {
        return false;
    }

    const std::string old_name = mon.name();
    mon.poly( mon.type->fungalize_into );

    add_msg_if_player_sees( mon.world(), mon.pos_bub(), m_info,
                            _( "The spores transform %1$s into a %2$s!" ), old_name, mon.name() );

    return true;
}

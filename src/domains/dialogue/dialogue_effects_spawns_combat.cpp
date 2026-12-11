#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "dialogue_internal.h"
#include "domains/game/world_ops.h"
#include "domains/systems/calendar.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"

namespace
{
map &target_map( const dialogue &d, bool is_npc )
{
    talker *actor = d.has_actor( is_npc ) ? d.actor( is_npc ) : nullptr;
    const Creature *actor_creature = actor ? actor->get_creature() : nullptr;
    ccb::sim::WorldRuntime *const rt =
        ( actor_creature != nullptr && actor_creature->world() != nullptr )
        ? actor_creature->world()
        : d.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    return rt->current_map();
}
} // namespace

static const trait_id trait_HALLUCINATION( "HALLUCINATION" );

namespace ccb::internal::dialogue_split::talk_effect_fun
{

talk_effect_fun_t::func f_level_spell_class( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    str_or_var spell_class = get_str_or_var( jo.get_member( member ), member, true );
    dbl_or_var levels = get_dbl_or_var( jo, "levels", false, 1 );
    const bool random = jo.get_bool( "random", false );
    return [spell_class, levels, random, is_npc]( dialogue const & d ) {
        std::vector < spell_id > known_spells = d.actor( is_npc )->get_character()->progression().magic->spells();
        std::vector < spell_id > valid_spells ;
        if( spell_class.evaluate( d ) == "all" ) {
            valid_spells = known_spells;
        } else {
            for( const spell_id &sp : known_spells ) {
                if( sp->spell_class == trait_id( spell_class.evaluate( d ) ) ) {
                    valid_spells.push_back( sp );
                }
            }
        }
        if( !valid_spells.empty() ) {
            if( random ) {
                std::shuffle( valid_spells.begin(), valid_spells.end(), ccb::sim::random::engine( d.world() ) );
                const spell_id improve = valid_spells.front();
                const int current_level = d.actor( is_npc )->get_spell_level( improve );
                d.actor( is_npc )->set_spell_level( improve, current_level + levels.evaluate( d ) );
            } else {
                for( const spell_id &improve : valid_spells ) {
                    const int current_level = d.actor( is_npc )->get_spell_level( improve );
                    d.actor( is_npc )->set_spell_level( improve, current_level + levels.evaluate( d ) );
                }
            }
        }
    };
}

talk_effect_fun_t::func f_learn_recipe( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    str_or_var learned_recipe_id = get_str_or_var( jo.get_member( member ), member, true );
    return [learned_recipe_id, is_npc]( dialogue const & d ) {
        const recipe_id &r = recipe_id( learned_recipe_id.evaluate( d ) );
        d.actor( is_npc )->learn_recipe( r );
    };
}

talk_effect_fun_t::func f_forget_recipe( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc )
{
    const bool use_subcategory = jo.has_member( "subcategory" );
    const bool forgotten_recipe_is_category = jo.get_bool( "category", false ) || use_subcategory;
    str_or_var forgotten_recipe = get_str_or_var( jo.get_member( member ), member, true );
    std::optional < str_or_var > forgotten_recipe_subcategory = std::nullopt;
    if( use_subcategory ) {
        mandatory( jo, false, "subcategory", forgotten_recipe_subcategory );
    }

    return [forgotten_recipe, forgotten_recipe_is_category, forgotten_recipe_subcategory,
    is_npc]( dialogue const & d ) {
        if( forgotten_recipe_is_category ) {
            Character *const ch = d.actor( is_npc )->get_character();
            const recipe_subset &known_recipes = ch->get_learned_recipes();
            const crafting_category_id category_to_use( forgotten_recipe.evaluate( d ) );
            const std::string subcategory_to_forget = !forgotten_recipe_subcategory ? "" :
                forgotten_recipe_subcategory.value().evaluate( d );
            const std::vector < const recipe * > recipes_to_forget =
                recipes_from_cat( known_recipes, category_to_use, subcategory_to_forget,
                                  ch->world() ).first;
            for( const recipe *recipe_to_forget : recipes_to_forget ) {
                d.actor( is_npc )->forget_recipe( recipe_to_forget->ident() );
            }
        } else {
            const recipe_id &r = recipe_id( forgotten_recipe.evaluate( d ) );
            d.actor( is_npc )->forget_recipe( r );
        }
    };
}

talk_effect_fun_t::func f_cast_spell( const JsonObject &jo, std::string_view member,
                                      std::string_view src, bool is_npc )
{
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    bool targeted = jo.get_bool( "targeted", false );

    std::optional < var_info > loc_var;
    optional( jo, false, "loc", loc_var );
    JsonObject spell_jo = jo.get_object( member );
    str_or_var id = get_str_or_var( spell_jo.get_member( "id" ), "id" );
    bool hit_self = spell_jo.get_bool( "hit_self", false );

    int trigger_once_in = spell_jo.get_int( "once_in", 1 );
    translation_or_var trigger_message;
    optional( spell_jo, false, "message", trigger_message );
    translation_or_var npc_trigger_message;
    optional( spell_jo, false, "npc_message", npc_trigger_message );

    dbl_or_var dov_max_level = get_dbl_or_var( spell_jo, "max_level", false, -1 );
    dbl_or_var level = get_dbl_or_var( spell_jo, "min_level", false );
    if( spell_jo.has_string( "level" ) ) {
        debugmsg( "level member for fake_spell was renamed to min_level.  id: %s",
                  id.evaluate( {} ) );
    }

    return [is_npc, id, hit_self, dov_max_level, trigger_once_in, level, trigger_message,
            npc_trigger_message, targeted, loc_var, true_eocs,
    false_eocs]( dialogue & d ) {
        std::optional < int > max_level;
        int max_level_int = dov_max_level.evaluate( d );
        if( max_level_int == -1 ) {
            max_level = std::nullopt;
        } else {
            max_level = max_level_int;
        }
        fake_spell fake( spell_id( id.evaluate( d ) ), hit_self, max_level );
        fake.trigger_once_in = trigger_once_in;
        fake.level = level.evaluate( d );
        fake.trigger_message = trigger_message.evaluate( d );
        fake.npc_trigger_message = npc_trigger_message.evaluate( d );
        Creature *caster = d.actor( is_npc )->get_creature();
        if( !caster ) {
            debugmsg( "No valid caster for spell.  %s", d.get_callstack() );
            run_eoc_vector( false_eocs, d );
            return;
        } else {
            if( !fake.is_valid() ) {
                debugmsg( "%s is not a valid spell.  %s", fake.id.c_str(), d.get_callstack() );
                run_eoc_vector( false_eocs, d );
                return;
            }
            spell sp = fake.get_spell( *caster, 0 );
            if( targeted ) {
                if( std::optional < tripoint_bub_ms > target = sp.select_target( caster ) ) {
                    sp.cast_all_effects( *caster, *target );
                    caster->add_msg_player_or_npc( fake.trigger_message, fake.npc_trigger_message );
                }
            } else {
                const tripoint_bub_ms target_pos = loc_var
                                                   ? target_map( d, is_npc ).get_bub( read_var_value( *loc_var, d ).tripoint() )
                                                   : caster->pos_bub();
                sp.cast_all_effects( *caster, target_pos );
                caster->add_msg_player_or_npc( fake.trigger_message, fake.npc_trigger_message );
            }
        }
        run_eoc_vector( true_eocs, d );
    };
}

talk_effect_fun_t::func f_attack( const JsonObject &jo, std::string_view member,
                                  std::string_view, bool is_npc )
{
    str_or_var force_technique = get_str_or_var( jo.get_member( member ), member, true );
    bool allow_special = jo.get_bool( "allow_special", true );
    bool allow_unarmed = jo.get_bool( "allow_unarmed", true );
    dbl_or_var forced_movecost = get_dbl_or_var( jo, "forced_movecost", false, -1.0 );

    return [is_npc, allow_special, force_technique, allow_unarmed,
    forced_movecost]( dialogue & d ) {
        // if beta is attacking then target is the alpha
        talker *target = d.actor( !is_npc );
        talker *attacker = d.actor( is_npc );
        Creature *c = target->get_creature();

        if( c ) {
            matec_id m( force_technique.evaluate( d ) );
            attacker->attack_target( *c, allow_special, m, allow_unarmed, forced_movecost.evaluate( d ) );
        }
    };
}


talk_effect_fun_t::func f_ranged_attack( bool is_npc )
{

    return [is_npc]( dialogue & d ) {
        // if beta is attacking then target is the alpha
        talker *target = d.actor( !is_npc );
        Character *attacker = d.actor( is_npc )->get_character();
        Creature *c = target->get_creature();

        if( c ) {
            tripoint_bub_ms target_pos = c->pos_bub();
            item_location wielded = attacker->get_wielded_item();
            if( wielded && wielded->is_gun() ) {
                const gun_mode mode = ccb::domains::items::gun_current_mode( *( wielded ) );
                const int available = mode.shots_available( calendar::now( attacker->world() != nullptr ?
                                      attacker->world() : d.world() ) );
                if( available > 0 &&
                    ccb::domains::items::ammo_sufficient( *( wielded ),  attacker, available * 2 ) ) {
                    attacker->fire_gun( target_map( d, is_npc ), target_pos, mode );
                }
            }
        }
    };
}

talk_effect_fun_t::func f_die( bool is_npc )
{
    return [is_npc]( dialogue const & d ) {
        map &here = target_map( d, is_npc );
        d.actor( is_npc )->die( &here );
    };
}

talk_effect_fun_t::func f_die_advanced( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc )
{
    JsonObject job = jo.get_object( member );
    std::optional < bool > remove_corpse;
    std::optional < bool > supress_message;

    if( job.has_bool( "remove_corpse" ) ) {
        remove_corpse = job.get_bool( "remove_corpse" );
    }
    if( job.has_bool( "supress_message" ) ) {
        supress_message = job.get_bool( "supress_message" );
    }

    return [remove_corpse, supress_message, is_npc]( dialogue const & d ) {
        map &here = target_map( d, is_npc );

        if( d.actor( is_npc )->get_monster() ) {
            monster &mon = *d.actor( is_npc )->get_monster();
            mon.death_drops = remove_corpse.has_value() ? !remove_corpse.value() : mon.death_drops;
            mon.quiet_death = supress_message.has_value() ? supress_message.value() : mon.quiet_death;
        } else if( d.actor( is_npc )->get_npc() ) {
            npc &guy_npc = *d.actor( is_npc )->get_npc();
            guy_npc.spawn_corpse = remove_corpse.has_value() ? !remove_corpse.value() : guy_npc.spawn_corpse;
            guy_npc.quiet_death = supress_message.has_value() ? supress_message.value() : guy_npc.quiet_death;
        }

        d.actor( is_npc )->die( &here );
    };
}

talk_effect_fun_t::func f_knockback( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc )
{
    dbl_or_var force = get_dbl_or_var( jo, member, false, 0 );
    dbl_or_var stun = get_dbl_or_var( jo, "stun", false, 0 );
    dbl_or_var dam_mult = get_dbl_or_var( jo, "dam_mult", false, 0 );

    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );
    std::optional < var_info > direction_var;
    optional( jo, false, "direction_var", direction_var );

    return [force, stun, dam_mult, target_var, direction_var, is_npc]( dialogue & d ) {
        map &here = target_map( d, is_npc );
        tripoint_bub_ms target_pos;
        if( target_var.has_value() ) {
            tripoint_abs_ms abs_ms = read_var_value( *target_var, d ).tripoint();
            target_pos = here.get_bub( abs_ms );
        } else {
            target_pos = d.actor( is_npc )->pos_bub( here );
        }

        tripoint_bub_ms direction_pos;
        if( direction_var.has_value() ) {
            tripoint_abs_ms abs_ms = read_var_value( *direction_var, d ).tripoint();
            direction_pos = here.get_bub( abs_ms );
        } else {
            direction_pos = d.actor( is_npc )->pos_bub( here );
        }

        // if we pass target_pos == direction_pos to knockback()->continue_line() the game gonna crash
        if( direction_pos == target_pos ) {
            point d2( ccb::sim::random::range( d.world(),  -1, 1 ), ccb::sim::random::range( d.world(),  -1,
                      1 ) );

            while( d2 == point::zero ) {
                d2 = point( ccb::sim::random::range( d.world(),  -1, 1 ), ccb::sim::random::range( d.world(),  -1,
                            1 ) );
            }

            direction_pos += d2;
        }

        ccb::sim::WorldRuntime *const rt = d.world();
        cata_assert( rt != nullptr );
        ccb::domains::game::knockback(
            *rt, direction_pos, target_pos, force.evaluate( d ), stun.evaluate( d ),
            dam_mult.evaluate( d ) );
    };
}

talk_effect_fun_t::func f_deal_damage( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc )
{
    str_or_var dmg_type = get_str_or_var( jo.get_member( member ), member );
    dbl_or_var dmg_amount = get_dbl_or_var( jo, "amount", false, 0 );
    dbl_or_var arpen = get_dbl_or_var( jo, "arpen", false, 0 );
    dbl_or_var arpen_mult = get_dbl_or_var( jo, "arpen_mult", false, 1 );
    dbl_or_var dmg_mult = get_dbl_or_var( jo, "dmg_mult", false, 1 );

    dbl_or_var dbl_min_hit = get_dbl_or_var( jo, "min_hit", false, -1 );
    dbl_or_var dbl_max_hit = get_dbl_or_var( jo, "max_hit", false, -1 );
    dbl_or_var dbl_hit_roll = get_dbl_or_var( jo, "hit_roll", false, 0 );
    bool can_attack_high = jo.get_bool( "can_attack_high", true );

    str_or_var bodypart;
    optional( jo, false, "bodypart", bodypart, "RANDOM" );

    return [is_npc, dmg_type, dmg_amount, bodypart, arpen, arpen_mult, dmg_mult, dbl_min_hit,
    dbl_max_hit, dbl_hit_roll, can_attack_high]( dialogue & d ) {

        damage_instance dmg_inst;
        damage_type_id damage_type = damage_type_id( dmg_type.evaluate( d ) );
        std::string const bp_str = bodypart.evaluate( d );
        bodypart_id bp;

        if( d.actor( is_npc )->get_character() ) {
            if( bp_str == "RANDOM" ) {
                Character &guy = *d.actor( is_npc )->get_character();
                int min_hit = dbl_min_hit.evaluate( d );
                int max_hit = dbl_max_hit.evaluate( d );
                int hit_roll = dbl_hit_roll.evaluate( d );

                if( max_hit == -1 ) {
                    max_hit = guy.get_max_hitsize_bodypart()->hit_size;
                }
                bp = guy.select_body_part( min_hit, max_hit, can_attack_high, hit_roll );
            } else {
                bp = bodypart_id( bp_str );
            }
        }

        if( d.actor( is_npc )->get_monster() ) {
            bp = bodypart_str_id::NULL_ID();
        }

        dmg_inst.add_damage( damage_type, dmg_amount.evaluate( d ), arpen.evaluate( d ),
                             arpen_mult.evaluate( d ), dmg_mult.evaluate( d ), 1, 1 );
        d.actor( is_npc )->deal_damage( d.actor( is_npc )->get_creature(), bp, dmg_inst );
    };
}

namespace
{

struct spawn_monster_spec {
    bool group = false;
    bool single_target = false;
    str_or_var monster_id;
    dbl_or_var dov_target_range;
    dbl_or_var dov_hallucination_count;
    dbl_or_var dov_real_count;
    dbl_or_var dov_min_radius;
    dbl_or_var dov_max_radius;
    bool summoner_is_alpha = false;
    bool summoner_is_beta = false;
    std::unordered_map<std::string, diag_value_or_var> set_mon_var;
    bool outdoor_only = false;
    bool indoor_only = false;
    bool open_air_allowed = false;
    bool temporary_drop_items = false;
    bool friendly = false;
    duration_or_var dov_lifespan;
    std::optional<var_info> target_var;
    translation spawn_message;
    translation spawn_message_plural;
    std::vector<effect_on_condition_id> true_eocs;
    std::vector<effect_on_condition_id> false_eocs;
    bool is_npc = false;
};

bool resolve_spawn_monster_targets( const spawn_monster_spec &spec, dialogue &d,
                                    mtype_id &target_mtype, std::vector<mtype_id> &target_mtypes,
                                    mongroup_id &target_mongroup, bool &use_target_monster )
{
    use_target_monster = spec.single_target;
    const std::string eval_id = spec.monster_id.evaluate( d );
    if( spec.group ) {
        if( eval_id.empty() ) {
            debugmsg( "Cannot use group without a valid monstergroup.  %s", d.get_callstack() );
        }
        if( spec.single_target ) {
            target_mtype = MonsterGroupManager::GetRandomMonsterFromGroup( mongroup_id( eval_id ), d.world() );
        } else {
            target_mongroup = mongroup_id( eval_id );
        }
        return true;
    }
    if( eval_id.empty() ) {
        const int target_range = spec.dov_target_range.evaluate( d );
        const map &here = target_map( d, spec.is_npc );
        ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : d.world();
        cata_assert( rt != nullptr && rt->primary_avatar() != nullptr &&
                     rt->creatures() != nullptr );
        Character &player_character = rt->player();
        const auto is_hostile_target = [target_range,
        &player_character]( const Creature & critter ) -> bool {
            const bool not_self = player_character.pos_bub() != critter.pos_bub();
            const bool in_range = std::round( rl_dist_exact( player_character.pos_bub(),
                                              critter.pos_bub() ) ) <= target_range;
            return not_self && in_range &&
            player_character.attitude_to( critter ) == Creature::Attitude::HOSTILE;
        };
        std::vector<Creature *> candidates;
        if( spec.single_target ) {
            if( Creature *copy = rt->creatures()->get_creature_if( is_hostile_target ) ) {
                candidates.push_back( copy );
            }
        } else {
            candidates = rt->creatures()->get_creatures_if( is_hostile_target );
        }
        for( Creature *copy : candidates ) {
            if( const std::optional<mtype_id> mon_type = copy->monster_type_id() ) {
                target_mtypes.push_back( *mon_type );
            }
        }
        if( target_mtypes.empty() ) {
            return false;
        }
        if( target_mtypes.size() == 1 ) {
            target_mtype = target_mtypes.front();
            use_target_monster = true;
        }
        return true;
    }
    if( spec.single_target ) {
        debugmsg( "single_target doesn't need to be defined for a singlular monster_id.  %s",
                  d.get_callstack() );
    }
    target_mtype = mtype_id( eval_id );
    use_target_monster = true;
    return true;
}

void execute_spawn_monster_effect( const spawn_monster_spec &spec, const map &here, dialogue &d )
{
    mtype_id target_mtype;
    std::vector<mtype_id> target_mtypes;
    mongroup_id target_mongroup;
    bool use_target_monster = false;
    if( !resolve_spawn_monster_targets( spec, d, target_mtype, target_mtypes, target_mongroup,
                                        use_target_monster ) ) {
        run_eoc_vector( spec.false_eocs, d );
        return;
    }

    const int min_radius = spec.dov_min_radius.evaluate( d );
    const int max_radius = spec.dov_max_radius.evaluate( d );
    const int real_count = spec.dov_real_count.evaluate( d );
    const int hallucination_count = spec.dov_hallucination_count.evaluate( d );
    tripoint_bub_ms target_pos = d.actor( spec.is_npc )->pos_bub( here );
    if( spec.target_var.has_value() ) {
        target_pos = here.get_bub( read_var_value( *spec.target_var, d ).tripoint() );
    }
    const auto pick_mtype = [&]() {
        if( !use_target_monster ) {
            target_mtype = spec.group ? MonsterGroupManager::GetRandomMonsterFromGroup( target_mongroup,
                           here.world() )
                           : target_mtypes[ccb::sim::random::range( here.world(),  0, target_mtypes.size() - 1 )];
        }
    };

    ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : d.world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr && rt->creatures() != nullptr );
    Character &player_character = rt->u();
    int visible_spawns = 0;
    int spawns = 0;
    for( int i = 0; i < hallucination_count; i++ ) {
        tripoint_bub_ms spawn_point;
        pick_mtype();
        if( ccb::domains::game::find_nearby_spawn_point( *rt, target_pos, target_mtype, min_radius,
                max_radius, spawn_point, spec.outdoor_only, spec.indoor_only,
                spec.open_air_allowed ) ) {
            std::optional<time_duration> lifespan = spec.dov_lifespan.evaluate( d );
            if( lifespan.value() == 0_seconds ) {
                lifespan.reset();
            }
            if( ccb::domains::game::spawn_hallucination( *rt, spawn_point, target_mtype, lifespan ) ) {
                if( Creature *critter = rt->creatures()->creature_at( spawn_point ) ) {
                    if( spec.friendly ) {
                        critter->make_friendly_to_player();
                    }
                    spawns++;
                    if( player_character.sees( here, *critter ) ) {
                        visible_spawns++;
                    }
                }
            }
        }
    }
    for( int i = 0; i < real_count; i++ ) {
        tripoint_bub_ms spawn_point;
        pick_mtype();
        if( ccb::domains::game::find_nearby_spawn_point( *rt, target_pos, target_mtype, min_radius,
                max_radius, spawn_point, spec.outdoor_only, spec.indoor_only,
                spec.open_air_allowed ) ) {
            monster *spawned = ccb::domains::game::place_critter_at( *rt, target_mtype, spawn_point );
            if( spawned ) {
                if( spec.friendly ) {
                    spawned->friendly = -1;
                }
                if( spec.summoner_is_alpha && d.actor( false )->get_creature() != nullptr ) {
                    spawned->set_summoner( d.actor( false )->get_creature() );
                }
                if( spec.summoner_is_beta && d.actor( true )->get_creature() != nullptr ) {
                    spawned->set_summoner( d.actor( true )->get_creature() );
                }
                for( const auto &val : spec.set_mon_var ) {
                    spawned->set_value( val.first, val.second.evaluate( d ) );
                }
                spawns++;
                if( player_character.sees( here, *spawned ) ) {
                    visible_spawns++;
                }
                const time_duration lifespan = spec.dov_lifespan.evaluate( d );
                if( lifespan > 0_seconds ) {
                    spawned->set_summon_time( lifespan );
                    spawned->no_extra_death_drops = !spec.temporary_drop_items;
                    spawned->no_corpse_quiet = !spec.temporary_drop_items;
                }
            }
        }
    }
    if( visible_spawns > 1 && !spec.spawn_message_plural.empty() ) {
        player_character.add_msg_if_player( m_bad, spec.spawn_message_plural );
    } else if( visible_spawns > 0 && !spec.spawn_message.empty() ) {
        player_character.add_msg_if_player( m_bad, spec.spawn_message );
    }
    run_eoc_vector( spawns > 0 ? spec.true_eocs : spec.false_eocs, d );
}

} // namespace

talk_effect_fun_t::func f_spawn_monster( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc )
{
    spawn_monster_spec spec;
    spec.group = jo.get_bool( "group", false );
    spec.single_target = jo.get_bool( "single_target", false );
    spec.monster_id = get_str_or_var( jo.get_member( member ), member );
    spec.dov_target_range = get_dbl_or_var( jo, "target_range", false, 0 );
    spec.dov_hallucination_count = get_dbl_or_var( jo, "hallucination_count", false, 0 );
    spec.dov_real_count = get_dbl_or_var( jo, "real_count", false, 0 );
    spec.dov_min_radius = get_dbl_or_var( jo, "min_radius", false, 1 );
    spec.dov_max_radius = get_dbl_or_var( jo, "max_radius", false, 10 );
    spec.summoner_is_alpha = jo.get_bool( "summoner_is_alpha", false );
    spec.summoner_is_beta = jo.get_bool( "summoner_is_beta", false );
    if( jo.has_object( "mon_variables" ) ) {
        const JsonObject &variables = jo.get_object( "mon_variables" );
        for( const JsonMember &jv : variables ) {
            diag_value_or_var vov;
            mandatory( variables, false, jv.name(), vov );
            spec.set_mon_var[jv.name()] = vov;
        }
    }
    spec.outdoor_only = jo.get_bool( "outdoor_only", false );
    spec.indoor_only = jo.get_bool( "indoor_only", false );
    if( spec.indoor_only && spec.outdoor_only ) {
        jo.throw_error( "Cannot be outdoor_only and indoor_only at the same time." );
    }
    spec.open_air_allowed = jo.get_bool( "open_air_allowed", false );
    spec.temporary_drop_items = jo.get_bool( "temporary_drop_items", false );
    spec.friendly = jo.get_bool( "friendly", false );
    spec.dov_lifespan = get_duration_or_var( jo, "lifespan", false, 0_seconds );
    optional( jo, false, "target_var", spec.target_var );
    jo.read( "spawn_message", spec.spawn_message );
    jo.read( "spawn_message_plural", spec.spawn_message_plural );
    spec.true_eocs = load_eoc_vector( jo, "true_eocs", src );
    spec.false_eocs = load_eoc_vector( jo, "false_eocs", src );
    spec.is_npc = is_npc;

    return [spec = std::move( spec ), is_npc]( dialogue & d ) {
        execute_spawn_monster_effect( spec, target_map( d, is_npc ), d );
    };
}

talk_effect_fun_t::func f_spawn_npc( const JsonObject &jo, std::string_view member,
                                     std::string_view src, bool is_npc )
{
    str_or_var sov_npc_class = get_str_or_var( jo.get_member( member ), member );
    str_or_var unique_id;
    optional( jo, false, "unique_id", unique_id );

    std::vector < str_or_var > traits;
    for( JsonValue jv : jo.get_array( "traits" ) ) {
        str_or_var entry = get_str_or_var( jv, "traits" );
        traits.emplace_back( entry );
    }

    dbl_or_var dov_hallucination_count = get_dbl_or_var( jo, "hallucination_count", false, 0 );
    dbl_or_var dov_real_count = get_dbl_or_var( jo, "real_count", false, 0 );
    dbl_or_var dov_min_radius = get_dbl_or_var( jo, "min_radius", false, 1 );
    dbl_or_var dov_max_radius = get_dbl_or_var( jo, "max_radius", false, 10 );

    const bool open_air_allowed = jo.get_bool( "open_air_allowed", false );
    const bool outdoor_only = jo.get_bool( "outdoor_only", false );
    const bool indoor_only = jo.get_bool( "indoor_only", false );
    if( indoor_only && outdoor_only ) {
        jo.throw_error( "Cannot be outdoor_only and indoor_only at the same time." );
    }

    duration_or_var dov_lifespan = get_duration_or_var( jo, "lifespan", false, 0_seconds );
    std::optional < var_info > target_var;
    optional( jo, false, "target_var", target_var );

    translation spawn_message;
    jo.read( "spawn_message", spawn_message );
    translation spawn_message_plural;
    jo.read( "spawn_message_plural", spawn_message_plural );
    std::vector < effect_on_condition_id > true_eocs = load_eoc_vector( jo, "true_eocs", src );
    std::vector < effect_on_condition_id > false_eocs = load_eoc_vector( jo, "false_eocs", src );
    return [sov_npc_class, unique_id, traits, dov_hallucination_count, dov_real_count,
            dov_min_radius,
            dov_max_radius, outdoor_only, indoor_only, dov_lifespan, target_var, spawn_message,
    spawn_message_plural, true_eocs, false_eocs, open_air_allowed, is_npc]( dialogue & d ) {
        const map &here = target_map( d, is_npc );
        int min_radius = dov_min_radius.evaluate( d );
        int max_radius = dov_max_radius.evaluate( d );
        int real_count = dov_real_count.evaluate( d );
        int hallucination_count = dov_hallucination_count.evaluate( d );
        string_id < npc_template > cur_npc_class( sov_npc_class.evaluate( d ) );
        std::string cur_unique_id = unique_id.evaluate( d );
        std::vector < trait_id > cur_traits;
        cur_traits.reserve( traits.size() ); // Reserve space for all elements in traits
        for( const str_or_var &cur_trait : traits ) {
            cur_traits.emplace_back( cur_trait.evaluate( d ) );
        }
        std::optional < time_duration > lifespan;
        tripoint_bub_ms target_pos = d.actor( is_npc )->pos_bub( here );
        if( target_var.has_value() ) {
            target_pos = here.get_bub( read_var_value( *target_var, d ).tripoint() );
        }
        ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : d.world();
        cata_assert( rt != nullptr && rt->primary_avatar() != nullptr &&
                     rt->creatures() != nullptr );
        Character &player_character = rt->u();
        int visible_spawns = 0;
        int spawns = 0;
        for( int i = 0; i < real_count; i++ ) {
            tripoint_bub_ms spawn_point;
            if( ccb::domains::game::find_nearby_spawn_point( *rt, target_pos, min_radius,
                    max_radius, spawn_point, outdoor_only, indoor_only, open_air_allowed ) ) {
                lifespan = dov_lifespan.evaluate( d );
                if( lifespan.value() == 0_seconds ) {
                    lifespan.reset();
                }
                if( ccb::domains::game::spawn_npc( *rt, spawn_point, cur_npc_class, cur_unique_id,
                                                   cur_traits, lifespan ) ) {
                    Creature *guy = rt->creatures()->creature_at( spawn_point );
                    if( guy ) {
                        spawns++;
                        if( player_character.sees( here, *guy ) ) {
                            visible_spawns++;
                        }
                    }
                }
            }
        }
        cur_traits.emplace_back( trait_HALLUCINATION );
        for( int i = 0; i < hallucination_count; i++ ) {
            tripoint_bub_ms spawn_point;
            if( ccb::domains::game::find_nearby_spawn_point( *rt, target_pos, min_radius,
                    max_radius, spawn_point, outdoor_only, indoor_only, open_air_allowed ) ) {
                lifespan = dov_lifespan.evaluate( d );
                if( lifespan.value() == 0_seconds ) {
                    lifespan.reset();
                }
                std::string empty;
                if( ccb::domains::game::spawn_npc( *rt, spawn_point, cur_npc_class, empty,
                                                   cur_traits, lifespan ) ) {
                    Creature *guy = rt->creatures()->creature_at( spawn_point );
                    if( guy ) {
                        spawns++;
                        if( player_character.sees( here, *guy ) ) {
                            visible_spawns++;
                        }
                    }
                }
            }
        }
        if( visible_spawns > 1 && !spawn_message_plural.empty() ) {
            player_character.add_msg_if_player( m_bad, spawn_message_plural );
        } else if( visible_spawns > 0 && !spawn_message.empty() ) {
            player_character.add_msg_if_player( m_bad, spawn_message );
        }
        if( spawns > 0 ) {
            run_eoc_vector( true_eocs, d );
        } else {
            run_eoc_vector( false_eocs, d );
        }
    };
}

talk_effect_fun_t::func f_trigger_event( const JsonObject &jo, std::string_view member,
        std::string_view )
{
    std::string const type_str = jo.get_string( member );
    JsonArray const &jargs = jo.get_array( "args" );

    event_type type = io::string_to_enum < event_type > ( type_str );
    std::vector < diag_value_or_var > args;
    args.reserve( jargs.size() );
    for( JsonValue const &jv : jargs ) {
        diag_value_or_var vov;
        vov.deserialize( jv );
        args.emplace_back( vov );
    }

    return [type, args]( dialogue & d ) {
        std::vector < std::string > args_str;
        args_str.reserve( args.size() );
        std::transform( args.cbegin(), args.cend(),
        std::back_inserter( args_str ), [&d]( diag_value_or_var const & sov ) {
            return sov.evaluate( d ).to_string();
        } );
        ccb::sim::WorldRuntime *rt = d.world();
        cata_assert( rt != nullptr && rt->events() != nullptr );
        rt->events()->send( cata::event::make_dyn( type, args_str, calendar::now( rt ) ) );
    };
}

} // namespace ccb::internal::dialogue_split::talk_effect_fun

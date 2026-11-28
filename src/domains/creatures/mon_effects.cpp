#include "mon_internal.h"
#include "domains/character/char_health_ops.h"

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

bool monster::movement_impaired()
{
    return effect_cache[MOVEMENT_IMPAIRED];
}

bool monster::move_effects( bool )
{
    if( martial_grapple_blocks_movement( *this ) ) {
        return false;
    }
    // This function is relatively expensive, we want that cached
    // IMPORTANT: If adding any new effects here, make SURE to
    // add them to hardcoded_movement_impairing in effect.cpp
    if( !effect_cache[MOVEMENT_IMPAIRED] ) {
        return true;
    }

    // If the monster has the CANNOT_MOVE flag, they can't
    // perform any move effects, so skip this step
    if( has_effect_with_flag( json_flag_CANNOT_MOVE ) ) {
        return false;
    }

    map &here = get_map();
    bool u_see_me = get_player_view().sees( here, *this );
    if( has_effect( effect_tied ) ) {
        // friendly pet, will stay tied down and obey.
        if( friendly == -1 ) {
            return false;
        }
        // non-friendly monster will struggle to get free occasionally.
        // some monsters can't be tangled up with a net/bolas/lasso etc.
        bool immediate_break = type->in_species( species_FISH ) || type->in_species( species_MOLLUSK ) ||
                               type->in_species( species_ROBOT ) || type->bodytype == "snake" || type->bodytype == "blob";
        if( !immediate_break && rng( 0, 900 ) > type->melee_dice * type->melee_sides * 1.5 ) {
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s struggles to break free of its bonds." ), name() );
            }
        } else if( immediate_break ) {
            remove_effect( effect_tied );
            if( tied_item ) {
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    add_msg( _( "The %s easily slips out of its bonds." ), name() );
                }
                here.add_item_or_charges( pos_bub(), *tied_item );
                tied_item.reset();
            }
        } else {
            if( tied_item ) {
                const bool broken = rng( type->melee_dice * type->melee_sides, std::min( 10000,
                    type->melee_dice * type->melee_sides * 250 ) ) > 800;
                if( !broken ) {
                    here.add_item_or_charges( pos_bub(), *tied_item );
                }
                tied_item.reset();
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    if( broken ) {
                        add_msg( _( "The %s snaps the bindings holding it down." ), name() );
                    } else {
                        add_msg( _( "The %s breaks free of the bindings holding it down." ), name() );
                    }
                }
            }
            remove_effect( effect_tied );
        }
        return false;
    }
    if( has_effect( effect_downed ) ) {
        if( rng( 0, 40 ) > type->melee_dice * type->melee_sides * 1.5 ) {
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s struggles to stand." ), name() );
            }
        } else {
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s climbs to its feet!" ), name() );
            }
            remove_effect( effect_downed );
        }
        return false;
    }
    if( has_effect( effect_webbed ) ) {
        if( x_in_y( type->melee_dice * type->melee_sides, 6 * get_effect_int( effect_webbed ) ) ) {
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s breaks free of the webs!" ), name() );
            }
            remove_effect( effect_webbed );
        }
        return false;
    }
    if( has_effect( effect_lightsnare ) ) {
        if( x_in_y( type->melee_dice * type->melee_sides, 12 ) ) {
            remove_effect( effect_lightsnare );
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s escapes the light snare!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_heavysnare ) ) {
        if( type->melee_dice * type->melee_sides >= 7 ) {
            if( x_in_y( type->melee_dice * type->melee_sides, 32 ) ) {
                remove_effect( effect_heavysnare );
                here.spawn_item( pos_bub(), itype_rope_6 );
                here.spawn_item( pos_bub(), itype_snare_trigger );
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    add_msg( _( "The %s escapes the heavy snare!" ), name() );
                }
            }
        }
        return false;
    }
    if( has_effect( effect_beartrap ) ) {
        if( type->melee_dice * type->melee_sides >= 18 ) {
            if( x_in_y( type->melee_dice * type->melee_sides, 200 ) ) {
                remove_effect( effect_beartrap );
                here.spawn_item( pos_bub(), itype_beartrap );
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    add_msg( _( "The %s escapes the bear trap!" ), name() );
                }
            }
        }
        return false;
    }
    if( has_effect( effect_crushed ) ) {
        if( x_in_y( type->melee_dice * type->melee_sides, 100 ) ) {
            remove_effect( effect_crushed );
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s frees itself from the rubble!" ), name() );
            }
        }
        return false;
    }
    if( has_effect( effect_worked_on ) ) {
        return false;
    }

    // If we ever get more effects that force movement on success this will need to be reworked to
    // only trigger success effects if /all/ rolls succeed
    if( has_effect( effect_in_pit ) ) {
        if( rng( 0, 40 ) > type->melee_dice * type->melee_sides ) {
            return false;
        } else {
            if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                add_msg( _( "The %s escapes the pit!" ), name() );
            }
            remove_effect( effect_in_pit );
        }
    }
    if( has_effect_with_flag( json_flag_GRAB ) ) {
        // Pretty hacky, but monsters have no stats
        map &here = get_map();
        creature_tracker &creatures = get_creature_tracker();
        const tripoint_range<tripoint_bub_ms> &surrounding = here.points_in_radius( pos_bub(), 1, 0 );
        for( const effect &grab : get_effects_with_flag( json_flag_GRAB ) ) {
            // Is our grabber around?
            monster *grabber = nullptr;
            for( const tripoint_bub_ms loc : surrounding ) {
                // In an edge case when two monsters grab each other
                // Don't consider grabbed monster to be its own grabber
                if( loc == pos_bub() ) {
                    continue;
                }
                monster *mon = creatures.creature_at<monster>( loc );
                if( mon && mon->has_effect_with_flag( json_flag_GRAB_FILTER ) ) {
                    add_msg_debug( debugmode::DF_MATTACK, "Grabber %s found", mon->name() );
                    grabber = mon;
                    break;
                }
            }

            if( grabber == nullptr ) {
                remove_effect( grab.get_id() );
                add_msg_debug( debugmode::DF_MATTACK, "Orphan grab found and removed" );
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    add_msg( _( "The %s is no longer grabbed!" ), name() );
                }
                continue;
            }
            int monster = type->melee_skill + type->melee_damage.total_damage();
            int grab_str = get_effect_int( grab.get_id() );
            add_msg_debug( debugmode::DF_MONSTER, "%s attempting to break grab %s, success %d in intensity %d",
                           get_name(), grab.get_id().c_str(), monster, grab_str );
            if( !x_in_y( monster, grab_str ) ) {
                return false;
            } else {
                if( u_see_me && get_option<bool>( "LOG_MONSTER_MOVE_EFFECTS" ) ) {
                    add_msg( _( "The %s breaks free from the %s's grab!" ), name(), grabber->name() );
                }
                remove_effect( grab.get_id() );
            }
        }
    }
    return true;
}

std::string monster::get_effect_status() const
{
    std::vector<std::string> effect_status;
    for( auto &elem : *effects ) {
        for( auto &_it : elem.second ) {
            if( elem.first->is_show_in_info() ) {
                effect_status.push_back( _it.second.disp_name() );
            }
        }
    }

    return enumerate_as_string( effect_status );
}

void monster::process_one_effect( effect &it, bool is_new )
{
    map &here = get_map();

    // Monsters don't get trait-based reduction, but they do get effect based reduction
    bool reduced = resists_effect( it );
    const auto get_effect = [&it, is_new]( const std::string & arg, bool reduced ) {
        if( is_new ) {
            return it.get_amount( arg, reduced );
        }
        return it.get_mod( arg, reduced );
    };

    mod_speed_bonus( get_effect( "SPEED", reduced ) );
    mod_dodge_bonus( get_effect( "DODGE", reduced ) );
    mod_hit_bonus( get_effect( "HIT", reduced ) );
    mod_bash_bonus( get_effect( "BASH", reduced ) );
    mod_cut_bonus( get_effect( "CUT", reduced ) );
    mod_size_bonus( get_effect( "SIZE", reduced ) );

    int val = get_effect( "HURT", reduced );
    if( val > 0 ) {
        if( is_new || it.activated( calendar::turn, "HURT", val, reduced, 1 ) ) {
            apply_damage( it.get_source().resolve_creature(), bodypart_id( "torso" ), val );
        }
    }

    const efftype_id &id = it.get_id();
    // TODO: MATERIALS use fire resistance
    if( it.impairs_movement() ) {
        effect_cache[MOVEMENT_IMPAIRED] = true;
    } else if( id == effect_onfire ) {
        int dam = 0;
        if( made_of( material_veggy ) ) {
            dam = rng( 10, 20 );
        } else if( made_of( material_flesh ) || made_of( material_iflesh ) ) {
            dam = rng( 5, 10 );
        }

        dam -= get_armor_type( damage_heat, bodypart_id( "torso" ) );
        if( dam > 0 ) {
            apply_damage( it.get_source().resolve_creature(), bodypart_id( "torso" ), dam );
        } else {
            it.set_duration( 0_turns );
        }
    } else if( id == effect_run ) {
        effect_cache[FLEEING] = true;
    } else if( id == effect_no_sight || id == effect_blind ||
               has_effect_with_flag( json_flag_BLIND ) ) {
        effect_cache[VISION_IMPAIRED] = true;
    } else if( ( id == effect_bleed || id == effect_dripping_mechanical_fluid ) &&
               x_in_y( it.get_intensity(), it.get_max_intensity() ) ) {
        bleed( here );
        if( id == effect_bleed ) {
            // monsters are simplified so they just take damage from bleeding
            apply_damage( it.get_source().resolve_creature(), bodypart_id( "torso" ), 1 );
        }
    } else if( id == effect_fake_common_cold ) {
        if( calendar::once_every( time_duration::from_seconds( rng( 30, 300 ) ) ) && one_in( 2 ) ) {
            sounds::sound( pos_bub(), 4, sounds::sound_t::speech, _( "a hacking cough." ), false, "misc",
                           "cough" );
        }

        avatar &you = get_avatar(); // No NPCs for now.
        if( rl_dist( pos_bub(), you.pos_bub() ) <= 1 ) {
            ccb::domains::character::get_sick( you,  false );
        }
    } else if( id == effect_fake_flu ) {
        // Need to define the two separately because it's theoretically (and realistically) possible to have both flu and cold at once, both for players and monsters.
        if( calendar::once_every( time_duration::from_seconds( rng( 30, 300 ) ) ) && one_in( 2 ) ) {
            sounds::sound( pos_bub(), 4, sounds::sound_t::speech, _( "a hacking cough." ), false, "misc",
                           "cough" );
        }

        avatar &you = get_avatar(); // No NPCs for now.
        if( rl_dist( pos_bub(), you.pos_bub() ) <= 1 ) {
            ccb::domains::character::get_sick( you,  true );
        }
    }

    //Process enchantments that apply to monsters.
    enchantment_cache->clear();

    for( const auto &elem : *effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this ) && ench.is_monster_relevant() ) {
                enchantment_cache->force_add( ench, *this );
            }
        }
    }
    //Reset max speed
    set_speed_bonus( calculate_by_enchantment( get_speed_base(), enchant_vals::mod::SPEED,
            true ) - get_speed_base() );

    if( !is_new ) {
        return;
    }
    const std::string body_part =
        it.get_bp() == bodypart_str_id::NULL_ID() ?
        std::string() : it.get_bp().id().str();
    const cata::lua_platform::native_callback_arguments payload = {
        { "monster", static_cast<const Creature *>( this ) },
        {
            "effect", cata::lua_platform::native_callback_id {
                "effect", it.get_id().str()
            }
        },
        {
            "body_part", cata::lua_platform::native_callback_id {
                "body_part", body_part
            }
        },
        { "intensity", std::int64_t { it.get_intensity() } }
    };
    const bool dispatch_added =
        it.has_flag( flag_EFFECT_LUA_ON_ADDED ) &&
        cata::lua_platform::has_native_hook( "on_mon_effect_added" );
    const bool dispatch_tick =
        it.has_flag( flag_EFFECT_LUA_ON_TICK ) &&
        cata::lua_platform::has_native_hook( "on_mon_effect" );
    if( dispatch_added ) {
        cata::lua_platform::dispatch_native_hook(
            "on_mon_effect_added", payload );
    }
    if( dispatch_tick ) {
        cata::lua_platform::dispatch_native_hook(
            "on_mon_effect", payload );
    }
}

void monster::process_effects()
{
    map &here = get_map();

    struct lua_effect_tick {
        std::string effect;
        std::string body_part;
        int intensity;
    };
    const bool has_lua_effect_hook =
        cata::lua_platform::has_native_hook( "on_mon_effect" );
    std::vector<lua_effect_tick> lua_effect_ticks;
    // Monster only effects
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            process_one_effect( _effect_it.second, false );
            if( has_lua_effect_hook &&
                _effect_it.second.has_flag(
                    flag_EFFECT_LUA_ON_TICK ) ) {
                const bodypart_id body_part =
                    _effect_it.second.get_bp();
                lua_effect_ticks.push_back( {
                    _effect_it.second.get_id().str(),
                    body_part == bodypart_str_id::NULL_ID() ?
                    std::string() : body_part.id().str(),
                                             _effect_it.second.get_intensity()
                } );
            }
        }
    }
    for( const lua_effect_tick &tick : lua_effect_ticks ) {
        cata::lua_platform::dispatch_native_hook(
        "on_mon_effect", {
            {
                "monster",
                static_cast<const Creature *>( this )
            },
            {
                "effect", cata::lua_platform::native_callback_id {
                    "effect", tick.effect
                }
            },
            {
                "body_part", cata::lua_platform::native_callback_id {
                    "body_part", tick.body_part
                }
            },
            { "intensity", std::int64_t { tick.intensity } }
        } );
    }

    // Like with player/NPCs - keep the speed above 0
    const int min_speed_bonus = -0.75 * get_speed_base();
    if( get_speed_bonus() < min_speed_bonus ) {
        set_speed_bonus( min_speed_bonus );
    }

    Character &player_character = get_player_character();
    //If this monster has the ability to heal in combat, do it now.
    int regeneration_amount = type->regenerates;
    //Apply effect-triggered regeneartion modifiers
    for( const auto &regeneration_modifier : type->regeneration_modifiers ) {
        if( has_effect( regeneration_modifier.first ) ) {
            regeneration_amount += regeneration_modifier.second;
        }
    }
    //Apply enchantment modifiers
    regeneration_amount = calculate_by_enchantment( regeneration_amount, enchant_vals::mod::REGEN_HP,
        true );
    //Prevent negative regeneration
    if( regeneration_amount < 0 ) {
        regeneration_amount = 0;
    }
    const int healed_amount = heal( regeneration_amount );
    if( healed_amount > 0 && one_in( 2 ) ) {
        std::string healing_format_string;
        if( healed_amount >= 50 ) {
            healing_format_string = _( "The %s is visibly regenerating!" );
        } else if( healed_amount >= 10 ) {
            healing_format_string = _( "The %s seems a little healthier." );
        } else {
            healing_format_string = _( "The %s is healing slowly." );
        }
        add_msg_if_player_sees( *this, m_warning, healing_format_string, name() );
    }

    if( type->regenerates_in_dark && !g->is_in_sunlight( pos_bub() ) ) {
        const float light = here.ambient_light_at( pos_bub() );
        // Magic number 10000 was chosen so that a floodlight prevents regeneration in a range of 20 tiles
        const float dHP = 50.0 * std::exp( - light * light / 10000 );
        if( heal( static_cast<int>( dHP ) ) > 0 && one_in( 2 ) ) {
            add_msg_if_player_sees( *this, m_warning, _( "The %s uses the darkness to regenerate." ), name() );
        }
    }

    //Monster will regen morale and aggression if it is at/above max HP
    //It regens more morale and aggression if is currently fleeing.
    if( type->regen_morale && hp >= type->hp ) {
        if( is_fleeing( player_character ) ) {
            morale = type->morale;
            anger = type->agro;
        }
        if( morale < type->morale ) {
            morale += 1;
        }
        if( anger < type->agro ) {
            anger += 1;
        }
        if( morale < 0 && morale < type->morale ) {
            morale += 5;
            morale = std::min( morale, type->morale );
        }
        if( anger < 0 && anger < type->agro ) {
            anger += 5;
            anger = std::min( anger, type->agro );
        }
    }

    if( has_flag( mon_flag_UNBREAKABLE_MORALE ) ) {
        morale += 100;
    }

    if( has_flag( mon_flag_CORNERED_FIGHTER ) ) {
        creature_tracker &creatures = get_creature_tracker();
        for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 2 ) ) {
            const monster *const mon = creatures.creature_at<monster>( p );
            const Character *const guy = creatures.creature_at<Character>( p );
            if( mon && mon != this && mon->faction->attitude( faction ) != MFA_FRIENDLY &&
                !has_effect( effect_spooked ) && morale <= 0 ) {
                if( !has_effect( effect_spooked_recent ) ) {
                    add_effect( effect_spooked, 3_turns, false );
                    add_effect( effect_spooked_recent, 9_turns, false );
                } else {
                    if( morale < type->morale ) {
                        morale = type->morale;
                        anger = type->agro;
                    }
                }
            }
            if( guy ) {
                monster_attitude att = attitude( guy );
                if( ( friendly == 0 ) && ( att == MATT_FOLLOW || att == MATT_FLEE ) &&
                    !has_effect( effect_spooked ) ) {
                    if( !has_effect( effect_spooked_recent ) ) {
                        add_effect( effect_spooked, 3_turns, false );
                        add_effect( effect_spooked_recent, 9_turns, false );
                    } else {
                        if( morale < type->morale ) {
                            morale = type->morale;
                            anger = type->agro;
                        }
                    }
                }
            }
        }
    }

    if( is_nemesis() ) {
        add_effect( effect_nemesis_buff, 1000_turns, true );
    }

    if( has_flag( mon_flag_PHOTOPHOBIC ) && here.ambient_light_at( pos_bub() ) >= 30.0f ) {
        add_msg_if_player_sees( *this, m_good, _( "The shadow withers in the light!" ), name() );
        add_effect( effect_photophobia, 5_turns, true );
    }

    // If this critter dies in sunlight, check & assess damage.
    if( has_flag( mon_flag_SUNDEATH ) && g->is_in_sunlight( pos_bub() ) ) {
        add_msg_if_player_sees( *this, m_good, _( "The %s burns horribly in the sunlight!" ), name() );
        apply_damage( nullptr, bodypart_id( "torso" ), 100 );
        if( hp < 0 ) {
            hp = 0;
        }
    }

    if( !will_be_cramped_in_vehicle_tile( here, pos_abs() ) ) {
        remove_effect( effect_cramped_space );
    }

    Creature::process_effects();
}

bool monster::make_fungus()
{
    if( is_hallucination() ) {
        return true;
    }
    if( type->in_species( species_FUNGUS ) ) { // No friendly-fungalizing ;-)
        return true;
    }
    if( !made_of( material_flesh ) && !made_of( material_hflesh ) &&
        !made_of( material_veggy ) && !made_of( material_iflesh ) &&
        !made_of( material_bone ) ) {
        // No fungalizing robots or weird stuff (mi-gos are technically fungi, blobs are goo)
        return true;
    }
    if( type->has_flag( mon_flag_NO_FUNG_DMG ) ) {
        return true; // Return true when monster is immune to fungal damage.
    }
    if( type->fungalize_into.is_empty() ) {
        return false;
    }

    const std::string old_name = name();
    poly( type->fungalize_into );

    add_msg_if_player_sees( pos_bub(), m_info, _( "The spores transform %1$s into a %2$s!" ),
                            old_name, name() );

    return true;
}

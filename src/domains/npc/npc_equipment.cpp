#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "activities/actor_defs_study_loot.h"

static const efftype_id effect_mending( "mending" );
static const item_group_id Item_spawn_data_guns_pistol_common( "guns_pistol_common" );
static const item_group_id Item_spawn_data_guns_rifle_common( "guns_rifle_common" );
static const item_group_id Item_spawn_data_guns_shotgun_common( "guns_shotgun_common" );
static const item_group_id Item_spawn_data_guns_smg_common( "guns_smg_common" );
static const item_group_id Item_spawn_data_survivor_bashing( "survivor_bashing" );
static const item_group_id Item_spawn_data_survivor_cutting( "survivor_cutting" );
static const item_group_id Item_spawn_data_survivor_stabbing( "survivor_stabbing" );
static const json_character_flag json_flag_READ_IN_DARKNESS( "READ_IN_DARKNESS" );
static const skill_id skill_archery( "archery" );
static const skill_id skill_bashing( "bashing" );
static const skill_id skill_cutting( "cutting" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_launcher( "launcher" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_pistol( "pistol" );
static const skill_id skill_rifle( "rifle" );
static const skill_id skill_shotgun( "shotgun" );
static const skill_id skill_smg( "smg" );
static const skill_id skill_stabbing( "stabbing" );
static const skill_id skill_throw( "throw" );
static const skill_id skill_unarmed( "unarmed" );
static const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
static const trait_id trait_PROF_DICEMASTER( "PROF_DICEMASTER" );

std::pair<skill_id, int> npc::best_combat_skill( combat_skills subset, bool randomize ) const
{
    std::vector<std::pair<skill_id, SkillLevel>> skill_subset;
    std::pair<skill_id, int> default_skill( skill_stabbing, 0 );
    int highest_level;

    for( const std::pair<const skill_id, SkillLevel> &p : *progression_._skills ) {
        if( p.first.obj().is_combat_skill() ) {
            switch( subset ) {
                case combat_skills::ALL:
                    break;
                case combat_skills::NO_GENERAL:
                    if( p.first == skill_dodge || p.first == skill_gun || p.first == skill_melee ) {
                        continue;
                    }
                    break;
                case combat_skills::WEAPONS_ONLY:
                    if( p.first == skill_dodge || p.first == skill_gun || p.first == skill_melee ||
                        p.first == skill_unarmed || p.first == skill_launcher ) {
                        continue;
                    }
                    break;
                case combat_skills::WEAPONS_ONLY_NO_THROW:
                    if( p.first == skill_dodge || p.first == skill_gun || p.first == skill_melee ||
                        p.first == skill_unarmed || p.first == skill_launcher || p.first == skill_throw ) {
                        continue;
                    }
                    break;
            }

            skill_subset.emplace_back( p );
        }
    }
    std::sort( skill_subset.begin(), skill_subset.end(), []( std::pair<skill_id, SkillLevel> &s1,
    std::pair<skill_id, SkillLevel> &s2 ) {
        return s1.second.level() > s2.second.level();
    } );
    highest_level = skill_subset.front().second.level();

    std::list<std::pair<skill_id, SkillLevel>> tied_skills;
    for( const std::pair<skill_id, SkillLevel> &p : skill_subset ) {
        if( p.second == highest_level ) {
            tied_skills.emplace_back( p );
        }
    }

    if( tied_skills.size() == skill_subset.size() ) {
        default_skill.second = highest_level;
        if( randomize ) {
            default_skill.first = random_entry( world(),  tied_skills ).first;
        }
        return default_skill;
    }

    skill_id return_skill = randomize ? random_entry( world(),  tied_skills ).first :
                            tied_skills.front().first;
    return std::pair<skill_id, int>( return_skill, highest_level );
}

void npc::starting_weapon( const npc_class_id &type )
{
    if( item_group::group_is_defined( type->weapon_override ) ) {
        set_wielded_item( item_group::item_from( type->weapon_override, calendar::now( world() ) ) );
        return;
    }

    const skill_id best = best_combat_skill( combat_skills::WEAPONS_ONLY_NO_THROW, true ).first;
    const time_point now = calendar::now( world() );

    if( best == skill_stabbing ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "stabbing",
                          Item_spawn_data_survivor_stabbing, world() ) );
    } else if( best == skill_bashing ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "bashing",
                          Item_spawn_data_survivor_bashing, world() ) );
    } else if( best == skill_cutting ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "cutting",
                          Item_spawn_data_survivor_cutting, world() ) );
    } else if( best == skill_throw ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "throw", world() ) );
    } else if( best == skill_archery ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "archery", world() ) );
        item quiver = ccb::internal::npc_split::random_item_from( now, type, "quiver", world() );
        starting_inv_wear_item( this, quiver );
    } else if( best == skill_pistol ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "pistol",
                          Item_spawn_data_guns_pistol_common, world() ) );
    } else if( best == skill_shotgun ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "shotgun",
                          Item_spawn_data_guns_shotgun_common, world() ) );
    } else if( best == skill_smg ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "smg",
                          Item_spawn_data_guns_smg_common, world() ) );
    } else if( best == skill_rifle ) {
        set_wielded_item( ccb::internal::npc_split::random_item_from( now, type, "rifle",
                          Item_spawn_data_guns_rifle_common, world() ) );
    }
    item_location weapon = get_wielded_item();
    if( weapon ) {
        if( weapon->is_gun() ) {
            const std::vector<itype_id> well_defaults = ccb::domains::items::magazines_default( *( weapon ) );
            const bool is_multi_well = well_defaults.size() > 1;
            bool any_well_default = false;
            for( const itype_id &mag_id : well_defaults ) {
                if( !mag_id.is_null() ) {
                    any_well_default = true;
                    break;
                }
            }
            if( is_multi_well && any_well_default ) {
                ccb::domains::items::dress_magazine_wells( *
                        ( weapon ),  /*insert_default_mag=*/true, /*fill_with_default_ammo=*/true );
            } else if( !ccb::domains::items::magazine_default( *( weapon ) ).is_null() ) {
                weapon->ammo_set( ccb::domains::items::magazine_default( *( weapon ) )->magazine->default_ammo );
            } else if( !weapon->ammo_default().is_null() ) {
                weapon->ammo_set( weapon->ammo_default() );
            } else {
                debugmsg( "tried setting ammo for %s which has no magazine or ammo", weapon->typeId().c_str() );
            }
            //You should be able to wield your starting weapon
            if( !ccb::domains::character::meets_stat_requirements( *this,  *weapon ) ) {
                if( ccb::domains::items::get_min_str( *weapon, *this ) > get_str() ) {
                    set_str_base( ccb::domains::items::get_min_str( *weapon, *this ) );
                }
                if( weapon->type->min_dex > get_dex() ) {
                    set_dex_base( weapon->type->min_dex );
                }
                if( weapon->type->min_int > get_int() ) {
                    set_int_base( weapon->type->min_int );
                }
                if( weapon->type->min_per > get_per() ) {
                    set_per_base( weapon->type->min_per );
                }
            }
        }

        cata::event e = cata::event::make<event_type::character_wields_item>( getID(), weapon->typeId() );
        if( const ccb::sim::WorldRuntime *const rt = world();
            rt != nullptr && rt->events() != nullptr ) {
            rt->events()->send_with_talker( this, &weapon, e );
        }

        weapon->set_owner( *this );
    }
}

bool npc::can_read( const item &book, std::vector<std::string> &fail_reasons )
{
    read_condition_result condition = ccb::domains::character::check_read_condition( *this,  book );
    if( condition & read_condition_result::NOT_BOOK ) {
        fail_reasons.push_back( string_format( _( "This %s is not good reading material." ),
                                               book.tname() ) );
        return false;
    }
    if( condition & read_condition_result::CANT_UNDERSTAND ) {
        fail_reasons.push_back( string_format( _( "I'm not smart enough to read this book." ) ) );
        return false;
    }
    if( condition & read_condition_result::MASTERED ) {
        fail_reasons.push_back( string_format( _( "I won't learn anything from this book." ) ) );
        return false;
    }

    // Check for conditions that disqualify us
    if( condition & read_condition_result::ILLITERATE ) {
        fail_reasons.emplace_back( _( "I can't read!" ) );
    } else if( condition & read_condition_result::NEED_GLASSES ) {
        fail_reasons.emplace_back( _( "I can't read without my glasses." ) );
    } else if( condition & read_condition_result::TOO_DARK  &&
               !has_flag( json_flag_READ_IN_DARKNESS ) ) {
        // Too dark to read only applies if the player can read to himself
        fail_reasons.emplace_back( _( "It's too dark to read!" ) );
        return false;
    }
    return true;
}

time_duration npc::time_to_read( const item &book, const Character &reader ) const
{
    const auto &type = book.type->book;
    const skill_id &skill = type->skill;
    // The reader's reading speed has an effect only if they're trying to understand the book as they read it
    // Reading speed is assumed to be how well you learn from books (as opposed to hands-on experience)
    const bool try_understand = ccb::domains::character::fun_to_read( reader,  book ) ||
                                reader.get_knowledge_level( skill ) < type->level;
    int reading_speed = try_understand ? std::max( ccb::domains::character::read_speed( reader ),
                        ccb::domains::character::read_speed( *this ) ) : ccb::domains::character::read_speed( *this );

    time_duration retval = type->time * reading_speed / 100;
    const bool ignore_light = book.has_flag( flag_CAN_USE_IN_DARK );
    retval *= std::min( fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ),
                        reader.fine_detail_vision_mod( tripoint_bub_ms::invalid, ignore_light ) );

    if( type->intel > reader.get_int() && !reader.has_trait( trait_PROF_DICEMASTER ) ) {
        retval += type->time * ( time_duration::from_seconds( type->intel - reader.get_int() ) /
                                 1_minutes );
    }
    return retval;
}

void npc::do_npc_read( bool ebook )
{
    // Can read items from inventory or within one tile (including in vehicles)
    item_location book;
    item_location ereader;

    if( !ebook ) {
        ccb::sim::prompts::inv_read_into( *this, book );
    } else {
        ccb::sim::prompts::inv_ereader_to_use_into( *this, ereader );
        if( !ereader ) {
            ccb::sim::messages::push( world(),  _( "Never mind." ) );
            return;
        }
        ccb::sim::prompts::inv_ebookread_into( *this, ereader, book );
    }

    if( !book ) {
        ccb::sim::messages::push( world(),  _( "Never mind." ) );
        return;
    }

    std::vector<std::string> fail_reasons;
    book = book.obtain( *this );
    if( can_read( *book, fail_reasons ) ) {
        add_msg_if_player_sees( *this, _( "%s starts reading." ), disp_name() );

        // NPCs can't read to other NPCs yet
        const time_duration time_taken = time_to_read( *book, *this );

        // NPCs read until they gain a level
        read_activity_actor actor( time_taken, book, ereader, true, getID().get_value() );
        assign_activity( actor );

    } else {
        for( const std::string &reason : fail_reasons ) {
            say( reason );
        }
    }
}

bool npc::wear_if_wanted( const item &it, std::string &reason, item_location *offered )
{
    // Note: this function isn't good enough to use with NPC AI alone
    // Restrict it to player's orders for now
    if( !it.is_armor() ) {
        reason = _( "This can't be worn." );
        return false;
    }
    const character_action_guard wearer( *this );
    Character *donor = offered && *offered ? offered->carrier() : nullptr;
    const std::optional<character_action_guard> giver = donor ?
            std::optional<character_action_guard>( std::in_place, *donor ) : std::nullopt;
    std::set<int64_t> replaceable;
    if( offered ) {
        std::vector<item *> garments;
        inventory_.worn.inv_dump( garments );
        for( const item *garment : garments ) {
            if( !craft_reservation::contains_reserved_or_live_craft( world(), *garment ) ) {
                replaceable.insert( garment->uid().get_value() );
            }
        }
    }
    const auto put_on = [&]() {
        return offered ? ( giver && *giver && *offered &&
                           ( *offered )->typeId() == it.typeId() &&
                           ( *offered )->count() == it.count() &&
                           ccb::domains::character::wear_transferred_item( *this,  *offered, *donor ) ) :
               !!wear_item( it, false );
    };

    // Splints ignore limits, but only when being equipped on a broken part
    // TODO: Drop splints when healed
    if( it.has_flag( flag_SPLINT ) ) {
        for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
            if( is_limb_broken( bp ) && !has_effect( effect_mending, bp.id() ) &&
                ccb::domains::items::covers( it,  bp ) ) {
                reason = chat_snippets().snip_wear.translated();
                return put_on();
            }
        }
    }

    while( !inventory_.worn.empty() ) {
        size_t size_before = inventory_.worn.size();
        // Strip until we can put the new item on
        // This is one of the reasons this command is not used by the AI
        if( can_wear( it ).success() ) {
            // TODO: Hazmat/power armor makes this not work due to 1 boots/headgear limit

            if( put_on() ) {
                reason = chat_snippets().snip_wear.translated();
                return true;
            } else {
                reason = _( "I tried but couldn't wear it." );
                return false;
            }
        }
        // Otherwise, maybe we should take off one or more items and replace them
        bool took_off = false;
        for( const bodypart_id &bp : get_all_body_parts() ) {
            if( !ccb::domains::items::covers( it,  bp ) ) {
                continue;
            }
            // Find an item that covers the same body part as the new item
            item_location armor_covering = inventory_.worn.first_item_covering_bp( *this, bp );
            if( armor_covering && !( is_limb_broken( bp ) && armor_covering->has_flag( flag_SPLINT ) ) ) {
                if( offered && ( !giver || !*giver || !*offered ||
                                 replaceable.count( armor_covering->uid().get_value() ) == 0 ||
                                 craft_reservation::contains_reserved_or_live_craft( world(), *armor_covering ) ) ) {
                    break;
                }
                //create an item_location for player::takeoff to handle.
                took_off = takeoff( armor_covering );
                break;
            }
        }

        if( !wearer || !took_off || inventory_.worn.size() >= size_before ) {
            // Shouldn't happen, but does
            reason = _( "I tried but couldn't wear it." );
            return false;
        }
    }
    reason = chat_snippets().snip_wear.translated();
    return inventory_.worn.empty() && put_on();
}

void npc::stow_item( item &it )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    bool stow_bionic_weapon = ccb::domains::character::is_using_bionic_weapon( *this )
                              && get_wielded_item().get_item() == &it;
    if( stow_bionic_weapon ) {
        deactivate_or_discharge_bionic_weapon( true );
        return;
    }

    cata_assert( rt->player_view() != nullptr );
    viewer &player_view = *rt->player_view();
    bool avatar_sees = player_view.sees( here, pos_bub( here ) );
    if( wear_item( it, false ) ) {
        // Wearing the item was successful, remove weapon and post message.
        if( avatar_sees ) {
            add_msg_if_npc( m_info, _( "<npcname> wears the %s." ), it.tname() );
        }
        remove_item( it );
        mod_moves( -ccb::domains::character::item_wear_cost( *this,  it ) );
        // Weapon cannot be worn or wearing was not successful. Store it in inventory if possible,
        // otherwise drop it.
    } else if( ccb::domains::character::can_stash( *this,  it ) ) {
        item_location ret = i_add( remove_item( it ), true, nullptr, nullptr, true, false );
        if( avatar_sees ) {
            add_msg_if_npc( m_info, _( "<npcname> puts away the %s." ), ret->tname() );
        }
        mod_moves( -ccb::domains::character::item_handling_cost( *this,  it ) );
    } else { // No room for weapon, so we drop it
        if( avatar_sees ) {
            add_msg_if_npc( m_info, _( "<npcname> drops the %s." ), it.tname() );
        }
        here.add_item_or_charges( pos_bub( here ), remove_item( it ) );
    }
}

static void choose_best_MA_style( npc *you )
{
    // Evaluate either the weapon we have, or fake weapon(fists)
    item_location wpn_location = you->get_wielded_item();
    const item &weapon = wpn_location ? *wpn_location : null_item_reference();
    double best_wpn_value = ccb::domains::character::evaluate_weapon( *( you ),  weapon );

    // And then see if switching style will improve our evaluation
    const pimpl<character_martial_arts> &MA_data = you->progression().martial_arts_data;
    const matype_id starting_style = MA_data->selected_style();
    matype_id best_style = starting_style;
    for( const matype_id &style : MA_data->get_known_styles( false ) ) {
        MA_data->clear_all_effects( *you );
        MA_data->set_style( style );
        MA_data->ma_static_effects( *you );
        // We need to reset weapon_value before each comparison or else it will return the same stale value
        you->mind().cached_info.erase( "weapon_value" );
        const double compared_wpn_value = ccb::domains::character::evaluate_weapon( *( you ),  weapon );
        if( compared_wpn_value > best_wpn_value ) {
            best_wpn_value = compared_wpn_value;
            best_style = style;
        }
    }

    MA_data->clear_all_effects( *you );
    MA_data->set_style( best_style );
    MA_data->ma_static_effects( *you );

    if( starting_style != best_style ) {
        //~Position 1: Character's name. Position 2: Formal name of a martial arts style (e.g. "Karate")
        add_msg_if_player_sees( *you, m_info, _( "%1$s switches to using %2$s!" ),
                                you->disp_name(), MA_data->selected_style_name( *you ) );
    }
}

bool npc::wield( item &it )
{
    if( is_wielding( it ) ) {
        return true;
    }

    item extracted;

    item_location wielded = get_wielded_item();
    if( has_wield_conflicts( it ) ) {
        if( wielded && wielded->has_item( it ) ) {
            // Item is inside the wielded container. Check wieldability
            // before extracting - once extracted, reinsertion is not
            // guaranteed (container may be stowed into a different pocket).
            if( !can_wield( it ).success() ) {
                return false;
            }
            // Compute retrieval cost while we still have the container
            // reference. Uses item_retrieve_cost for skill-scaled draw
            // speed, matching wield_contents semantics.
            int retrieve_mv = ccb::domains::character::item_retrieve_cost( *this,  it, *wielded );
            extracted = it;
            wielded->remove_item( it );
            stow_item( *get_wielded_item() );
            if( !Character::wield( extracted, retrieve_mv ) ) {
                // can_wield passed above, so this should not happen.
                // If it does, put the item into inventory or drop it.
                const ccb::sim::WorldRuntime *const rt = world();
                cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
                map &here = rt->current_map();
                if( ccb::domains::character::can_stash( *this,  extracted ) ) {
                    i_add( extracted, true, nullptr, nullptr, true, false );
                } else {
                    here.add_item_or_charges( pos_bub( here ), extracted );
                }
                return false;
            }
        } else {
            stow_item( *get_wielded_item() );
            if( !Character::wield( it ) ) {
                return false;
            }
        }
    } else {
        if( !Character::wield( it ) ) {
            return false;
        }
    }

    if( get_wielded_item() ) {
        add_msg_if_player_sees( *this, m_info,
                                replace_with_npc_name( _( "<npcname> wields a %s." ) ),
                                get_wielded_item()->tname() );
    }
    choose_best_MA_style( this );
    invalidate_range_cache();
    return true;
}

bool npc::wield( item_location loc, bool remove_old )
{
    if( !Character::wield( std::move( loc ), remove_old ) ) {
        return false;
    }
    if( get_wielded_item() ) {
        // add_msg_if_player_sees does no internal npc name replacement
        add_msg_if_player_sees( *this, m_info, replace_with_npc_name( _( "<npcname> wields a %s." ) ),
                                get_wielded_item()->tname() );
    }

    choose_best_MA_style( this );
    invalidate_range_cache();
    return true;
}

bool npc::wield_offered_item( item_location &source, Character &donor )
{
    const character_action_guard receiver( *this );
    const character_action_guard giver( donor );
    if( !receiver || !giver || !source || !source.held_by( donor ) ||
        !can_wield( *source ).success() ) {
        return false;
    }
    const itype_id offered_type = source->typeId();
    const int offered_count = source->count();
    if( has_wield_conflicts( *source ) ) {
        item_location old = get_wielded_item();
        if( !old || !ccb::domains::character::can_unwield( *this,  *old ).success() ||
            craft_reservation::contains_reserved_or_live_craft( world(), *old ) ) {
            return false;
        }
        if( ccb::domains::character::is_using_bionic_weapon( *this ) ) {
            deactivate_or_discharge_bionic_weapon( true );
        } else {
            // Use the NPC's usual wear, stash, then drop preference without a host menu.
            const int wear_cost = ccb::domains::character::item_wear_cost( *this,  *old );
            if( ccb::domains::character::wear_transferred_item( *this,  old, *this ) ) {
                if( receiver ) {
                    mod_moves( -wear_cost );
                }
            } else {
                const bool can_stash_old = ccb::domains::character::can_stash( *this,  *old ) &&
                                           !ccb::domains::items::will_spill( *( old ) );
                const item_disposition disposition{ can_stash_old ? "inventory" : "drop", 0, 0 };
                if( !execute_item_disposition( *this, old, disposition ) ) {
                    return false;
                }
            }
        }
    }
    if( !receiver || !giver || !source || source->typeId() != offered_type ||
        source->count() != offered_count ||
        !ccb::domains::character::wield_transferred_item( *this,  source, donor ) ) {
        return false;
    }
    if( receiver ) {
        choose_best_MA_style( this );
        invalidate_range_cache();
    }
    return true;
}

void npc::drop( const drop_locations &what, const tripoint_bub_ms &target,
                bool stash )
{
    const character_action_guard lifetime( *this );
    Character::drop( what, target, stash );
    if( !lifetime ) {
        return;
    }
    // TODO: Remove the hack. Its here because npcs didn't process activities, but they do now
    // so is this necessary?
    mind_.activity.do_turn( *this );
}

void npc::invalidate_range_cache()
{
    const item_location weapon = get_wielded_item();

    if( !weapon ) {
        confident_range_cache = 1;
    } else if( weapon->is_gun() ) {
        confident_range_cache = confident_shoot_range( *weapon,
                                ccb::domains::character::most_accurate_aiming_method_limit( *this,  *weapon ) );
    } else {
        confident_range_cache = ccb::domains::items::reach_range( *( weapon ),  *this ).first;
    }
}

bool npc::dispose_item( item_location &&obj, const std::string & )
{
    stow_item( *obj.get_item() );
    return true;
}

bool npc::invoke_item( item *used, const tripoint_bub_ms &pt, int pre_obtain_moves )
{
    if( used == nullptr ) {
        return false;
    }
    const auto &use_methods = used->type->use_methods;

    if( use_methods.empty() ) {
        return Character::invoke_item( used, pt, pre_obtain_moves );
    } else if( use_methods.size() == 1 ) {
        return Character::invoke_item( used, use_methods.begin()->first, pt, pre_obtain_moves );
    }
    return false;
}

bool npc::invoke_item( item *used, const std::string &method )
{
    return Character::invoke_item( used, method );
}

bool npc::invoke_item( item *used )
{
    return Character::invoke_item( used );
}

bool npc::will_accept_from_player( const item &it ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    return will_accept_from_player( it, rt->player() );
}

bool npc::will_accept_from_player( const item &it, const Character &donor ) const
{
    if( is_hallucination() ) {
        return false;
    }

    const bool controlled = donor.world() != nullptr && donor.world()->controls() != nullptr ?
                            donor.world()->controls()->controlled( donor ) :
                            donor.has_native_player_control();
    const bool trusted = controlled ? is_minion() :
                         is_player_ally() && opinion_of( donor.getID() ).trust >= 5;
    if( trusted || donor.has_trait( trait_DEBUG_MIND_CONTROL ) ||
        it.has_flag( flag_NPC_SAFE ) ) {
        return true;
    }

    if( !it.type->use_methods.empty() ) {
        return false;
    }

    if( it.is_comestible() ) {
        if( ccb::domains::items::get_comestible_fun( it ) < 0 || it.poison > 0 ) {
            return false;
        }
    }

    return true;
}

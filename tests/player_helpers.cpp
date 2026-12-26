#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic.h"
#include "domains/map/map_helpers.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/systems/ret_val.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"

static const itype_id itype_debug_backpack( "debug_backpack" );
static const itype_id itype_debug_nutrition( "debug_nutrition" );

static const json_character_flag json_flag_BIONIC_TOGGLED( "BIONIC_TOGGLED" );

static const move_mode_id move_mode_walk( "walk" );

int get_remaining_charges( const itype_id &tool_id )
{
    const temp_crafting_inventory crafting_inv = get_player_character().crafting_inventory();
    std::vector<const item *> items =
    crafting_inv.items_with( [tool_id]( const item & i ) {
        return i.typeId() == tool_id;
    } );
    int remaining_charges = 0;
    for( const item *instance : items ) {
        remaining_charges += instance->ammo_remaining( );
    }
    return remaining_charges;
}

bool player_has_item_of_type( const itype_id &id )
{
    std::vector<item *> matching_items = get_player_character().inventory_state().inv->items_with(
    [&]( const item & i ) {
        return i.typeId() == id;
    } );

    return !matching_items.empty();
}

// Return true if character has an item with get_var( var ) set to the given value
bool character_has_item_with_var_val( const Character &they, const std::string &var,
                                      const std::string &val )
{
    return they.has_item_with( [var, val]( const item & cand ) {
        return cand.get_var( var ) == val;
    } );
}

void clear_character( Character &dummy, bool skip_nutrition )
{
    map &here = get_map();
    if( g != nullptr ) {
        dummy.bind_world( &g->runtime() );
    }
    dummy.identity().lua_character_state = {};

    dummy.set_body();
    dummy.normalize(); // In particular this clears martial arts style

    // delete all worn items.
    ccb::domains::character::clear_worn( dummy );
    dummy.calc_encumbrance();
    dummy.invalidate_crafting_inventory();
    dummy.inventory_state().inv->clear();
    dummy.remove_weapon();
    ccb::domains::character::clear_mutations( dummy );
    // clear_mutations() removes traits but does not rebuild bodypart topology.
    // Rebuild anatomy now so tests see baseline human limbs (e.g. feet, not talons).
    dummy.set_body();
    ccb::domains::character::tally_organic_size( dummy );
    dummy.body_state().mutation_category_level.clear();
    ccb::domains::character::clear_bionics( dummy );

    // Clear stomach and then eat a nutritious meal to normalize stomach
    // contents (needs to happen before clear_morale).
    dummy.metabolism().stomach.empty();
    dummy.metabolism().guts.empty();
    ccb::domains::character::clear_vitamins( dummy );
    dummy.metabolism().health_tally = 0;
    ccb::domains::character::set_sensitive( dummy,  100 );
    ccb::domains::character::set_sensitive_mod( dummy,  100 );
    dummy.update_body( calendar::turn, calendar::turn ); // sets last_updated to current turn
    if( !skip_nutrition ) {
        item food( itype_debug_nutrition, calendar::turn, 1 );
        ccb::domains::character::consume( dummy,  food );
    }

    dummy.identity().prof = profession::generic();
    dummy.identity().hobbies.clear();
    dummy.progression()._skills->clear();
    for( const Skill &sk : Skill::skills ) {
        dummy.progression()._skills->get_skill_level_object( sk.ident() );
    }
    *dummy.progression().martial_arts_data = character_martial_arts();
    dummy.clear_morale();
    dummy.mind().activity.set_to_null();
    dummy.mind().activity = player_activity();
    dummy.mind().backlog.clear();
    ccb::domains::character::clear_destination( dummy );
    dummy.body_state().mounted_creature = nullptr;
    dummy.body_state().mounted_creature_id = 0;
    dummy.body_state().in_vehicle = false;
    dummy.body_state().controlling_vehicle = false;
    // Reset age/height before stored kcal since get_healthy_kcal()
    // depends on height.
    ccb::domains::character::reset_chargen_attributes( dummy );
    ccb::domains::character::environmental_revert_effect( dummy );
    dummy.set_stored_kcal( dummy.get_healthy_kcal() );

    dummy.set_pain( 0 );
    dummy.reset_bonuses();
    dummy.set_speed_base( 100 );
    dummy.set_speed_bonus( 0 );
    dummy.set_sleep_deprivation( 0 );
    dummy.set_moves( 0 );
    dummy.metabolism().oxygen = ccb::domains::character::get_oxygen_max( dummy );
    for( const proficiency_id &prof : ccb::domains::character::known_proficiencies( dummy ) ) {
        ccb::domains::character::lose_proficiency( dummy,  prof, true );
    }
    for( const proficiency_id &prof : ccb::domains::character::learning_proficiencies( dummy ) ) {
        ccb::domains::character::set_proficiency_practiced_time( dummy,  prof, 0 );
    }

    // Reset cardio_acc to baseline
    ccb::domains::character::reset_cardio_acc( dummy );
    // Restore all stamina and go to walk mode
    dummy.set_stamina( dummy.get_stamina_max() );
    dummy.set_movement_mode( move_mode_walk );
    ccb::domains::character::reset_activity_level( dummy );

    // Make sure we don't carry around weird effects.
    dummy.clear_effects();
    ccb::domains::character::set_dodges_left( dummy,  dummy.get_num_dodges() );
    ccb::domains::character::set_underwater( dummy,  false );

    // Make stats nominal.
    dummy.set_str_base( 8 );
    dummy.set_dex_base( 8 );
    dummy.set_int_base( 8 );
    dummy.set_per_base( 8 );
    dummy.set_str_bonus( 0 );
    dummy.set_dex_bonus( 0 );
    dummy.set_int_bonus( 0 );
    dummy.set_per_bonus( 0 );

    dummy.identity().cash = 0;

    const tripoint_bub_ms spot( 60, 60, 0 );
    dummy.setpos( here, spot );
    dummy.clear_values();
    dummy.progression().magic = pimpl<known_magic>();
    ccb::domains::character::forget_all_recipes( dummy );
    dummy.progression().valid_autolearn_skills->clear();
    ccb::domains::character::set_focus( dummy,
                                        ccb::domains::character::calc_focus_equilibrium( dummy ) );

    // Final stored_kcal sync after all attribute resets.
    dummy.set_stored_kcal( dummy.get_healthy_kcal() );
    // Recompute hp_max now that stats, body, and kcal are all finalized.
    ccb::domains::character::recalc_hp( dummy );
}

void arm_shooter( Character &shooter, const itype_id &gun_type,
                  const std::vector<itype_id> &mods,
                  const itype_id &ammo_type )
{
    shooter.remove_weapon();
    // XL so arrows can fit.
    if( !shooter.is_wearing( itype_debug_backpack ) ) {
        shooter.inventory_state().worn.wear_item( shooter, item( itype_debug_backpack ), false, false );
    }

    const itype_id &gun_id( gun_type );
    // Give shooter a loaded gun of the requested type.
    item_location gun = shooter.i_add( item( gun_id ) );
    itype_id ammo_id = ammo_type;
    // if ammo is not supplied we want the default
    if( ammo_type.is_null() ) {
        if( gun->ammo_default().is_null() ) {
            ammo_id = item( ccb::domains::items::magazine_default( *( gun ) ) ).ammo_default();
        } else {
            ammo_id = gun->ammo_default();
        }
    } else {
        ammo_id = ammo_type;
    }
    const ammotype &type_of_ammo = item::find_type( ammo_id )->ammo->type;
    if( ccb::domains::items::magazine_integral( *( gun ) ) ) {
        item_location ammo = shooter.i_add( item( ammo_id, calendar::turn,
                                            ccb::domains::items::ammo_capacity( *( gun ),  type_of_ammo ) ) );
        REQUIRE( gun.can_reload_with( ammo, true ) );
        REQUIRE( ccb::domains::character::can_reload( shooter,  *gun, &*ammo ) );
        ccb::domains::items::reload( *( gun ),  shooter, ammo, ccb::domains::items::ammo_capacity( *( gun ),
                                     type_of_ammo ) );
    } else {
        const itype_id magazine_id = ccb::domains::items::magazine_default( *( gun ) );
        item_location magazine = shooter.i_add( item( magazine_id ) );
        item_location ammo = shooter.i_add( item( ammo_id, calendar::turn,
                                            ccb::domains::items::ammo_capacity( *( magazine ),  type_of_ammo ) ) );
        REQUIRE( magazine.can_reload_with( ammo,  true ) );
        REQUIRE( ccb::domains::character::can_reload( shooter,  *magazine, &*ammo ) );
        ccb::domains::items::reload( *( magazine ),  shooter, ammo,
                                     ccb::domains::items::ammo_capacity( *( magazine ),  type_of_ammo ) );
        ccb::domains::items::reload( *( gun ),  shooter, magazine,
                                     ccb::domains::items::ammo_capacity( *( magazine ),  type_of_ammo ) );
    }
    for( const itype_id &mod : mods ) {
        gun->put_in( item( mod ), pocket_type::MOD );
    }
    shooter.wield( *gun );
}

void clear_avatar()
{
    avatar &avatar = get_avatar();
    clear_character( avatar );
    avatar.grab( object_type::NONE );
    ccb::domains::character::clear_destination( avatar );
    ccb::domains::character::clear_identified( avatar );
    ccb::domains::character::clear_turn_tasks( avatar );
    avatar.clear_nutrition();
    ccb::domains::character::reset_all_missions( avatar );
    if( ccb::domains::character::zone_sort_viewport_t *vp = avatar.zone_sort_viewport_ptr() ) {
        *vp = {};
    }
    // Records outlive the items they claim.
    clear_reservations();
    if( g != nullptr && avatar.getID().is_valid() ) {
        g->bind_local_player_control();
    }
}

void equip_shooter( npc &shooter, const std::vector<itype_id> &apparel )
{
    CHECK( !shooter.body_state().in_vehicle );
    ccb::domains::character::clear_worn( shooter );
    shooter.inventory_state().inv->clear();
    for( const itype_id &article : apparel ) {
        shooter.wear_item( item( article ) );
    }
}

void process_activity( Character &dummy, bool pass_time )
{
    do {
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
            if( pass_time ) {
                calendar::turn += 1_seconds;
            }
        }
    } while( dummy.mind().activity );
}

bool process_activity_bounded( Character &dummy, const int max_turns, const int max_dispatches )
{
    int turns = 0;
    int dispatches = 0;
    while( dummy.mind().activity && turns < max_turns ) {
        dummy.mod_moves( dummy.get_speed() );
        while( dummy.get_moves() > 0 && dummy.mind().activity ) {
            dummy.mind().activity.do_turn( dummy );
            if( ++dispatches >= max_dispatches ) {
                return false;
            }
        }
        ++turns;
    }
    return !dummy.mind().activity;
}

npc &spawn_npc( const point_bub_ms &p, const std::string &npc_class )
{
    const npc_template_id npc_template = npc_template_id( npc_class );
    const character_id model_id = get_map().place_npc( p, npc_template );
    g->load_npcs();

    npc *guy = g->find_npc( model_id );
    REQUIRE( guy != nullptr );
    CHECK( !guy->body_state().in_vehicle );
    return *guy;
}

// Clear player traits and give them a single trait by name
void set_single_trait( Character &dummy, const std::string &trait_name )
{
    ccb::domains::character::clear_mutations( dummy );
    dummy.toggle_trait( trait_id( trait_name ) );
    REQUIRE( dummy.has_trait( trait_id( trait_name ) ) );
}

void give_and_activate_bionic( Character &you, bionic_id const &bioid )
{
    INFO( "bionic " + bioid.str() + " is valid" );
    REQUIRE( bioid.is_valid() );

    you.add_bionic( bioid );
    INFO( "dummy has gotten " + bioid.str() + " bionic " );
    REQUIRE( you.has_bionic( bioid ) );

    // get bionic's index - might not be "last added" due to "integrated" ones
    int bioindex = -1;
    for( size_t i = 0; i < you.body_state().my_bionics->size(); i++ ) {
        const bionic &bio = ( *you.body_state().my_bionics )[ i ];
        if( bio.id == bioid ) {
            bioindex = i;
        }
    }
    REQUIRE( bioindex != -1 );

    bionic &bio = ccb::domains::character::bionic_at_index( you,  bioindex );
    REQUIRE( bio.id == bioid );

    // turn on if possible
    if( bio.id->has_flag( json_flag_BIONIC_TOGGLED ) && !bio.powered ) {
        const std::vector<material_id> fuel_opts = bio.info().fuel_opts;
        if( !fuel_opts.empty() ) {
            you.set_value( fuel_opts.front().str(), "2" );
        }
        you.activate_bionic( bio );
        INFO( "bionic " + bio.id.str() + " with index " + std::to_string( bioindex ) + " is active " );
        REQUIRE( ccb::domains::character::has_active_bionic( you,  bioid ) );
        if( !fuel_opts.empty() ) {
            you.remove_value( fuel_opts.front().str() );
        }
    }
}

item tool_with_ammo( const itype_id &tool, const int qty )
{
    item tool_it( tool );
    if( !tool_it.ammo_default().is_null() ) {
        tool_it.ammo_set( tool_it.ammo_default(), qty );
    } else if( !ccb::domains::items::magazine_default( tool_it ).is_null() ) {
        item tool_it_mag( ccb::domains::items::magazine_default( tool_it ) );
        tool_it_mag.ammo_set( tool_it_mag.ammo_default(), qty );
        tool_it.put_in( tool_it_mag, pocket_type::MAGAZINE_WELL );
    }
    return tool_it;
}

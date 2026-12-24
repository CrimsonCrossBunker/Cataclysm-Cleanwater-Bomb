#include <algorithm>
#include <climits>
#include <cstddef>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_source.h"
#include "domains/items/item_move.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/inventory.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "sim/world/choice_session.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pickup.h"
#include "sim/world/world_runtime.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/profession.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/character.h"


static const efftype_id effect_incorporeal( "incorporeal" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );
static const json_character_flag json_flag_GRAB( "GRAB" );

item_location Character::get_wielded_item() const
{
    return const_cast<Character *>( this )->get_wielded_item();
}

item_location Character::get_wielded_item()
{
    if( inventory_.weapon.is_null() ) {
        return item_location();
    }
    return item_location( *this, &inventory_.weapon );
}

void Character::set_wielded_item( const item &to_wield )
{
    inventory_.weapon = to_wield;
    ccb::domains::items::bind_item_world( inventory_.weapon, world() );
    ccb::domains::character::clear_inventory_search_cache( *this );
    invalidate_crafting_inventory();
    invalidate_weight_carried_cache();
    progression_.martial_arts_data->auto_select_style( *this );
    ccb::domains::character::notify_conditions_changed( *this );
}


item Character::remove_weapon()
{
    item tmp = inventory_.weapon;
    inventory_.weapon = item();
    progression_.martial_arts_data->auto_select_style( *this );
    mind_.cached_info.erase( "weapon_value" );
    invalidate_weight_carried_cache();
    // Event handlers can retire this character. Finish owner bookkeeping first.
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send<event_type::character_wields_item>( getID(),
                inventory_.weapon.typeId() );
    }
    ccb::domains::character::notify_conditions_changed( *this );
    return tmp;
}



ret_val<void> ccb::domains::character::can_unwield( const Character &char_self,  const item &it )
{
    if( it.has_flag( flag_NO_UNWIELD ) ) {
        // check if "it" is currently wielded fake bionic weapon that can be deactivated
        std::optional<bionic *> bio_opt = char_self.find_bionic_by_uid(
                                              ccb::domains::character::get_weapon_bionic_uid( char_self ) );
        if( !char_self.is_wielding( it ) || it.ethereal || !bio_opt ||
            !ccb::domains::character::can_deactivate_bionic( char_self, **bio_opt ).success() ) {
            return ret_val<void>::make_failure( _( "You can't unwield your %s." ), it.tname() );
        }
    }

    return ret_val<void>::make_success();
}

void ccb::domains::character::invalidate_inventory_validity_cache( Character &char_self )
{
    char_self.inventory_state().cache_inventory_is_valid = false;
}
bool Character::is_wielding( const item &target ) const
{
    return &inventory_.weapon == &target;
}


int ccb::domains::character::item_handling_cost( const Character &char_self,  const item &it,
        bool penalties, int base_cost,
        int charges_in_it, bool bulk_cost )
{
    int mv = base_cost;
    if( penalties ) {
        // 50 moves per liter, up to 200 at 4 liters
        mv += std::min( 200, it.volume( false, false, charges_in_it ) / 20_ml );
    }

    if( char_self.inventory_state().weapon.typeId() == itype_e_handcuffs ) {
        mv *= 4;
    } else if( penalties && char_self.has_flag( json_flag_GRAB ) ) {
        // Grabbed penalty scales for grabbed arms/hands
        int pen = 2;
        for( const effect &eff : char_self.get_effects_with_flag( json_flag_GRAB ) ) {
            if( eff.get_bp()->primary_limb_type() == bp_type::arm ||
                eff.get_bp()->primary_limb_type() == bp_type::hand ) {
                pen++;
            }
        }
        mv *= pen;
    }

    // The following is considered as overhead and is not included in the cost when handling multiple items at once.
    if( !bulk_cost ) {
        // For single handed items use the least encumbered hand
        if( ccb::domains::items::is_two_handed( it,  char_self ) ) {
            for( const bodypart_id &part : char_self.get_all_body_parts_of_type( bp_type::hand ) ) {
                mv += ccb::domains::character::encumb( char_self,  part );
            }
        } else {
            int min_encumb = INT_MAX;
            for( const bodypart_id &part : char_self.get_all_body_parts_of_type( bp_type::hand ) ) {
                min_encumb = std::min( min_encumb, ccb::domains::character::encumb( char_self,  part ) );
            }
            mv += min_encumb;
        }
    }

    return std::max( mv, 0 );
}

int ccb::domains::character::item_store_cost( const Character &char_self,  const item &it,
        const item & /* container */, bool penalties,
        int base_cost )
{
    /** @EFFECT_PISTOL decreases time taken to store a pistol */
    /** @EFFECT_SMG decreases time taken to store an SMG */
    /** @EFFECT_RIFLE decreases time taken to store a rifle */
    /** @EFFECT_SHOTGUN decreases time taken to store a shotgun */
    /** @EFFECT_LAUNCHER decreases time taken to store a launcher */
    /** @EFFECT_STABBING decreases time taken to store a stabbing weapon */
    /** @EFFECT_CUTTING decreases time taken to store a cutting weapon */
    /** @EFFECT_BASHING decreases time taken to store a bashing weapon */
    float lvl = char_self.get_skill_level( it.is_gun() ? ccb::domains::items::gun_skill(
            it ) : ccb::domains::items::melee_skill( it ) );
    return ccb::domains::character::item_handling_cost( char_self,  it, penalties,
            base_cost ) / ( ( lvl + 10.0f ) / 10.0f );
}

int ccb::domains::character::item_retrieve_cost( const Character &char_self,  const item &it,
        const item &container, bool penalties,
        int base_cost )
{
    // Drawing from a holster use the same formula as storing an item for now
    /**
         * @EFFECT_PISTOL decreases time taken to draw pistols from holsters
         * @EFFECT_SMG decreases time taken to draw smgs from holsters
         * @EFFECT_RIFLE decreases time taken to draw rifles from holsters
         * @EFFECT_SHOTGUN decreases time taken to draw shotguns from holsters
         * @EFFECT_LAUNCHER decreases time taken to draw launchers from holsters
         * @EFFECT_STABBING decreases time taken to draw stabbing weapons from sheaths
         * @EFFECT_CUTTING decreases time taken to draw cutting weapons from scabbards
         * @EFFECT_BASHING decreases time taken to draw bashing weapons from holsters
         */
    return ccb::domains::character::item_store_cost( char_self,  it, container, penalties, base_cost );
}

ret_val<void> Character::can_wield( const item &it ) const
{
    if( it.has_flag( flag_INTEGRATED ) ) {
        return ret_val<void>::make_failure( _( "You can't wield a part of your body." ) );
    }
    if( has_effect( effect_incorporeal ) ) {
        return ret_val<void>::make_failure( _( "You can't wield anything while incorporeal." ) );
    }
    if( !ccb::domains::character::has_min_manipulators( *this ) ) {
        return ret_val<void>::make_failure(
                   _( "You need at least one arm available to even consider wielding something." ) );
    }
    if( it.made_of( phase_id::LIQUID ) ) {
        return ret_val<void>::make_failure( _( "You can't wield spilt liquids." ) );
    }
    if( it.made_of( phase_id::GAS ) ) {
        return ret_val<void>::make_failure( _( "You can't wield loose gases." ) );
    }
    if( ccb::domains::items::is_frozen_liquid( it ) && !it.has_flag( flag_SHREDDED ) ) {
        return ret_val<void>::make_failure( _( "You can't wield unbroken frozen liquids." ) );
    }
    if( it.has_flag( flag_NO_UNWIELD ) ) {
        if( get_wielded_item() && get_wielded_item().get_item() == &it ) {
            return ret_val<void>::make_failure( _( "You can't unwield this." ) );
        }
        return ret_val<void>::make_failure(
                   _( "You can't wield this.  Wielding it would make it impossible to unwield it." ) );
    }
    if( it.has_flag( flag_BIONIC_WEAPON ) ) {
        return ret_val<void>::make_failure(
                   _( "You can't wield this.  It looks like it has to be attached to a bionic." ) );
    }

    if( is_armed() && !ccb::domains::character::can_unwield( *this,  inventory_.weapon ).success() ) {
        return ret_val<void>::make_failure( _( "The %1$s prevents you from wielding the %2$s." ),
                                            ccb::domains::character::weapname( *this ), it.tname() );
    }
    monster *mount = body_state_.mounted_creature.get();
    const itype_id mech_weapon = is_mounted() ? mount->type->mech_weapon : itype_id::NULL_ID();
    bool mounted_mech = is_mounted() && mount->has_flag( mon_flag_RIDEABLE_MECH ) &&
                        mech_weapon;
    bool armor_restricts_hands = worn_with_flag( flag_RESTRICT_HANDS );
    bool item_twohand = it.has_flag( flag_ALWAYS_TWOHAND );
    bool missing_arms = !ccb::domains::character::has_two_arms_lifting( *this );
    bool two_handed = ccb::domains::items::is_two_handed( it,  *this );

    if( two_handed &&
        ( missing_arms || armor_restricts_hands ) &&
        !( mounted_mech && it.typeId() == mech_weapon ) //ignore this check for mech weapons
      ) {
        if( armor_restricts_hands ) {
            return ret_val<void>::make_failure(
                       _( "Something you are wearing hinders the use of both hands." ) );
        } else if( item_twohand ) {
            return ret_val<void>::make_failure( _( "You can't wield the %s with only one arm." ),
                                                it.tname() );
        } else {
            return ret_val<void>::make_failure( _( "You are too weak to wield the %s with only one arm." ),
                                                it.tname() );
        }
    }
    if( mounted_mech && it.typeId() != mech_weapon ) {
        return ret_val<void>::make_failure( _( "You cannot wield anything while piloting a mech." ) );
    }
    if( body_state_.controlling_vehicle ) {
        if( two_handed ) {
            return ret_val<void>::make_failure( _( "You need both hands to wield the %s but are driving." ),
                                                it.tname() );
        }
        if( armor_restricts_hands ) {
            return ret_val<void>::make_failure(
                       _( "Something you are wearing hinders the use of both hands." ) );
        }
        if( missing_arms || item_twohand ) {
            return ret_val<void>::make_failure( _( "You can't wield your %s while driving." ),
                                                it.tname() );
        }
    }

    return ret_val<void>::make_success();
}

bool Character::has_wield_conflicts( const item &it ) const
{
    return is_wielding( it ) || ( is_armed() &&
                                  !ccb::domains::items::can_combine( it,  inventory_.weapon ) );
}

bool ccb::domains::character::unwield( Character &char_self )
{
    if( char_self.inventory_state().weapon.is_null() ) {
        return true;
    }

    if( !ccb::domains::character::can_unwield( char_self,
            char_self.inventory_state().weapon ).success() ) {
        return false;
    }
    // currently the only way to unwield NO_UNWIELD weapon is if it's a bionic that can be deactivated
    if( char_self.inventory_state().weapon.has_flag( flag_NO_UNWIELD ) ) {
        std::optional<bionic *> bio_opt = char_self.find_bionic_by_uid(
                                              ccb::domains::character::get_weapon_bionic_uid( char_self ) );
        if( !bio_opt || !char_self.deactivate_bionic( **bio_opt ) ) {
            return false;
        }
    } else {
        const std::string query = string_format( _( "Stop wielding %s?" ),
                                  char_self.inventory_state().weapon.tname() );
        if( !char_self.dispose_item( item_location( char_self, &char_self.inventory_state().weapon ),
                                     query ) ) {
            return false;
        }
        char_self.inventory_state().inv->unsort();
    }

    return true;
}



bool Character::wield( item &it, std::optional<int> obtain_cost, bool combat )
{
    if( mind_.player_session != nullptr && !avatar_action::check_stealing( *this, it ) ) {
        return false;
    }
    return ccb::domains::character::wield_impl( *this,  it, obtain_cost, combat, nullptr, nullptr );
}

bool ccb::domains::character::wield_transferred_item( Character &char_self,  item_location &source,
        Character &donor )
{
    if( !source || &donor == ( &char_self ) || !source.held_by( donor ) ||
        char_self.has_wield_conflicts( *source ) ) {
        return false;
    }
    map &here = donor.active_map();
    if( resolve_item_source( donor, here, capture_item_source( donor, source ) ) != source ) {
        return false;
    }
    item prepared = *source;
    prepared.set_owner( char_self );
    return ccb::domains::character::wield_impl( char_self,  prepared, std::nullopt, true, &source,
            nullptr );
}

static void finalize_wielded_item_state( Character &char_self, item_location &wielded,
        const item &to_wield, const bool combat, const character_action_guard &lifetime )
{
    if( wielded ) {
        char_self.inventory_state().last_item = wielded->typeId();
        ccb::domains::items::on_wield( *wielded, char_self, combat );
        if( !lifetime || !wielded ) {
            return;
        }
        if( char_self.world() != nullptr ) {
            char_self.inventory_state().inv->bind_world( char_self.world() );
            ccb::domains::items::bind_item_world( *wielded, char_self.world() );
        }
        char_self.inventory_state().inv->update_invlet( *wielded );
        char_self.inventory_state().inv->update_cache_with_item( *wielded );
        cata::event e = cata::event::make<event_type::character_wields_item>( char_self.getID(),
                        char_self.inventory_state().last_item );
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send_with_talker( &char_self, &wielded, e );
        }
    } else {
        char_self.inventory_state().last_item = to_wield.typeId();
        if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
            char_self.world()->events()->send<event_type::character_wields_item>( char_self.getID(),
                    item().typeId() );
        }
    }
    ccb::domains::character::notify_conditions_changed( char_self );
}

bool ccb::domains::character::wield_impl( Character &char_self,  item &it,
        std::optional<int> obtain_cost, bool combat,
        item_location *source, item_location *result, int source_charges )
{
    const character_action_guard lifetime( char_self );
    ccb::domains::items::bind_item_world( it, char_self.world() );
    ccb::domains::character::invalidate_inventory_validity_cache( char_self );
    ccb::domains::character::invalidate_leak_level_cache( char_self );

    item_location wielded = char_self.get_wielded_item();

    if( char_self.has_wield_conflicts( it ) ) {
        const bool is_unwielding = char_self.is_wielding( it );
        const auto ret = ccb::domains::character::can_unwield( char_self,  it );

        if( !ret.success() ) {
            char_self.add_msg_if_player( m_info, "%s", ret.c_str() );
            return false;
        }

        if( !is_unwielding && wielded->has_item( it ) ) {
            char_self.add_msg_if_player( m_info,
                                         _( "You need to put the bag away before trying to wield something from it." ) );
            return false;
        }

        if( !ccb::domains::character::unwield( char_self ) ) {
            return false;
        }

        if( is_unwielding ) {
            if( !char_self.progression().martial_arts_data->selected_is_none() ) {
                char_self.progression().martial_arts_data->martialart_use_message( char_self );
            }
            return true;
        }
    }

    if( !char_self.can_wield( it ).success() ) {
        return false;
    }
    bool combine_stacks = wielded && ccb::domains::items::can_combine( it,  *wielded );
    char_self.mind().cached_info.erase( "weapon_value" );

    bool worn = char_self.is_worn( it );
    const int mv = obtain_cost.value_or( ccb::domains::character::item_handling_cost( char_self,  it,
                                         true,
                                         INVENTORY_HANDLING_PENALTY / ( worn ? 2 : 1 ) ) );

    if( worn ) {
        ccb::domains::items::on_takeoff( it,  char_self );
    }

    add_msg_debug( debugmode::DF_AVATAR, "wielding took %d moves", mv );
    char_self.mod_moves( -mv );

    item to_wield;
    if( char_self.has_item( it ) ) {
        to_wield = char_self.i_rem( &it );
    } else {
        // is_null means fists
        to_wield = it.is_null() ? item() : it;
    }

    if( combine_stacks ) {
        ccb::domains::items::combine( *( wielded ),  to_wield );
    } else {
        char_self.set_wielded_item( to_wield );
    }

    wielded = char_self.get_wielded_item();
    if( source ) {
        if( source_charges > 0 && *source && ( *source )->count_by_charges() &&
            ( *source )->charges > source_charges ) {
            ( *source )->charges -= source_charges;
            source->on_contents_changed();
        } else {
            source->remove_item();
        }
    }
    if( result ) {
        *result = wielded;
    }
    if( wielded ) {
        craft_relocated( wielded );
    }
    char_self.body_state().recoil = MAX_RECOIL;
    finalize_wielded_item_state( char_self, wielded, to_wield, combat, lifetime );
    return true;
}

bool Character::wield( item_location loc, bool remove_old )
{
    if( !loc ) {
        add_msg_if_player( _( "No item." ) );
        return false;
    }

    if( !wield( *loc, loc.obtain_cost( *this ) ) ) {
        return false;
    }

    if( remove_old && loc ) {
        // Remove DROPPED_FAVORITES autonote if exists.
        overmapbuffer *const omb = world() != nullptr ? world()->overmaps() : nullptr;
        if( omb != nullptr && omb->note( pos_abs_omt() ) == loc.get_item()->display_name() ) {
            omb->delete_note( pos_abs_omt() );
        }

        loc.remove_item();
    }
    return true;
}

bool ccb::domains::character::wield_charges( Character &char_self,  item_location source,
        int quantity )
{
    if( !source || !source->count_by_charges() || quantity <= 0 || quantity >= source->charges ||
        !source->all_items_top().empty() || char_self.is_wielding( *source ) ||
        char_self.is_worn( *source ) ) {
        return false;
    }
    item selected( *source );
    selected.charges = quantity;
    if( char_self.has_wield_conflicts( selected ) ) {
        return false;
    }
    return ccb::domains::character::wield_impl( char_self,  selected, source.obtain_cost( char_self,
            quantity ), true, &source, nullptr,
            quantity );
}

bool ccb::domains::character::wield_contents( Character &char_self,  item &container,
        item *internal_item, bool penalties,
        int base_cost )
{
    // if index not specified and container has multiple items then ask the player to choose one
    if( internal_item == nullptr ) {
        std::list<item *> container_contents = container.all_items_top();
        if( container_contents.empty() ) {
            debugmsg( "No valid target for wield contents." );
            return false;
        }
        std::vector<std::string> opts;
        opts.reserve( container_contents.size() );
        std::transform( container_contents.begin(), container_contents.end(),
        std::back_inserter( opts ), []( const item * elem ) {
            return elem->display_name();
        } );
        if( opts.size() > 1 ) {
            std::vector<ccb::protocol::ChoiceOption> choice_opts;
            choice_opts.reserve( opts.size() );
            for( size_t i = 0; i < opts.size(); ++i ) {
                choice_opts.push_back( { std::to_string( i ), opts[i], true } );
            }
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        char_self.world(),
                        ccb::protocol::ChoiceSpec::select_one(
                            "character::wield_contents", _( "Wield what?" ), std::move( choice_opts ) ) );
            if( ans == nullptr || ans->cancelled || !ans->selected_index ||
                *ans->selected_index < 0 ||
                static_cast<size_t>( *ans->selected_index ) >= opts.size() ) {
                return false;
            }
            internal_item = *std::next( container_contents.begin(), *ans->selected_index );
        } else {
            internal_item = container_contents.front();
        }
    }

    if( !container.has_item( *internal_item ) ) {
        debugmsg( "Tried to wield non-existent item from container (Character::wield_contents)" );
        return false;
    }

    const ret_val<void> ret = char_self.can_wield( *internal_item );
    if( !ret.success() ) {
        char_self.add_msg_if_player( m_info, "%s", ret.c_str() );
        return false;
    }
    int mv = 0;

    if( char_self.has_wield_conflicts( *internal_item ) ) {
        if( !ccb::domains::character::unwield( char_self ) ) {
            return false;
        }
        char_self.inventory_state().inv->unsort();
    }

    // for holsters, we should not include the cost of wielding the holster itself
    // The cost of wielding the holster was already added earlier in avatar_action::use_item.
    // As we couldn't make sure back then what action was going to be used, we remove the cost now.
    item_location il = item_location( char_self, &container );
    mv -= il.obtain_cost( char_self );
    mv += ccb::domains::character::item_retrieve_cost( char_self,  *internal_item, container, penalties,
            base_cost );

    if( internal_item->stacks_with( char_self.inventory_state().weapon, true ) ) {
        ccb::domains::items::combine( char_self.inventory_state().weapon,  *internal_item );
    } else {
        char_self.inventory_state().weapon = std::move( *internal_item );
    }
    container.remove_item( *internal_item );
    container.on_contents_changed();

    if( char_self.world() != nullptr ) {
        char_self.inventory_state().inv->bind_world( char_self.world() );
        ccb::domains::items::bind_item_world( char_self.inventory_state().weapon, char_self.world() );
    }
    char_self.inventory_state().inv->update_invlet( char_self.inventory_state().weapon );
    char_self.inventory_state().inv->update_cache_with_item( char_self.inventory_state().weapon );
    char_self.inventory_state().last_item = char_self.inventory_state().weapon.typeId();

    char_self.mod_moves( -mv );

    char_self.progression().martial_arts_data->auto_select_style( char_self );
    ccb::domains::items::on_wield( char_self.inventory_state().weapon,  char_self );

    item_location loc( char_self, &char_self.inventory_state().weapon );
    cata::event e = cata::event::make<event_type::character_wields_item>( char_self.getID(),
                    char_self.inventory_state().weapon.typeId() );
    if( char_self.world() != nullptr && char_self.world()->events() != nullptr ) {
        char_self.world()->events()->send_with_talker( ( &char_self ), &loc, e );
    }
    ccb::domains::character::notify_conditions_changed( char_self );

    return true;
}

static bool is_empty_stackable_container_stack( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 1 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *( loc ) );
}

static bool is_empty_stackable_container( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 0 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *( loc ) );
}

static item_location single_container_from_stack( item_location &loc )
{
    if( is_empty_stackable_container_stack( loc ) ) {
        item_location split = loc.split_stack( 1 );
        if( split ) {
            return split;
        }
    }
    return loc;
}

void Character::store( item &container, item &put, bool penalties, int base_cost,
                       pocket_type pk_type, bool check_best_pkt )
{
    const bool stackable_empty_container = container.count_by_charges() && container.charges > 1 &&
                                           container.is_container() &&
                                           ccb::domains::items::container_type_pockets_empty( container );
    item_location container_loc;
    if( stackable_empty_container ) {
        container_loc = item_location( *this, &container );
    }
    if( stackable_empty_container && pk_type == pocket_type::CONTAINER && put.count_by_charges() ) {
        const bool use_best_pocket = check_best_pkt &&
                                     ccb::domains::items::get_container_pockets( container ).size() > 1;
        int total_stored = 0;
        while( is_empty_stackable_container( container_loc ) && total_stored < put.charges ) {
            item contained_copy( put );
            contained_copy.charges = 1;
            ret_val<void> can_store = ccb::domains::items::can_contain( *( container_loc ),  contained_copy,
                                      false, false,
                                      use_best_pocket, false, item_location(), 10000000_ml, use_best_pocket );
            if( !can_store.success() ) {
                break;
            }
            ret_val<int> max_parent_charges = container_loc.max_charges_by_parent_recursive( put );
            if( !max_parent_charges.success() ) {
                break;
            }
            const int charges_to_store = std::min( put.charges - total_stored,
                                                   max_parent_charges.value() );
            if( charges_to_store <= 0 ) {
                break;
            }
            item_location target = single_container_from_stack( container_loc );
            if( !target ) {
                break;
            }
            const bool split_from_stack = target != container_loc;
            const int stored = ccb::domains::items::fill_with( *( target ),  put, charges_to_store, false,
                               false, use_best_pocket,
                               false, use_best_pocket, this );
            if( stored <= 0 ) {
                if( split_from_stack ) {
                    container_loc->charges += target->charges;
                    target.remove_item();
                }
                break;
            }
            craft_relocated( target );
            total_stored += stored;
        }
        if( total_stored <= 0 ) {
            return;
        }
        mod_moves( -ccb::domains::character::item_store_cost( *this,  put, container, penalties,
                   base_cost ) );
        if( total_stored >= put.charges ) {
            i_rem( &put );
        } else {
            put.charges -= total_stored;
        }
        calc_encumbrance();
        return;
    }

    item *target_container = &container;
    item_location split;
    if( stackable_empty_container ) {
        if( pk_type == pocket_type::CONTAINER ) {
            const bool use_partial_check = check_best_pkt &&
                                           ccb::domains::items::get_container_pockets( container ).size() > 1 &&
                                           put.count_by_charges();
            ret_val<void> can_store = use_partial_check ? ccb::domains::items::can_contain_partial( container,
                                      put ) :
                                      ccb::domains::items::can_contain_directly( container,  put );
            if( !can_store.success() ) {
                return;
            }
        }
        split = container_loc.split_stack( 1 );
        if( !split ) {
            return;
        }
        target_container = split.get_item();
    }
    const auto rollback_split = [&container, &split]() {
        if( split ) {
            container.charges += split->charges;
            split.remove_item();
        }
    };

    if( check_best_pkt && pk_type == pocket_type::CONTAINER &&
        ccb::domains::items::get_container_pockets( *( target_container ) ).size() > 1 ) {
        // Bypass pocket settings (assuming the item is manually stored)
        const int charges = put.count_by_charges() ? put.charges : 1;
        const int charges_stored = ccb::domains::items::fill_with( *( target_container ),  put, charges,
                                   false, false, true, false,
                                   true, this );
        if( charges_stored <= 0 ) {
            rollback_split();
            return;
        }
        mod_moves( -ccb::domains::character::item_store_cost( *this,  put, container, penalties,
                   base_cost ) );
        if( !put.count_by_charges() || charges_stored >= put.charges ) {
            i_rem( &put );
        } else {
            put.charges -= charges_stored;
        }
    } else {
        ret_val<void> stored = target_container->put_in( put, pk_type, false, this, true );
        if( !stored.success() ) {
            rollback_split();
            return;
        }
        mod_moves( -ccb::domains::character::item_store_cost( *this,  put, container, penalties,
                   base_cost ) );
        i_rem( &put );
    }
    craft_relocated( item_location( *this, target_container ) );
    calc_encumbrance();
}

void Character::store( item_pocket *pocket, item &put, bool penalties, int base_cost )
{
    if( !pocket ) {
        return;
    }

    item_location char_item( *this, &null_item_reference() );
    item_pocket *pkt_best = pocket->best_pocket_in_contents( char_item, put, nullptr, false,
                            false ).second;
    if( !!pkt_best && pocket->better_pocket( *pkt_best, put, true ) ) {
        pocket = pkt_best;
    }
    ret_val<item *> result = pocket->insert_item( put );
    if( !result.success() ) {
        return;
    }
    mod_moves( -std::max( ccb::domains::character::item_store_cost( *this,  put, null_item_reference(),
                          penalties, base_cost ),
                          pocket->obtain_cost( put ) ) );
    i_rem( &put );
    ccb::domains::items::on_pickup( *( result.value() ),  *this );
    craft_relocated( item_location( *this, result.value() ) );
    calc_encumbrance();
}

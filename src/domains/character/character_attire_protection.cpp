#include "domains/character/character_attire.h"
#include "sim/prompts/inventory_prompt_port.h"

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/color.h"
#include <item.h>
#include "domains/items/item_location.h"
#include "domains/systems/ret_val.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <ostream>

#include "domains/character/avatar_action.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/items/item_source.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/fire.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/combat/melee.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/viewer.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/player_control.h"

#include "domains/character/character_attire_split_internal.h"

static const damage_type_id damage_heat( "heat" );
static const efftype_id effect_heating_bionic( "heating_bionic" );
static const efftype_id effect_onfire( "onfire" );
static const flag_id json_flag_HIDDEN( "HIDDEN" );
static const flag_id json_flag_SHAPESHIFTED_ARMOR( "SHAPESHIFTED_ARMOR" );
static const material_id material_wool( "wool" );

int outfit::get_coverage( bodypart_id bp, item::cover_type cover_type ) const
{
    int total_cover = 0;
    for( const item &it : worn ) {
        if( ccb::domains::items::covers( it,  bp ) ) {
            total_cover += ccb::domains::items::get_coverage( it,  bp, cover_type );
        }
    }
    return total_cover;
}

int outfit::coverage_with_flags_exclude( const bodypart_id &bp,
        const std::vector<flag_id> &flags ) const
{
    int coverage = 0;
    for( const item &clothing : worn ) {
        if( ccb::domains::items::covers( clothing,  bp ) ) {
            bool has_flag = false;
            for( const flag_id &flag : flags ) {
                if( clothing.has_flag( flag ) ) {
                    has_flag = true;
                    break;
                }
            }
            if( !has_flag ) {
                coverage += ccb::domains::items::get_coverage( clothing,  bp );
            }
        }
    }
    return coverage;
}

int outfit::sum_filthy_cover( bool ranged, bool melee, bodypart_id bp ) const
{
    int sum_cover = 0;
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) && i.is_filthy() ) {
            if( melee ) {
                sum_cover += ccb::domains::items::get_coverage( i,  bp, item::cover_type::COVER_MELEE );
            } else if( ranged ) {
                sum_cover += ccb::domains::items::get_coverage( i,  bp, item::cover_type::COVER_RANGED );
            } else {
                sum_cover += ccb::domains::items::get_coverage( i,  bp );
            }
        }
    }
    return sum_cover;
}

void outfit::inv_dump( std::vector<item *> &ret )
{
    for( item &i : worn ) {
        if( !i.has_flag( flag_INTEGRATED ) && !i.has_flag( json_flag_SHAPESHIFTED_ARMOR ) ) {
            ret.push_back( &i );
        }
    }
}

void outfit::inv_dump( std::vector<const item *> &ret ) const
{
    for( const item &i : worn ) {
        ret.push_back( &i );
    }
}

bool outfit::covered_with_flag( const flag_id &f, const body_part_set &parts ) const
{
    body_part_set to_cover( parts );

    for( const item &elem : worn ) {
        if( !elem.has_flag( f ) ) {
            continue;
        }

        to_cover.substract_set( ccb::domains::items::get_covered_body_parts( elem ) );

        if( to_cover.none() ) {
            return true;    // Allows early exit.
        }
    }

    return to_cover.none();
}

units::volume outfit::remaining_volume_recursive( const std::function<bool( const item_pocket & )> &
        include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree ) const
{
    units::volume result = 0_ml;
    for( const item &w : worn ) {
        // discarded, currently don't care if a character's entire outfit gets bigger.
        units::volume expansion = 0_ml;
        result += ccb::domains::items::get_remaining_volume_recursive( w,  include_pocket, check_pocket_tree, expansion );
    }
    return result;
}

units::mass outfit::free_weight_capacity() const
{
    units::mass weight_capacity = 0_gram;
    for( const item &w : worn ) {
        weight_capacity += ccb::domains::items::get_remaining_weight_capacity( w );
    }
    return weight_capacity;
}

units::volume outfit::volume_capacity( const std::function<bool( const item_pocket & )>
                                       &include_pocket )
const
{
    units::volume cap = 0_ml;
    for( const item &w : worn ) {
        cap += ccb::domains::items::get_volume_capacity( w,  include_pocket );
    }
    return cap;
}

int outfit::pocket_warmth() const
{
    int warmth = 0;
    for( const item &w : worn ) {
        if( w.has_flag( flag_POCKETS ) ) {
            warmth = std::max( warmth, ccb::domains::items::get_warmth( w ) );
        }
    }
    return warmth;
}

int outfit::hood_warmth() const
{
    int warmth = 0;
    for( const item &w : worn ) {
        if( w.has_flag( flag_HOOD ) ) {
            warmth = std::max( warmth, ccb::domains::items::get_warmth( w ) );
        }
    }
    return warmth;
}

int outfit::collar_warmth() const
{
    int warmth = 0;
    for( const item &w : worn ) {
        if( w.has_flag( flag_COLLAR ) ) {
            warmth = std::max( warmth, ccb::domains::items::get_warmth( w ) );
        }
    }
    return warmth;
}

std::list<item> outfit::use_amount( const itype_id &it, int quantity,
                                    std::list<item> &used, const std::function<bool( const item & )> &filter,
                                    Character &wearer )
{
    for( auto a = worn.begin(); a != worn.end() && quantity > 0; ) {
        if( !craft_reservation::contains_reserved( wearer.world(), *a ) &&
            a->use_amount( it, quantity, used, filter ) ) {
            ccb::domains::items::on_takeoff( *(a),  wearer );
            a = worn.erase( a );
        } else {
            ++a;
        }
    }
    return used;
}

void outfit::add_dependent_item( std::list<item *> &dependent, const item &it )
{
    // Adds dependent worn items recursively
    for( item &wit : worn ) {
        if( &wit == &it || !ccb::domains::items::is_worn_only_with( wit,  it ) ) {
            continue;
        }
        const auto iter = std::find_if( dependent.begin(), dependent.end(),
        [&wit]( const item * dit ) {
            return &wit == dit;
        } );
        if( iter == dependent.end() ) { // Not in the list yet
            add_dependent_item( dependent, wit );
            dependent.push_back( &wit );
        }
    }
}

bool outfit::can_pickVolume( const item &it, const bool ignore_pkt_settings,
                             const bool ignore_non_container_pocket ) const
{
    for( const item &w : worn ) {
        if( ccb::domains::items::can_contain( w,  it, false, false, ignore_pkt_settings, ignore_non_container_pocket
                         ).success() ) {
            return true;
        }
    }
    return false;
}

static void add_overlay_id_or_override( const item &item,
                                        std::vector<std::pair<std::string, std::string>> &overlay_ids )
{
    if( item.has_var( "sprite_override" ) ) {
        overlay_ids.emplace_back( "worn_" + item.get_var( "sprite_override" ),
                                  item.get_var( "sprite_override_variant", "" ) );
    } else {
        const std::string variant = ccb::domains::items::has_itype_variant( item ) ? ccb::domains::items::itype_variant( item ).id : "";
        overlay_ids.emplace_back( "worn_" + item.typeId().str(), variant );
    }
}

void outfit::get_overlay_ids( std::vector<std::pair<std::string, std::string>> &overlay_ids ) const
{
    // TODO: worry about correct order of clothing overlays
    for( const item &worn_item : worn ) {
        if( worn_item.has_flag( json_flag_HIDDEN ) ) {
            continue;
        }
        add_overlay_id_or_override( worn_item, overlay_ids );
        for( const item *ablative : ccb::domains::items::all_ablative_armor( worn_item ) ) {
            add_overlay_id_or_override( *ablative, overlay_ids );
        }
    }
}

std::list<item>::iterator outfit::position_to_wear_new_item( const item &new_item )
{
    // By default we put this item on after the last item on the same or any
    // lower layer. Integrated armor goes under normal armor.
    return std::find_if(
               worn.rbegin(), worn.rend(),
    [&]( const item & w ) {
        if( w.has_flag( flag_INTEGRATED ) == new_item.has_flag( flag_INTEGRATED ) ) {
            return ccb::domains::items::get_layer( w ) <= ccb::domains::items::get_layer( new_item );
        } else {
            return w.has_flag( flag_INTEGRATED );
        }
    }
           ).base();
}

body_part_set outfit::exclusive_flag_coverage( body_part_set bps, const flag_id &flag ) const
{
    for( const item &elem : worn ) {
        if( !elem.has_flag( flag ) ) {
            // Unset the parts covered by this item
            bps.substract_set( ccb::domains::items::get_covered_body_parts( elem ) );
        }
    }
    return bps;
}

item &outfit::front()
{
    return worn.front();
}

void outfit::absorb_damage( Character &guy, damage_unit &elem, bodypart_id bp,
                            std::list<item> &worn_remains, bool &armor_destroyed,
                            const std::optional<sub_bodypart_id> &forced_sbp,
                            bool damage_armor )
{
    cata_assert( guy.world() != nullptr && guy.world()->active_map_context() != nullptr );
    const map &here = guy.world()->current_map();

    sub_bodypart_id sbp;
    sub_bodypart_id secondary_sbp;
    if( forced_sbp ) {
        sbp = *forced_sbp;
    } else if( !bp->sub_parts.empty() ) {
        // if this body part has sub part locations roll one
        sbp = bp->random_sub_part( false );
        // the torso and legs has a second layer of hanging body parts
        secondary_sbp = bp->random_sub_part( true );
    }

    // generate a single roll for determining if hit
    int roll = ccb::sim::random::range( guy.world(),  1, 100 );

    // Only the outermost armor can be set on fire
    bool outermost = true;
    // The worn vector has the innermost item first, so
    // iterate reverse to damage the outermost (last in worn vector) first.
    for( auto iter = worn.rbegin(); iter != worn.rend(); ) {
        item &armor = *iter;

        if( !ccb::domains::items::covers( armor,  bp ) ) {
            ++iter;
            continue;
        }

        const std::string pre_damage_name = armor.tname();
        bool destroy = false;

        // Heat damage can set armor on fire
        // Even though it doesn't cause direct physical damage to it
        // FIXME: Hardcoded damage type
        if( outermost && elem.type == damage_heat && elem.amount >= 1.0f ) {
            // TODO: Different fire intensity values based on damage
            fire_data frd{ 2 };
            destroy = !armor.has_flag( flag_INTEGRATED ) &&
                      ccb::domains::items::burn( armor,  frd, calendar::now( guy.world() ) );
            int fuel = roll_remainder( guy.world(),  frd.fuel_produced );
            if( fuel > 0 ) {
                guy.add_effect( effect_onfire, time_duration::from_turns( fuel + 1 ), bp, false, 0, false,
                                true );
            }
        }

        if( !destroy ) {
            const sub_bodypart_id armor_sbp = sbp;
            // if the armor location has ablative armor apply that first
            if( ccb::domains::items::is_ablative( armor ) ) {
                ccb::domains::character::ablative_armor_absorb( guy,  elem, armor, armor_sbp, roll, damage_armor );
            }

            // if not already destroyed to an armor absorb
            destroy = ccb::domains::character::armor_absorb( guy,  elem, armor, bp, armor_sbp, roll, damage_armor );
            // for the torso we also need to consider if it hits anything hanging off the character or their neck
            if( secondary_sbp != sub_bodypart_id() && !destroy ) {
                destroy = ccb::domains::character::armor_absorb( guy,  elem, armor, bp, secondary_sbp, roll, damage_armor );
            }
        }

        if( destroy ) {
            if( guy.world() != nullptr && guy.world()->player_view() != nullptr &&
                guy.world()->player_view()->sees( here, guy ) ) {
                SCT.add( guy.pos_bub( here ).xy().raw(), direction::NORTH, remove_color_tags( pre_damage_name ),
                         m_neutral, _( "destroyed" ), m_info );
            }
            destroyed_armor_msg( guy, pre_damage_name );
            armor_destroyed = true;
            ccb::domains::items::on_takeoff( armor,  guy );

            item_location loc = item_location( guy, &armor );
            cata::event e = cata::event::make<event_type::character_armor_destroyed>( guy.getID(),
                armor.typeId() );
            if( guy.world() != nullptr && guy.world()->events() != nullptr ) {
                guy.world()->events()->send_with_talker( &guy, &loc, e );
            }
            for( const item *it : armor.all_items_top( pocket_type::CONTAINER ) ) {
                worn_remains.push_back( *it );
            }
            // decltype is the type name of the iterator, note that reverse_iterator::base returns the
            // iterator to the next element, not the one the revers_iterator points to.
            // http://stackoverflow.com/questions/1830158/how-to-call-erase-with-a-reverse-iterator
            iter = decltype( iter )( worn.erase( --iter.base() ) );
        } else {
            ++iter;
            outermost = false;
        }
    }
}

float outfit::damage_resist( const damage_type_id &dt, const bodypart_id &bp,
                             const bool to_self ) const
{
    float ret = 0.0f;
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) ) {
            ret += ccb::domains::items::resist( i,  dt, to_self, bp );
        }
    }
    return ret;
}

int outfit::get_env_resist( bodypart_id bp ) const
{
    int ret = 0;
    for( const item &i : worn ) {
        // Head protection works on eyes too (e.g. baseball cap)
        if( ccb::domains::items::covers( i,  bp ) || ( bp == body_part_eyes && ccb::domains::items::covers( i,  body_part_head ) ) ) {
            ret += ccb::domains::items::get_env_resist( i );
        }
    }
    return ret;
}

std::map<bodypart_id, int> outfit::warmth( const Character &guy ) const
{
    const std::vector<bodypart_id> bodyparts = guy.get_all_body_parts();
    std::map<bodypart_id, int> total_warmth;
    std::vector<std::pair<bodypart_id, int>> item_warmth_by_bodypart;
    item_warmth_by_bodypart.reserve( bodyparts.size() );
    for( const item &clothing : worn ) {
        ccb::domains::items::get_warmth_by_bodypart( clothing,  item_warmth_by_bodypart );
        for( const auto &[bp, item_warmth] : item_warmth_by_bodypart ) {
            if( !guy.has_part( bp ) ) {
                continue;
            }
            double warmth_val = item_warmth;
            // Wool items do not lose their warmth due to being wet.
            // Warmth is reduced by 0 - 66% based on wetness.
            if( !clothing.made_of( material_wool ) ) {
                warmth_val *= 1.0 - 0.66 * guy.get_part_wetness_percentage( bp );
            }

            total_warmth[bp] += static_cast<int>( warmth_val );
        }
    }
    for( const bodypart_id &bp : bodyparts ) {
        total_warmth[bp] += guy.get_effect_int( effect_heating_bionic, bp );
    }
    return total_warmth;
}

std::map<bodypart_id, int> outfit::wind_resistance( const Character &guy ) const
{
    const std::vector<bodypart_id> bodyparts = guy.get_all_body_parts();
    std::vector<float> exposed_by_bodypart( bodyparts.size(), 1.0f );
    for( const item &clothing : worn ) {
        const body_part_set covered_bodyparts = ccb::domains::items::get_covered_body_parts( clothing );
        // Burnt-out smoking items can remain worn without covering any body part.
        if( covered_bodyparts.none() ) {
            continue;
        }
        const int penalty = 100 - ccb::domains::items::wind_resist( clothing );
        for( std::size_t i = 0; i < bodyparts.size(); ++i ) {
            const bodypart_id &bp = bodyparts[i];
            if( !covered_bodyparts.test( bp.id() ) ) {
                continue;
            }
            const int coverage = std::max( 0, ccb::domains::items::get_coverage( clothing,  bp ) - penalty );
            exposed_by_bodypart[i] *= 1.0f - static_cast<float>( coverage ) / 100.0f;
        }
    }
    std::map<bodypart_id, int> ret;
    for( std::size_t i = 0; i < bodyparts.size(); ++i ) {
        ret[bodyparts[i]] = static_cast<int>( 100 - exposed_by_bodypart[i] * 100 );
    }
    return ret;
}

std::unordered_set<bodypart_id> outfit::where_discomfort( const Character &guy ) const
{
    // get all rigid body parts to begin with
    std::unordered_set<sub_bodypart_id> covered_sbps;
    std::unordered_set<bodypart_id> uncomfortable_bps;

    for( const item &i : worn ) {
        // check each sublimb individually
        for( const sub_bodypart_id &sbp : ccb::domains::items::get_covered_sub_body_parts( i ) ) {
            if( ccb::domains::items::is_bp_comfortable( i,  sbp ) ) {
                covered_sbps.insert( sbp );
            }
            // if the bp is uncomfortable and has yet to display as covered with something comfortable then it should cause discomfort
            // note anything selectively rigid reasonably can be assumed to support itself so we don't need to worry about this
            // items must also be somewhat heavy in order to cause discomfort
            if( !ccb::domains::items::is_bp_rigid_selective( i,  sbp ) && !ccb::domains::items::is_bp_comfortable( i,  sbp ) &&
                i.weight() > units::from_gram( 250 ) ) {

                // need to go through each locations under location to check if it's covered, since secondary locations can cover multiple underlying locations
                for( const sub_bodypart_str_id &under_sbp : sbp->locations_under ) {
                    if( covered_sbps.count( under_sbp ) != 1 && ccb::domains::character::has_sub_bodypart( guy,  sbp ) ) {
                        guy.add_msg_if_player(
                            string_format( _( "<color_c_red>The %s rubs uncomfortably against your unpadded %s.</color>" ),
                                           i.display_name(), under_sbp->name ) );
                        uncomfortable_bps.insert( sbp->parent );
                    }
                }
            }
        }
    }

    return uncomfortable_bps;
}

void outfit::fire_options( Character &guy, std::vector<std::string> &options,
                           std::vector<std::function<void()>> &actions )
{
    for( item &clothing : worn ) {
        std::vector<item *> guns = clothing.items_with( []( const item & it ) {
            return it.is_gun();
        } );

        if( !guns.empty() && clothing.type->can_use( "holster" ) ) {
            //~ draw (first) gun contained in holster
            //~ %1$s: weapon name, %2$s: container name, %3$d: remaining ammo count
            options.push_back( string_format( pgettext( "holster", "%1$s from %2$s (%3$d)" ),
                                              guns.front()->tname(),
                                              clothing.type_name(),
                                              guns.front()->ammo_remaining( ) ) );

            actions.emplace_back( [&] { guy.invoke_item( &clothing, "holster" ); } );

        } else if( clothing.is_gun() && ccb::domains::items::gunmod_find_by_flag( clothing,  flag_BELTED ) ) {
            // wield item currently worn using shoulder strap
            options.push_back( clothing.display_name() );
            actions.emplace_back( [&] { guy.wield( clothing ); } );
        }
    }
}

void outfit::insert_item_at_index( const item &clothing, int index )
{
    if( static_cast<size_t>( index ) >= worn.size() || index == INT_MIN ) {
        index = worn.size() - 1;
    }
    auto it = worn.begin();
    std::advance( it, index );
    worn.insert( it, clothing );
}

units::length outfit::max_single_item_length() const
{
    units::length ret = 0_mm;
    for( const item &worn_it : worn ) {
        units::length candidate = ccb::domains::items::max_containable_length( worn_it );
        if( candidate > ret ) {
            ret = candidate;
        }
    }
    return ret;
}

units::volume outfit::max_single_item_volume() const
{
    units::volume ret = 0_ml;
    for( const item &worn_it : worn ) {
        units::volume candidate = ccb::domains::items::max_containable_volume( worn_it );
        if( candidate > ret ) {
            ret = candidate;
        }
    }
    return ret;
}

void outfit::best_pocket( Character &guy, const item &it, const item *avoid,
                          std::pair<item_location, item_pocket *> &current_best, bool ignore_settings )
{
    for( item &worn_it : worn ) {
        if( &worn_it == &it || &worn_it == avoid ) {
            continue;
        }
        if( attire_is_stackable_container_with_contents( worn_it ) ) {
            continue;
        }
        item_location loc( guy, &worn_it );
        std::pair<item_location, item_pocket *> internal_pocket =
            ccb::domains::items::best_pocket( worn_it,  it, loc, avoid, false, ignore_settings );
        if( internal_pocket.second != nullptr &&
            ( current_best.second == nullptr ||
              current_best.second->better_pocket( *internal_pocket.second, it ) ) ) {
            current_best = internal_pocket;
        }
    }
}

void outfit::overflow( Character &guy )
{
    cata_assert( guy.world() != nullptr && guy.world()->active_map_context() != nullptr );
    map &here = guy.world()->current_map();

    for( item_location &clothing : top_items_loc( guy ) ) {
        clothing.overflow( here );
    }
}

int outfit::worn_guns() const
{
    int ret = 0;
    for( const item &clothing : worn ) {
        // true bool casts to 1, false to 0
        ret += clothing.is_gun();
    }
    return ret;
}

void outfit::set_fitted()
{
    for( item &clothing : worn ) {
        if( clothing.has_flag( flag_VARSIZE ) ) {
            clothing.set_flag( flag_FIT );
        }
    }
}

void outfit::on_takeoff( Character &guy )
{
    for( item &it : worn ) {
        ccb::domains::items::on_takeoff( it,  guy );
    }
}

void outfit::on_item_wear( Character &guy )
{
    for( item &clothing : worn ) {
        if( clothing.relic_data && clothing.type->relic_data ) {
            clothing.relic_data = clothing.type->relic_data;
        }
        ccb::domains::character::on_item_wear( guy,  clothing );
    }
}

std::vector<item> outfit::available_pockets() const
{
    std::vector<item> avail_pockets;
    for( const item &clothing : worn ) {
        if( clothing.is_container() || ccb::domains::items::is_holster( clothing ) ) {
            avail_pockets.push_back( clothing );
        }
    }
    return avail_pockets;
}

item *outfit::best_shield()
{
    int best_val = 0;
    item *ret = nullptr;
    for( item &shield : worn ) {
        const int block = melee::blocking_ability( shield );
        if( shield.has_flag( flag_BLOCK_WHILE_WORN ) && block >= best_val ) {
            best_val = block;
            ret = &shield;
        }
    }
    return ret;
}

item *outfit::current_unarmed_weapon( const sub_bodypart_str_id &contact_area )
{
    item *cur_weapon = &null_item_reference();
    for( item &worn_item : worn ) {
        bool covers = ccb::domains::items::covers( worn_item,  contact_area );
        // Uses enum layer_level to make distinction for top layer.
        if( covers ) {
            if( cur_weapon->is_null() || ( ccb::domains::items::get_layer( worn_item ) >= ccb::domains::items::get_layer( *(cur_weapon) ) ) ) {
                cur_weapon = &worn_item;
            }
        }
    }
    return cur_weapon;
}

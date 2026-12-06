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

void outfit::prepare_bodymap_info( bodygraph_info &info, const bodypart_id &bp,
                                   const std::set<sub_bodypart_id> &sub_parts, const Character &person ) const
{
    std::map<sub_bodypart_id, resistances> best_cases;
    std::map<sub_bodypart_id, resistances> median_cases;
    std::map<sub_bodypart_id, resistances> worst_cases;

    // general body part stats
    info.part_hp_cur = person.get_part_hp_cur( bp );
    info.part_hp_max = person.get_part_hp_max( bp );
    info.avg_env_protection = person.get_env_resist( bp );
    info.wetness = person.get_part_wetness_percentage( bp );
    info.temperature = { units::to_legacy_bodypart_temp( person.get_part_temp_conv( bp ) ), display::bodytemp_color( person, bp ) };
    std::pair<std::string, nc_color> tmp_approx = display::temp_text_color( person, bp.id() );
    info.temp_approx = colorize( tmp_approx.first, tmp_approx.second );
    info.parent_bp_name = uppercase_first_letter( bp->name.translated() );

    // body part effects
    for( const effect &eff : person.get_effects() ) {
        if( eff.get_bp() == bp ) {
            info.effects.emplace_back( eff );
        }
    }

    // go through every item and see how it handles these part(s) of the character
    for( const item &armor : worn ) {
        // check if it covers the part
        // FIXME: item::covers( const sub_bodypart_id & ) always
        // returns true if there is no sub_data (ex: hairpin),
        // so use item::get_covered_sub_body_parts() instead
        bool covered = false;
        if( sub_parts.empty() || sub_parts.size() > 1 ) {
            covered = ccb::domains::items::covers( armor,  bp );
        } else {
            info.specific_sublimb = true;
            const std::vector<sub_bodypart_id> splist = ccb::domains::items::get_covered_sub_body_parts( armor );
            if( std::find( splist.begin(), splist.end(), *sub_parts.begin() ) != splist.end() ) {
                covered = true;
            }
        }
        if( !covered ) {
            // some clothing flags provide warmth without providing coverage or encumbrance
            // these are included in the worn list so that players aren't confused about why body parts are warm
            // but not included in the later coverage and encumbrance calculations
            if( ( bp == body_part_hand_l || bp == body_part_hand_r ) && armor.has_flag( flag_POCKETS ) &&
                ccb::domains::character::can_use_pockets( person ) ) {
                //~ name of a clothing/armor item, indicating it has pockets providing hand warmth
                info.worn_names.push_back( string_format( _( "%s (pockets)" ), armor.tname() ) );
            }
            if( bp == body_part_head && armor.has_flag( flag_HOOD ) && ccb::domains::character::can_use_hood( person ) ) {
                //~ name of a clothing/armor item, indicating it has a hood providing head warmth
                info.worn_names.push_back( string_format( _( "%s (hood)" ), armor.tname() ) );
            }
            if( bp == body_part_mouth && armor.has_flag( flag_COLLAR ) && ccb::domains::character::can_use_collar( person ) ) {
                // collars don't cover or encumber, but do conditionally provide warmth
                //~ name of a clothing/armor item, indicating it has a collar providing mouth warmth
                info.worn_names.push_back( string_format( _( "%s (collar)" ), armor.tname() ) );
            }

            continue;
        }

        info.worn_names.push_back( armor.tname() );

        info.total_encumbrance += ccb::domains::items::get_encumber( armor,  person, bp );

        // need to average the coverage on each sub part based on size
        int temp_coverage = 0;
        if( sub_parts.size() == 1 ) {
            temp_coverage = ccb::domains::items::get_coverage( armor,  *sub_parts.begin() );
        } else {
            // bp armor already has averaged coverage
            temp_coverage = ccb::domains::items::get_coverage( armor,  bp );
        }
        info.avg_coverage += temp_coverage;

        // need to do each sub part separately and then average them if need be
        for( const sub_bodypart_id &sbp : sub_parts ) {
            int coverage = ccb::domains::items::get_coverage( armor,  sbp );

            // get worst case armor protection
            // if it doesn't 100% cover it may not protect you
            if( coverage == 100 ) {
                worst_cases[sbp] += resistances( armor, false, 99, sbp );
            }

            // get median case armor protection
            // if it doesn't at least 50% cover it may not protect you
            if( coverage >= 50 ) {
                median_cases[sbp] += resistances( armor, false, 50, sbp );
            }

            // get best case armor protection
            best_cases[sbp] += resistances( armor, false, 0, sbp );
        }

    }

    // need to average the protection values on each sublimb for full limbs
    if( sub_parts.size() == 1 ) {
        info.worst_case += worst_cases[*sub_parts.begin()];
        info.median_case += median_cases[*sub_parts.begin()];
        info.best_case += best_cases[*sub_parts.begin()];
    } else {
        for( const sub_bodypart_id &sbp : sub_parts ) {
            float scale_factor = static_cast<float>( sbp->max_coverage ) / 100.0f;
            info.worst_case += worst_cases[sbp] * scale_factor;
            info.median_case += median_cases[sbp] * scale_factor;
            info.best_case += best_cases[sbp] * scale_factor;
        }
    }

    // finally average the at this point cumulative average coverage by the number of articles
    if( !info.worn_names.empty() ) {
        info.avg_coverage = info.avg_coverage / info.worn_names.size();
    }
}

void outfit::bodypart_exposure( std::map<bodypart_id, float> &bp_exposure,
                                const std::vector<bodypart_id> &all_body_parts ) const
{
    for( const item &it : worn ) {
        // What body parts does this item cover?
        body_part_set covered = ccb::domains::items::get_covered_body_parts( it );
        for( const bodypart_id &bp : all_body_parts ) {
            if( !covered.test( bp.id() ) ) {
                continue;
            }
            float part_exposure = ( 100 - ccb::domains::items::get_coverage( it,  bp ) ) / 100.0f;
            // Coverage multiplies, so two layers with 50% coverage will together give 75%
            bp_exposure[bp] *= part_exposure;
        }
    }
}

static bool is_empty_stackable_container_stack( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 1 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *(loc) );
}

static bool is_empty_stackable_container( const item_location &loc )
{
    return loc && loc->count_by_charges() && loc->charges > 0 &&
           loc->is_container() && ccb::domains::items::container_type_pockets_empty( *(loc) );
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

static int fill_empty_stackable_containers( item_location loc, const item &newit,
        const int amount, Character &guy, const bool unseal_pockets, const bool allow_sealed,
        const bool ignore_settings, const bool into_bottom, const bool allow_nested )
{
    int total_added = 0;
    while( is_empty_stackable_container( loc ) && amount > total_added ) {
        item contained_copy( newit );
        if( contained_copy.count_by_charges() ) {
            contained_copy.charges = 1;
        }
        ret_val<void> can_contain = ccb::domains::items::can_contain( *(loc),  contained_copy, false, false,
                                    ignore_settings, false, item_location(), 10000000_ml, allow_nested );
        if( !can_contain.success() ) {
            break;
        }
        ret_val<int> max_parent_charges = loc.max_charges_by_parent_recursive( newit );
        if( !max_parent_charges.success() ) {
            break;
        }
        const int charges_to_insert = std::min( amount - total_added,
                                                max_parent_charges.value() );
        if( charges_to_insert <= 0 ) {
            break;
        }
        item_location target = single_container_from_stack( loc );
        if( !target ) {
            break;
        }
        const int added = ccb::domains::items::fill_with( *(target),  newit, charges_to_insert, unseal_pockets,
                                             allow_sealed, ignore_settings, into_bottom, allow_nested, &guy );
        if( added <= 0 ) {
            break;
        }
        total_added += added;
    }
    return total_added;
}

void outfit::pickup_stash( Character &guy, const item &newit, int &remaining_charges,
                           bool ignore_pkt_settings )
{
    for( item &i : worn ) {
        if( remaining_charges == 0 ) {
            break;
        }
        if( attire_is_stackable_container_with_contents( i ) ) {
            continue;
        }
        item_location loc( guy, &i );
        if( is_empty_stackable_container( loc ) ) {
            const int used_charges = fill_empty_stackable_containers( loc, newit, remaining_charges,
                                     guy, false, false, ignore_pkt_settings, false, true );
            remaining_charges -= used_charges;
        } else if( ccb::domains::items::can_contain_partial( i,  newit ).success() ) {
            const int used_charges =
                ccb::domains::items::fill_with( i,  newit, remaining_charges, false, false, ignore_pkt_settings );
            remaining_charges -= used_charges;
        }
    }
}

static std::vector<pocket_data_with_parent> get_child_pocket_with_parent(
    const item_pocket *pocket, const item_location &it, const int nested_level,
    const std::function<bool( const item_pocket * )> &filter = return_true<const item_pocket *> )
{
    std::vector<pocket_data_with_parent> ret;
    if( pocket != nullptr ) {
        pocket_data_with_parent pocket_data = { pocket, item_location( it ), nested_level };
        if( filter( pocket_data.pocket_ptr ) ) {
            ret.emplace_back( pocket_data );
        }

        for( const item *contained : pocket->all_items_top() ) {
            const item_location poc_loc = item_location( it, const_cast<item *>( contained ) );
            for( const item_pocket *pocket_nest : ccb::domains::items::get_container_pockets( *(contained) ) ) {
                std::vector<pocket_data_with_parent> child =
                    get_child_pocket_with_parent( pocket_nest, poc_loc, nested_level + 1, filter );
                ret.insert( ret.end(), child.begin(), child.end() );
            }
        }
    }
    return ret;
}

using pocket_with_constraint = std::pair<const item_pocket *, pocket_constraint>;

static std::vector<pocket_with_constraint> get_all_pockets_with_constraints_recursive(
    const item_pocket *pocket,
    const std::function<bool( const item_pocket & )> &include_pocket,
    const std::function<bool( const item_pocket & )> &check_pocket_tree )
{
    std::vector<pocket_with_constraint> pwcs;
    if( include_pocket( *pocket ) ) {
        pwcs.emplace_back( pocket, pocket_constraint( pocket ) );
    }
    for( const item *contained : pocket->all_items_top() ) {
        for( const item_pocket *inner_pocket : ccb::domains::items::get_pockets( *(contained),  check_pocket_tree ) ) {
            std::vector<pocket_with_constraint> children = get_all_pockets_with_constraints_recursive(
                        inner_pocket,
                        include_pocket,
                        check_pocket_tree
                    );
            for( auto &c : children ) {
                c.second.constrain_by( pocket );
            }
            pwcs.insert( pwcs.end(), children.begin(), children.end() );
        }
    }
    return pwcs;
}

static void get_all_pockets_with_constraints_in_loc_recursive( const item_location &loc,
        const std::function<bool( const item_pocket & )> &include_pocket,
        const std::function<bool( const item_pocket & )> &check_pocket_tree,
        std::vector<pocket_with_constraint> &insert_in )
{
    for( const item_pocket *pocket : ccb::domains::items::get_pockets( *(loc),  check_pocket_tree ) ) {
        std::vector<pocket_with_constraint> children = get_all_pockets_with_constraints_recursive( pocket,
                include_pocket, check_pocket_tree );
        insert_in.insert( insert_in.end(), children.begin(), children.end() );
    }
}

std::vector<pocket_with_constraint> ccb::domains::character::get_all_pockets_with_constraints( Character &char_self, 
    const std::function<bool( const item_pocket & )> &include_pocket,
    const std::function<bool( const item_pocket & )> &check_pocket_tree
)
{
    std::vector<pocket_with_constraint> ret;
    item_location carried_item = char_self.get_wielded_item();
    if( carried_item != item_location::nowhere ) {
        get_all_pockets_with_constraints_in_loc_recursive( carried_item, include_pocket, check_pocket_tree,
                ret );
    }
    for( item_location &worn_loc : ccb::domains::character::top_items_loc( char_self ) ) {
        if( worn_loc != item_location::nowhere ) {
            get_all_pockets_with_constraints_in_loc_recursive( worn_loc, include_pocket, check_pocket_tree,
                    ret );
        }
    }
    return ret;
}

std::vector<pocket_data_with_parent> ccb::domains::character::get_all_pocket_with_parent( Character &char_self, 
    const std::function<bool( const item_pocket * )> &filter,
    const std::function<bool( const pocket_data_with_parent &a, const pocket_data_with_parent &b )>
    *sort_func )
{
    std::vector<pocket_data_with_parent> ret;
    const auto sort_pockets_func = [ sort_func ]
    ( const pocket_data_with_parent & l, const pocket_data_with_parent & r ) {
        const auto sort_pockets = *sort_func;
        return sort_pockets( l, r );
    };

    std::list<item_location> locs;
    item_location carried_item = char_self.get_wielded_item();
    if( carried_item != item_location::nowhere ) {
        locs.emplace_back( carried_item );
    }
    for( item_location &worn_loc : ccb::domains::character::top_items_loc( char_self  ) ) {
        if( worn_loc != item_location::nowhere ) {
            locs.emplace_back( worn_loc );
        }
    }

    for( item_location &loc : locs ) {
        if( attire_is_stackable_container_with_contents( *loc ) ) {
            continue;
        }
        for( const item_pocket *pocket : ccb::domains::items::get_container_pockets( *(loc) ) ) {
            std::vector<pocket_data_with_parent> child =
                get_child_pocket_with_parent( pocket, loc, 0, filter );
            ret.insert( ret.end(), child.begin(), child.end() );
        }
    }
    if( sort_func ) {
        std::sort( ret.begin(), ret.end(), sort_pockets_func );
    }
    return ret;
}

static std::optional<size_t> container_pocket_index( const item_location &loc,
        const item_pocket *pocket )
{
    if( !loc || pocket == nullptr ) {
        return std::nullopt;
    }
    const std::vector<const item_pocket *> pockets = ccb::domains::items::get_container_pockets( *(loc) );
    for( size_t index = 0; index < pockets.size(); index++ ) {
        if( pockets[index] == pocket ) {
            return index;
        }
    }
    return std::nullopt;
}

static item_pocket *pocket_for_fill_target( const pocket_data_with_parent &pocket_data,
        item_location &parent )
{
    item_pocket *pocket = const_cast<item_pocket *>( pocket_data.pocket_ptr );
    parent = pocket_data.parent;
    if( !is_empty_stackable_container_stack( parent ) ) {
        return pocket;
    }

    std::optional<size_t> pocket_index = container_pocket_index( parent, pocket );
    if( !pocket_index ) {
        return nullptr;
    }
    item_location split = parent.split_stack( 1 );
    if( !split ) {
        return nullptr;
    }
    std::vector<item_pocket *> split_pockets = ccb::domains::items::get_container_pockets( *(split) );
    if( *pocket_index >= split_pockets.size() ) {
        return nullptr;
    }
    parent = split;
    return split_pockets[*pocket_index];
}

void outfit::add_stash( Character &guy, const item &newit, int &remaining_charges,
                        bool ignore_pkt_settings )
{
    guy.invalidate_weight_carried_cache();
    if( ignore_pkt_settings ) {
        // Crawl all pockets regardless of priority
        // Crawl First : wielded item
        item_location carried_item = guy.get_wielded_item();
        if( carried_item && !ccb::domains::items::has_pocket_type( *(carried_item),  pocket_type::MAGAZINE ) &&
            attire_is_stackable_container_with_contents( *carried_item ) ) {
            // Stackable container stacks with contents should not collect contents while wielded.
        } else if( carried_item && !ccb::domains::items::has_pocket_type( *(carried_item),  pocket_type::MAGAZINE ) &&
                   is_empty_stackable_container( carried_item ) ) {
            int used_charges = fill_empty_stackable_containers( carried_item, newit, remaining_charges,
                               guy, /*unseal_pockets=*/false, /*allow_sealed=*/false, /*ignore_settings=*/false,
                               /*into_bottom*/false, /*allow_nested*/true );
            remaining_charges -= used_charges;
        } else if( carried_item && !ccb::domains::items::has_pocket_type( *(carried_item),  pocket_type::MAGAZINE ) &&
                   ccb::domains::items::can_contain_partial( *(carried_item),  newit ).success() ) {
            int used_charges = ccb::domains::items::fill_with( *(carried_item),  newit, remaining_charges,
                               /*unseal_pockets=*/false, /*allow_sealed=*/false, /*ignore_settings=*/false,
                               /*into_bottom*/false, /*allow_nested*/true, &guy );
            remaining_charges -= used_charges;
        }
        // Crawl Next : worn items
        pickup_stash( guy, newit, remaining_charges, ignore_pkt_settings );
    } else {
        //item copy for test can contain
        item temp_it = item( newit );
        temp_it.charges = 1;

        // Collect all pockets
        std::vector<pocket_data_with_parent> pockets_with_parent;
        auto const pocket_filter = [&temp_it]( item_pocket const * pck ) {
            return pck->can_contain( temp_it ).success();
        };
        const std::function<bool( const pocket_data_with_parent &a, const pocket_data_with_parent &b )>
        &sort_f = [&temp_it]( const pocket_data_with_parent & a, const pocket_data_with_parent & b ) {
            return b.pocket_ptr->better_pocket( *a.pocket_ptr, temp_it, false );
        };
        pockets_with_parent = ccb::domains::character::get_all_pocket_with_parent( guy,  pocket_filter, &sort_f );

        const int amount = remaining_charges;
        int num_contained = 0;
        for( const pocket_data_with_parent &pocket_data_ptr : pockets_with_parent ) {
            while( amount > num_contained && remaining_charges > 0 ) {
                item_location parent_data;
                int filled_count = 0;
                item_pocket *pocke = const_cast<item_pocket *>( pocket_data_ptr.pocket_ptr );
                parent_data = pocket_data_ptr.parent;
                if( pocke == nullptr ) {
                    break;
                }
                int max_contain_value = pocke->remaining_capacity_for_item( newit );

                if( parent_data && parent_data.has_parent() ) {
                    if( parent_data.parents_can_contain_recursive( &temp_it ).success() ) {
                        max_contain_value = parent_data.max_charges_by_parent_recursive( temp_it ).value();
                    } else {
                        max_contain_value = 0;
                    }
                }
                const int charges = std::min( max_contain_value, remaining_charges ) ;
                if( charges <= 0 ) {
                    break;
                }
                pocke = pocket_for_fill_target( pocket_data_ptr, parent_data );
                if( pocke == nullptr ) {
                    break;
                }
                filled_count = pocke->fill_with( newit, guy, charges, false, false );
                if( filled_count <= 0 ) {
                    break;
                }
                num_contained += filled_count;
                remaining_charges -= filled_count;
                if( !is_empty_stackable_container( pocket_data_ptr.parent ) ) {
                    break;
                }
            }
        }
    }
}

void outfit::write_text_memorial( std::ostream &file, const std::string &indent,
                                  const char *eol ) const
{
    for( const item &elem : worn ) {
        const item &next_item = elem;
        file << indent << next_item.invlet << " - " << next_item.tname( 1, false );
        if( next_item.charges > 0 ) {
            file << " (" << next_item.charges << ")";
        }
        file << eol;
    }
}

bool outfit::hands_conductive() const
{
    for( const item &i : worn ) {
        if( !ccb::domains::items::conductive( i )
            && ( ( ccb::domains::items::get_coverage( i,  bodypart_id( "hand_l" ) ) >= 95 ) ||
                 ccb::domains::items::get_coverage( i,  bodypart_id( "hand_r" ) ) >= 95 ) ) {
            return false;
        }
    }
    return true;
}

item_location outfit::first_item_covering_bp( Character &guy, bodypart_id bp )
{
    for( item &clothing : worn ) {
        if( ccb::domains::items::covers( clothing,  bp ) ) {
            return item_location( guy, &clothing );
        }
    }
    return item_location{};
}

std::optional<int> outfit::get_item_position( const item &it ) const
{
    int pos = 0;
    for( const item &clothing : worn ) {
        if( clothing.has_item( it ) ) {
            return pos;
        }
        pos++;
    }
    return std::nullopt;
}

const item &outfit::i_at( int position ) const
{
    if( static_cast<size_t>( position ) < worn.size() ) {
        auto iter = worn.begin();
        std::advance( iter, position );
        return *iter;
    } else {
        return null_item_reference();
    }
}

std::string outfit::get_armor_display( bodypart_id bp ) const
{
    for( auto it = worn.rbegin(); it != worn.rend(); ++it ) {
        if( ccb::domains::items::covers( *(it),  bp ) ) {
            return it->tname( 1 );
        }
    }
    return "-";
}

void outfit::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "worn", worn );
    json.end_object();
}

void outfit::deserialize( const JsonObject &jo )
{
    jo.read( "worn", worn );
}

int outfit::clatter_sound( const ccb::sim::WorldRuntime *world ) const
{
    int max_volume = 0;
    for( const item &i : worn ) {
        // if the item has noise making pockets we should check if they have clatered
        if( ccb::domains::items::has_noisy_pockets( i ) ) {
            for( const item_pocket *pocket : ccb::domains::items::get_container_pockets( i ) ) {
                int noise_chance = pocket->get_pocket_data()->activity_noise.chance;
                int volume = pocket->get_pocket_data()->activity_noise.volume;
                if( noise_chance > 0 && !pocket->empty() ) {
                    // if this pocket causes more volume and it triggers noise
                    if( volume > max_volume && ccb::sim::random::range( world,  1, 100 ) < noise_chance ) {
                        max_volume = volume;
                    }
                }
            }
        }
    }
    return std::round( max_volume );
}

float outfit::clothing_wetness_mult( const bodypart_id &bp, bool permeability_check ) const
{
    float clothing_mult = 1.0;
    for( const item &i : worn ) {
        if( ccb::domains::items::covers( i,  bp ) ) {
            const float item_coverage = static_cast<float>( ccb::domains::items::get_coverage( i,  bp ) ) / 100;
            const float item_breathability = static_cast<float>( ccb::domains::items::breathability( i,  bp ) ) / 100;

            // breathability of naked skin + breathability of item
            const float breathability = ( 1.0 - item_coverage ) + item_coverage * item_breathability;

            clothing_mult = std::min( clothing_mult, breathability );
        }
    }

    // Skip this part if we're checking for permeability
    // and not dealing with sweat
    if( !permeability_check ) {
        // always some evaporation even if completely covered
        // doesn't handle things that would be "air tight"
        clothing_mult = std::max( clothing_mult, .1f );
    }
    return clothing_mult;
}

std::vector<item_pocket *> outfit::grab_drop_pockets()
{
    std::vector<item_pocket *> pd;
    for( item &i : worn ) {
        if( ccb::domains::items::has_ripoff_pockets( i ) ) {
            for( item_pocket *pocket : ccb::domains::items::get_container_pockets( i ) ) {
                if( pocket->get_pocket_data()->ripoff > 0 && !pocket->empty() ) {
                    pd.push_back( pocket );
                }
            }
        }
    }
    return pd;
}

std::vector<item_pocket *> outfit::grab_drop_pockets( const bodypart_id &bp )
{
    std::vector<item_pocket *> pd;
    for( item &i : worn ) {
        // Check if we wear it on the grabbed limb in the first place
        if( !is_wearing_on_bp( i.typeId(), bp ) ) {
            continue;
        }
        if( ccb::domains::items::has_ripoff_pockets( i ) ) {
            for( item_pocket *pocket : ccb::domains::items::get_container_pockets( i ) ) {
                if( pocket->get_pocket_data()->ripoff > 0 && !pocket->empty() ) {
                    pd.push_back( pocket );
                }
            }
        }
    }
    return pd;
}

void outfit::organize_items_menu( Character &guy )
{
    ccb::sim::prompts::pocket_management_menu( _( "Inventory Organization" ), top_items_loc( guy ) );
}

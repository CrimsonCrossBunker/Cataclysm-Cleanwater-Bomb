#include "item_sub_internal.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

using namespace ccb::internal::item_sub_split;

item_contents::item_contents( const std::vector<pocket_data> &pockets )
{

    for( const pocket_data &data : pockets ) {
        contents.emplace_back( &data );
    }
}

bool item_contents::empty_with_no_mods() const
{
    return contents.empty() ||
    std::all_of( contents.begin(), contents.end(), []( const item_pocket & p ) {
        return p.is_default_state();
    } );
}

bool item_contents::empty() const
{
    if( contents.empty() ) {
        return true;
    }
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MOD ) ) {
            // item mods aren't really contents per se
            continue;
        }
        if( !pocket.empty() ) {
            return false;
        }
    }
    return true;
}

bool item_contents::empty_container() const
{
    if( contents.empty() ) {
        return true;
    }
    for( const item_pocket &pocket : contents ) {
        if( !pocket.is_type( pocket_type::CONTAINER ) ) {
            continue;
        }
        if( !pocket.empty() ) {
            return false;
        }
    }
    return true;
}

bool item_contents::full( bool allow_bucket ) const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER )
            && !pocket.full( allow_bucket ) ) {
            return false;
        }
    }
    return true;
}

bool item_contents::is_magazine_full() const
{
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::MAGAZINE )
            && pocket.full( false ) ) {
            return true;
        }
    }
    return false;
}

bool item_contents::bigger_on_the_inside( const units::volume &container_volume ) const
{
    units::volume min_logical_volume = 0_ml;
    for( const item_pocket &pocket : contents ) {
        if( pocket.is_type( pocket_type::CONTAINER ) ) {
            if( pocket.rigid() ) {
                min_logical_volume += pocket.volume_capacity();
            } else {
                min_logical_volume += pocket.magazine_well();
            }
        }
    }
    return container_volume < min_logical_volume;
}

size_t item_contents::size() const
{
    return contents.size();
}

void item_contents::read_mods( item_contents &read_input )
{
    for( item_pocket &pocket : read_input.contents ) {
        if( pocket.saved_type() == pocket_type::MOD ) {
            for( item_pocket &mod_pocket : contents ) {
                if( mod_pocket.is_type( pocket_type::MOD ) ) {
                    mod_pocket.settings = pocket.settings;
                    break;
                }
            }
            for( item &it : pocket.edit_contents() ) {
                if( it.is_gunmod() || ccb::domains::items::is_toolmod( it ) ) {
                    insert_item( std::move( it ), pocket_type::MOD );
                } else {
                    debugmsg( "Non-mod %s in MOD pocket!", it.tname() );
                    insert_item( std::move( it ), pocket_type::MIGRATION );
                }
            }
            pocket.clear_items();
        }
    }
}

void item_contents::combine( const item_contents &read_input, const bool convert,
                             const bool into_bottom, bool restack_charges, bool ignore_contents )
{
    item_contents copied_input( read_input );
    combine( std::move( copied_input ), convert, into_bottom, restack_charges, ignore_contents );
}

static void process_mismatched_pockets(
    item_contents &self,
    const std::vector<item_pocket *> &mismatched_pockets,
    std::vector<item> &uninserted_items,
    const bool convert,
    const bool ignore_contents,
    const bool restack_charges,
    const std::function<bool( item & )> &migrate_integral_ammo )
{
    for( item_pocket *pocket : mismatched_pockets ) {
        const pocket_type mismatched_type = convert ? pocket->get_pocket_data()->type :
                                            pocket->saved_type();
        // Item definitions can remove integral magazines or magazine wells between
        // saves (for example, gas masks converted to SCBA).  Preserve their old
        // contents for overflow instead of treating the missing slot as an error.
        if( !convert && ( mismatched_type == pocket_type::MAGAZINE ||
                          mismatched_type == pocket_type::MAGAZINE_WELL ) &&
            !self.has_pocket_type( mismatched_type ) ) {
            for( item &it : pocket->edit_contents() ) {
                // Integral battery charge cannot be dropped as an item.  If the
                // item now uses detachable magazines, retain it in a fitting one.
                if( mismatched_type == pocket_type::MAGAZINE && migrate_integral_ammo( it ) ) {
                    continue;
                }
                uninserted_items.push_back( std::move( it ) );
            }
            pocket->clear_items();
            continue;
        }
        for( item &it : pocket->edit_contents() ) {
            const ret_val<item *> inserted = self.insert_item( std::move( it ), mismatched_type,
                                             ignore_contents, false, restack_charges );
            if( !inserted.success() ) {
                // Failed pocket lookup or containment leaves the item available for migration.
                // NOLINTNEXTLINE(bugprone-use-after-move)
                uninserted_items.push_back( std::move( it ) );
                DebugLog( D_WARNING, D_GAME ) << "Preserving item " <<
                                              uninserted_items.back().typeId().str() <<
                                              " in a migration pocket: " << inserted.str();
            }
        }
        pocket->clear_items();
    }
}

namespace
{

bool migrate_integral_ammo_into_wells( std::list<item_pocket> &contents, item &ammo,
                                       const bool restack_charges )
{
    for( item_pocket &well : contents ) {
        if( !well.is_type( pocket_type::MAGAZINE_WELL ) ) {
            continue;
        }
        if( !well.empty() ) {
            // A failed containment check leaves ammo intact for the next well.
            // NOLINTNEXTLINE(bugprone-use-after-move)
            if( well.front().get_contents().insert_item( std::move( ammo ), pocket_type::MAGAZINE,
                    false, false, restack_charges ).success() ) {
                return true;
            }
            continue;
        }
        const itype_id magazine_type = well.magazine_default();
        if( magazine_type.is_null() ) {
            continue;
        }
        item magazine( magazine_type );
        ccb::domains::items::ammo_unset( magazine );
        // Check the loaded magazine fits before moving any saved contents.
        const ret_val<item *> staged = magazine.get_contents().insert_item( ammo,
                                       pocket_type::MAGAZINE );
        if( !staged.success() || !well.can_contain( magazine ).success() ) {
            continue;
        }
        *staged.value() = std::move( ammo );
        if( well.insert_item( std::move( magazine ) ).success() ) {
            return true;
        }
        // A failed insertion leaves the staged magazine intact.
        ammo = std::move( *staged.value() );
    }
    return false;
}

} // namespace

void item_contents::combine( item_contents &&read_input, const bool convert,
                             const bool into_bottom, bool restack_charges, bool ignore_contents )
{
    std::vector<item_pocket *> mismatched_pockets;
    std::vector<item> uninserted_items;
    size_t pocket_index = 0;

    for( item &pocket : read_input.additional_pockets ) {
        add_pocket( std::move( pocket ) );
    }

    for( item_pocket &pocket : read_input.contents ) {
        if( convert ) {
            if( pocket.is_type( pocket_type::MIGRATION ) ||
                pocket.is_type( pocket_type::CORPSE ) ||
                pocket.is_type( pocket_type::MAGAZINE ) ||
                pocket.is_type( pocket_type::MAGAZINE_WELL ) ||
                pocket.is_type( pocket_type::E_FILE_STORAGE ) ) {
                ++pocket_index;
                for( item &it : pocket.edit_contents() ) {
                    insert_item( std::move( it ), pocket.get_pocket_data()->type, ignore_contents,
                                 false, restack_charges );
                }
                pocket.clear_items();
                continue;
            } else if( pocket.is_type( pocket_type::MOD ) ) {
                // skipping mod type pocket because using combine this way requires mods to come first
                // and to call update_mod_pockets
                ++pocket_index;
                continue;
            }
        } else if( pocket.saved_type() == pocket_type::MOD ) {
            // this is already handled in item_contents::read_mods
            ++pocket_index;
            continue;
        } else if( pocket.saved_type() == pocket_type::MIGRATION ||
                   pocket.saved_type() == pocket_type::CORPSE ) {
            for( item &it : pocket.edit_contents() ) {
                insert_item( std::move( it ), pocket.saved_type(), ignore_contents, false,
                             restack_charges );
            }
            pocket.clear_items();
            ++pocket_index;
            continue;
        }

        if( pocket_index < contents.size() ) {
            auto current_pocket_iter = contents.begin();
            std::advance( current_pocket_iter, pocket_index );

            if( !current_pocket_iter->is_type( convert ? pocket.get_pocket_data()->type :
                                               pocket.saved_type() ) ) {
                mismatched_pockets.push_back( &pocket );
                continue;
            }

            std::list<item> &items = pocket.edit_contents();
            for( auto it = items.begin(); it != items.end(); ) {
                const ret_val<item *> inserted = current_pocket_iter->insert_item( std::move( *it ),
                                                 into_bottom, restack_charges, ignore_contents );
                if( inserted.success() ) {
                    it = items.erase( it );
                } else {
                    ++it;
                }
            }
            if( !items.empty() ) {
                mismatched_pockets.push_back( &pocket );
            }

            if( pocket.saved_sealed() ) {
                current_pocket_iter->seal();
            }
            current_pocket_iter->settings = pocket.settings;
        } else {
            for( item &it : pocket.edit_contents() ) {
                uninserted_items.push_back( std::move( it ) );
            }
            pocket.clear_items();
        }
        ++pocket_index;
    }

    const auto migrate_integral_ammo = [this, restack_charges]( item & ammo ) {
        return migrate_integral_ammo_into_wells( contents, ammo, restack_charges );
    };

    process_mismatched_pockets( *this, mismatched_pockets, uninserted_items, convert,
                                ignore_contents, restack_charges, migrate_integral_ammo );

    for( item &uninserted_item : uninserted_items ) {
        insert_item( std::move( uninserted_item ), pocket_type::MIGRATION, ignore_contents, false,
                     restack_charges );
    }
}

struct item_contents::item_contents_helper {
    // Static helper function to implement the const and non-const versions of
    // find_pocket_for with less code duplication
    template<typename ItemContents>
    using item_pocket_type = std::conditional_t <
                             std::is_const_v<ItemContents>,
                             const item_pocket,
                             item_pocket
                             >;

    template<typename ItemContents>
    static ret_val<item_pocket_type<ItemContents>*> find_pocket_for(
        ItemContents &contents, const item &it, pocket_type pk_type ) {
        using my_pocket_type = item_pocket_type<ItemContents>;
        static constexpr item_pocket *null_pocket = nullptr;

        std::vector<std::string> failure_messages;
        int num_pockets_of_type = 0;

        for( my_pocket_type &pocket : contents.contents ) {
            if( !pocket.is_type( pk_type ) ) {
                continue;
            }
            if( pk_type != pocket_type::CONTAINER &&
                pk_type != pocket_type::MAGAZINE &&
                pk_type != pocket_type::MAGAZINE_WELL &&
                pocket.is_type( pk_type ) ) {
                return ret_val<my_pocket_type *>::make_success(
                           &pocket, "special pocket type override" );
            }
            ++num_pockets_of_type;
            ret_val<item_pocket::contain_code> ret_contain = pocket.can_contain( it );
            if( ret_contain.success() ) {
                return ret_val<my_pocket_type *>::make_success( &pocket, ret_contain.str() );
            } else {
                failure_messages.push_back( ret_contain.str() );
            }
        }

        if( failure_messages.empty() ) {
            return ret_val<my_pocket_type *>::make_failure( null_pocket, _( "pocket with type (%s) not found" ),
                    io::enum_to_string( pk_type ) );
        }
        std::sort( failure_messages.begin(), failure_messages.end(), localized_compare );
        failure_messages.erase(
            std::unique( failure_messages.begin(), failure_messages.end() ),
            failure_messages.end() );
        return ret_val<my_pocket_type *>::make_failure(
                   null_pocket,
                   n_gettext( "pocket unacceptable because %s", "pockets unacceptable because %s",
                              num_pockets_of_type ),
                   enumerate_as_string( failure_messages, enumeration_conjunction::or_ ) );
    }
};

ret_val<item_pocket *> item_contents::find_pocket_for( const item &it,
        pocket_type pk_type )
{
    return item_contents_helper::find_pocket_for( *this, it, pk_type );
}

ret_val<const item_pocket *> item_contents::find_pocket_for( const item &it,
        pocket_type pk_type ) const
{
    return item_contents_helper::find_pocket_for( *this, it, pk_type );
}

int item_contents::obtain_cost( const item &it ) const
{
    for( const item_pocket &pocket : contents ) {
        const int mv = pocket.obtain_cost( it );
        if( mv != 0 ) {
            return mv;
        }
    }
    return 0;
}

int item_contents::insert_cost( const item &it ) const
{
    ret_val<const item_pocket *> pocket = find_pocket_for( it, pocket_type::CONTAINER );
    if( pocket.success() ) {
        return pocket.value()->moves();
    } else {
        return -1;
    }
}

ret_val<item *> item_contents::insert_item( const item &it,
        pocket_type pk_type, bool ignore_contents, const bool unseal_pockets )
{
    if( pk_type == pocket_type::LAST ) {
        // LAST is invalid, so we assume it will be a regular container
        pk_type = pocket_type::CONTAINER;
    }

    ret_val<item_pocket *> pocket = find_pocket_for( it, pk_type );
    if( !pocket.success() ) {
        return ret_val<item *>::make_failure( nullptr, pocket.str() );
    }

    const bool already_checked = !ignore_contents &&
                                 ( pk_type == pocket_type::CONTAINER ||
                                   pk_type == pocket_type::MAGAZINE ||
                                   pk_type == pocket_type::MAGAZINE_WELL );
    ret_val<item *> inserted = pocket.value()->insert_item( it, false, true, ignore_contents,
                               already_checked );
    if( inserted.success() ) {
        if( unseal_pockets ) {
            pocket.value()->unseal();
        }
        return inserted;
    }
    return ret_val<item *>::make_failure( nullptr, inserted.str() );
}

ret_val<item *> item_contents::insert_item( item &&it,
        pocket_type pk_type, bool ignore_contents, const bool unseal_pockets,
        bool restack_charges )
{
    if( pk_type == pocket_type::LAST ) {
        // LAST is invalid, so we assume it will be a regular container
        pk_type = pocket_type::CONTAINER;
    }

    ret_val<item_pocket *> pocket = find_pocket_for( it, pk_type );
    if( !pocket.success() ) {
        return ret_val<item *>::make_failure( nullptr, pocket.str() );
    }

    const bool already_checked = !ignore_contents &&
                                 ( pk_type == pocket_type::CONTAINER ||
                                   pk_type == pocket_type::MAGAZINE ||
                                   pk_type == pocket_type::MAGAZINE_WELL );
    ret_val<item *> inserted = pocket.value()->insert_item( std::move( it ), false, restack_charges,
                               ignore_contents, already_checked );
    if( inserted.success() ) {
        if( unseal_pockets ) {
            pocket.value()->unseal();
        }
        return inserted;
    }
    return ret_val<item *>::make_failure( nullptr, inserted.str() );
}

void item_contents::force_insert_item( const item &it, pocket_type pk_type )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.is_type( pk_type ) ) {
            pocket.add( it );
            return;
        }
    }
    debugmsg( "ERROR: Could not insert item %s as contents does not have pocket type", it.tname() );
}

std::pair<item_location, item_pocket *> item_contents::best_pocket( const item &it,
        item_location &this_loc, const item *avoid, const bool allow_sealed, const bool ignore_settings,
        const bool nested, bool ignore_rigidity, bool allow_nested
                                                                  )
{
    // @TODO: this could be made better by doing a plain preliminary volume check.
    // if the total volume of the parent is not sufficient, a child won't have enough either.
    std::pair<item_location, item_pocket *> ret = { this_loc, nullptr };
    const Character *carrier = this_loc ? this_loc.carrier() : nullptr;
    std::vector<item_pocket *> valid_pockets;
    for( item_pocket &pocket : contents ) {
        if( pocket.is_forbidden() ) {
            continue;
        }
        if( !pocket.is_type( pocket_type::CONTAINER ) &&
            !( pocket.is_type( pocket_type::E_FILE_STORAGE ) &&
               ccb::domains::items::is_estorable_exclusive( it ) ) ) {
            // best pocket is for picking stuff up.
            // containers are the only pockets that are available for such...
            // unless it's an e-device spawning with contents; we can do this here because
            // software items should never spawn outside a container
            continue;
        }
        if( !allow_sealed && pocket.sealed() ) {
            // we don't want to unseal a pocket to put something in it automatically
            // that needs to be something a player explicitly does
            continue;
        }
        if( allow_nested ) {
            //if not allow check nested pockets ,it is no need to save valid pockets
            valid_pockets.emplace_back( &pocket );
        }
        if( !ignore_settings && ( !pocket.settings.accepts_item( it ) ||
                                  ( carrier && ( carrier->world() != nullptr &&
                                          carrier->world()->controls() != nullptr ? carrier->world()->controls()->controlled(
                                              *carrier ) : carrier->has_native_player_control() ) &&
                                    pocket.settings.is_disabled( carrier->world() ) ) ) ) {
            // Item forbidden by whitelist / blacklist
            continue;
        }
        if( !pocket.rigid() && (
                !pocket.settings.get_item_whitelist().empty() ||
                !pocket.settings.get_category_whitelist().empty() ||
                pocket.settings.priority() > 0 ) ) {
            ignore_rigidity = true;
        }
        if( ( !ignore_rigidity && nested && !pocket.rigid() ) || !pocket.can_contain( it ).success() ) {
            // non-rigid nested pocket makes no sense, item should also be able to fit in parent.
            continue;
        }
        if( ret.second == nullptr || ret.second->better_pocket( pocket, it, /*nested=*/nested ) ) {
            ret.second = &pocket;
        }
    }
    if( allow_nested ) {
        const bool parent_pkt_selected = !!ret.second;
        for( item_pocket *pocket : valid_pockets ) {
            std::pair<item_location, item_pocket *const> nested_content_pocket =
                pocket->best_pocket_in_contents( this_loc, it, avoid, allow_sealed, ignore_settings );
            if( !nested_content_pocket.second ||
                ( !nested_content_pocket.second->rigid() && pocket->remaining_volume() <= it.volume() ) ) {
                // no nested pocket found, or the nested pocket is soft and the parent is full
                continue;
            }
            if( parent_pkt_selected ) {
                if( ret.second->better_pocket( *nested_content_pocket.second, it, true ) ) {
                    // item is whitelisted in nested pocket, prefer that over parent pocket
                    ret = nested_content_pocket;
                }
                continue;
            }
            ret = nested_content_pocket;
        }
    }
    return ret;
}

item_pocket *item_contents::contained_where( const item &contained )
{
    for( item_pocket &pocket : contents ) {
        if( pocket.has_item( contained ) ) {
            return &pocket;
        }
    }
    return nullptr;
}


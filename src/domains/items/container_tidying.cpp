#include "domains/items/container_tidying.h"

#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character_attire.h"
#include "domains/character/character_components.h"
#include "domains/character/character.h"
#include "domains/items/inventory.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_pocket.h"
#include "domains/items/visitable.h"
#include "domains/map/map_selector.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle_selector.h"
#include "item.h"

namespace ccb::domains::items
{
namespace
{

struct reachable_container {
    item *object = nullptr;
    bool protected_source = false;
};

bool is_charged_stack( const item &it )
{
    return it.count_by_charges() && it.charges > 0 && !it.is_container();
}

void collect_roots( visitable &source, std::vector<item *> &roots )
{
    source.visit_items( [&roots]( item * it, item * parent ) {
        if( parent == nullptr && it != nullptr ) {
            roots.push_back( it );
        }
        return VisitResponse::NEXT;
    } );
}

void add_container_tree( item *it, bool protected_source,
                         std::vector<reachable_container> &containers,
                         std::unordered_set<item *> &seen )
{
    if( it == nullptr || !seen.insert( it ).second ) {
        return;
    }
    if( it->is_container() ) {
        containers.push_back( { it, protected_source } );
    }
    for( item_pocket *pocket : it->get_contents().get_container_pockets() ) {
        if( pocket->sealed() ) {
            continue;
        }
        for( item &child : pocket->edit_contents() ) {
            add_container_tree( &child, false, containers, seen );
        }
    }
}

void collect_carried( Character &who, std::vector<reachable_container> &containers,
                      std::unordered_set<item *> &seen )
{
    std::vector<item *> roots;
    std::unordered_set<item *> protected_roots;
    for( std::list<item> *stack : who.inventory_state().inv->slice() ) {
        for( item &it : *stack ) {
            roots.push_back( &it );
        }
    }
    for( item &it : who.inventory_state().worn.worn_items() ) {
        roots.push_back( &it );
        protected_roots.insert( &it );
    }
    if( item_location wielded = who.get_wielded_item() ) {
        item *weapon = wielded.get_item();
        if( weapon != nullptr ) {
            roots.push_back( weapon );
            protected_roots.insert( weapon );
        }
    }
    for( item *root : roots ) {
        add_container_tree( root, protected_roots.count( root ) != 0, containers, seen );
    }
}

void collect_around( Character &who, map &here, std::vector<reachable_container> &containers,
                     std::unordered_set<item *> &seen )
{
    const tripoint_bub_ms center = who.pos_bub( here );
    for( int dx = -1; dx <= 1; ++dx ) {
        for( int dy = -1; dy <= 1; ++dy ) {
            const tripoint_bub_ms pos = center + tripoint_rel_ms( dx, dy, 0 );
            map_selector tiles( here, pos, 0, true );
            std::vector<item *> roots;
            collect_roots( tiles, roots );
            vehicle_selector cargo( here, pos, 0, true );
            collect_roots( cargo, roots );
            for( item *root : roots ) {
                add_container_tree( root, false, containers, seen );
            }
        }
    }
}

std::vector<reachable_container> reachable_containers( Character &who, map &here,
        tidy_scope scope )
{
    std::vector<reachable_container> result;
    std::unordered_set<item *> seen;
    if( scope == tidy_scope::carried || scope == tidy_scope::carried_and_around ) {
        collect_carried( who, result, seen );
    }
    if( scope == tidy_scope::around || scope == tidy_scope::carried_and_around ) {
        collect_around( who, here, result, seen );
    }
    return result;
}

int desired_charges( item &container, const itype_id &desired )
{
    int total = 0;
    for( item_pocket *pocket : container.get_contents().get_container_pockets() ) {
        if( pocket->sealed() ) {
            continue;
        }
        for( const item &stack : pocket->edit_contents() ) {
            if( stack.typeId() == desired && is_charged_stack( stack ) ) {
                total += stack.charges;
            }
        }
    }
    return total;
}

bool has_container_contents( item &container )
{
    for( item_pocket *pocket : container.get_contents().get_container_pockets() ) {
        if( !pocket->edit_contents().empty() ) {
            return true;
        }
    }
    return false;
}

bool move_matching( item &target, item &source_container, const itype_id *desired,
                    tidy_report &report )
{
    bool moved_any = false;
    for( item_pocket *pocket : source_container.get_contents().get_container_pockets() ) {
        if( pocket->sealed() ) {
            continue;
        }
        std::vector<item *> stacks;
        for( item &stack : pocket->edit_contents() ) {
            if( is_charged_stack( stack ) &&
                ( desired == nullptr || stack.typeId() == *desired ) ) {
                stacks.push_back( &stack );
            }
        }
        for( item *stack : stacks ) {
            const int moved = fill_with( target, *stack, stack->charges, false, false, false,
                                         false, false );
            if( moved <= 0 ) {
                continue;
            }
            stack->charges -= moved;
            report.moves_spent += std::max( 1, obtain_cost( source_container, *stack ) +
                                            insert_cost( target, *stack ) );
            report.transferred += moved;
            report.transfers++;
            moved_any = true;
        }
        for( item *stack : stacks ) {
            if( stack->charges == 0 ) {
                pocket->remove_item( *stack );
            }
        }
    }
    if( moved_any ) {
        source_container.on_contents_changed();
    }
    return moved_any;
}

bool contains_only_preferred_item( item &container, const itype_id &preferred )
{
    for( item_pocket *pocket : container.get_contents().get_container_pockets() ) {
        for( const item &stack : pocket->edit_contents() ) {
            if( !is_charged_stack( stack ) || stack.typeId() != preferred ) {
                return false;
            }
        }
    }
    return true;
}

void apply_preferences( const std::vector<reachable_container> &containers,
                        const tidy_preferences &preferences, tidy_report &report )
{
    for( const auto &rule : preferences.preferred_container ) {
        const itype_id &item_type = rule.first;
        const itype_id &container_type = rule.second;
        std::vector<reachable_container> targets;
        for( const reachable_container &candidate : containers ) {
            if( candidate.object->typeId() == container_type &&
                contains_only_preferred_item( *candidate.object, item_type ) ) {
                targets.push_back( candidate );
            }
        }
        std::stable_sort( targets.begin(), targets.end(),
        [&item_type]( const reachable_container & lhs, const reachable_container & rhs ) {
            return desired_charges( *lhs.object, item_type ) >
                   desired_charges( *rhs.object, item_type );
        } );
        for( const reachable_container &target : targets ) {
            for( const reachable_container &source : containers ) {
                if( source.object == target.object || source.protected_source ||
                    source.object->typeId() == container_type ||
                    desired_charges( *source.object, item_type ) == 0 ) {
                    continue;
                }
                const int before = report.transferred;
                move_matching( *target.object, *source.object, &item_type, report );
                report.preferred_transferred += report.transferred - before;
            }
        }
    }
}

std::optional<std::string> container_profile( item &container )
{
    std::string key = container.typeId().str();
    bool has_contents = false;
    for( item_pocket *pocket : container.get_contents().get_container_pockets() ) {
        key += '|';
        if( !pocket->sealed() ) {
            key += 'o';
        } else {
            key += 's';
        }
        std::optional<itype_id> content_type;
        for( const item &stack : pocket->edit_contents() ) {
            if( !is_charged_stack( stack ) ) {
                return std::nullopt;
            }
            if( !content_type ) {
                content_type = stack.typeId();
            } else if( *content_type != stack.typeId() ) {
                return std::nullopt;
            }
        }
        if( content_type ) {
            has_contents = true;
            key += ':' + content_type->str();
        }
    }
    if( !has_contents ) {
        return std::nullopt;
    }
    return key;
}

int charged_total( item &container )
{
    int total = 0;
    for( item_pocket *pocket : container.get_contents().get_container_pockets() ) {
        for( const item &stack : pocket->edit_contents() ) {
            if( is_charged_stack( stack ) ) {
                total += stack.charges;
            }
        }
    }
    return total;
}

void apply_default_merges( const std::vector<reachable_container> &containers,
                           tidy_report &report )
{
    std::map<std::string, std::vector<std::size_t>> groups;
    for( std::size_t index = 0; index < containers.size(); ++index ) {
        if( const std::optional<std::string> key = container_profile( *containers[index].object ) ) {
            groups[*key].push_back( index );
        }
    }
    for( auto &[signature, members] : groups ) {
        ( void )signature;
        if( members.size() < 2 ) {
            continue;
        }
        std::unordered_set<item *> blocked;
        while( true ) {
            std::size_t target_index = containers.size();
            int best_total = -1;
            for( std::size_t index : members ) {
                item *candidate = containers[index].object;
                const int total = charged_total( *candidate );
                if( total > best_total && total > 0 && blocked.count( candidate ) == 0 ) {
                    best_total = total;
                    target_index = index;
                }
            }
            if( target_index == containers.size() ) {
                break;
            }
            item &target = *containers[target_index].object;
            bool progressed = false;
            for( std::size_t index : members ) {
                const reachable_container &source = containers[index];
                if( index == target_index || source.protected_source ) {
                    continue;
                }
                const int source_total = charged_total( *source.object );
                if( source_total == 0 || source_total > best_total ) {
                    continue;
                }
                progressed |= move_matching( target, *source.object, nullptr, report );
            }
            if( !progressed ) {
                blocked.insert( &target );
            }
        }
    }
}

} // namespace

tidy_choices reachable_tidy_choices( Character &who, map &here, tidy_scope scope )
{
    std::set<itype_id> items;
    std::set<itype_id> containers;
    for( const reachable_container &entry : reachable_containers( who, here, scope ) ) {
        containers.insert( entry.object->typeId() );
        for( item_pocket *pocket : entry.object->get_contents().get_container_pockets() ) {
            if( pocket->sealed() ) {
                continue;
            }
            for( const item &stack : pocket->edit_contents() ) {
                if( is_charged_stack( stack ) ) {
                    items.insert( stack.typeId() );
                }
            }
        }
    }
    tidy_choices result;
    result.items.assign( items.begin(), items.end() );
    result.containers.assign( containers.begin(), containers.end() );
    return result;
}

itype_id tidy_preferences::target_for( const itype_id &item_type ) const
{
    const auto found = preferred_container.find( item_type );
    return found == preferred_container.end() ? itype_id::NULL_ID() : found->second;
}

void tidy_preferences::assign( const itype_id &item_type, const itype_id &container_type )
{
    preferred_container[item_type] = container_type;
}

void tidy_preferences::erase( const itype_id &item_type )
{
    preferred_container.erase( item_type );
}

void tidy_preferences::discard_invalid()
{
    for( auto it = preferred_container.begin(); it != preferred_container.end(); ) {
        if( !it->first.is_valid() || !it->second.is_valid() ) {
            it = preferred_container.erase( it );
        } else {
            ++it;
        }
    }
}

tidy_report tidy_reachable_containers( Character &who, map &here, tidy_scope scope,
                                       const tidy_preferences &preferences )
{
    tidy_report report;
    std::vector<reachable_container> containers = reachable_containers( who, here, scope );
    std::vector<bool> nonempty_before;
    nonempty_before.reserve( containers.size() );
    for( const reachable_container &entry : containers ) {
        nonempty_before.push_back( has_container_contents( *entry.object ) );
    }
    apply_preferences( containers, preferences, report );
    apply_default_merges( containers, report );
    for( std::size_t index = 0; index < containers.size(); ++index ) {
        if( nonempty_before[index] && !has_container_contents( *containers[index].object ) ) {
            report.emptied_containers++;
        }
    }
    if( report.transfers > 0 ) {
        who.invalidate_weight_carried_cache();
        who.invalidate_crafting_inventory();
        who.inventory_state().inv->unsort();
    }
    return report;
}

} // namespace ccb::domains::items

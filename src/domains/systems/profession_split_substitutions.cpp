#include "domains/systems/profession.h"
#include "domains/systems/profession_split_internal.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translation.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <ostream>
#include "domains/systems/achievement.h"
#include "domains/character/addiction.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/itype.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic.h"
#include "domains/missions/mission.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/past_achievements_info.h"
#include "domains/character/pimpl.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"


namespace
{
class json_item_substitution
{
    public:
        void reset();
        void load( const JsonObject &jo );
        void check_consistency() const;
        ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot snapshot() const;
        bool contains_substitution( const std::string &item ) const;
        bool contains_bonus( const std::string &group ) const;
        void set_substitution(
            const ccb::domains::registries::ProfessionItemSubstitutionNativeEntry &entry );
        void set_bonus(
            const ccb::domains::registries::ProfessionItemBonusNativeEntry &entry );
        void restore(
            const ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot
            &snapshot );

    private:
        struct trait_requirements {
            explicit trait_requirements( const JsonObject &obj );
            trait_requirements() = default;
            std::vector<trait_id> present;
            std::vector<trait_id> absent;
            bool meets_condition( const std::vector<trait_id> &traits ) const;
        };
        struct substitution {
            trait_requirements trait_reqs;
            struct info {
                explicit info( const JsonValue &value );
                info() = default;
                itype_id new_item;
                double ratio = 1.0; // new charges / old charges
            };
            std::vector<info> infos;
        };
        std::map<itype_id, std::vector<substitution>> substitutions;
        std::vector<std::pair<item_group_id, trait_requirements>> bonuses;
    public:
        std::vector<item> get_bonus_items( const std::vector<trait_id> &traits,
                                           const ccb::sim::WorldRuntime *world = nullptr ) const;
        std::vector<item> get_substitution( const item &it, const std::vector<trait_id> &traits,
                                            const ccb::sim::WorldRuntime *world = nullptr ) const;
} item_substitutions;
} // namespace

static time_point advanced_spawn_time( const ccb::sim::WorldRuntime *const world )
{
    return calendar::start_of_game_for( world );
}

static void clear_faults( item &it )
{
    if( it.get_var( "dirt", 0 ) > 0 ) {
        it.set_var( "dirt", 0 );
    }
    it.faults.clear();
}

std::list<item> profession::items( bool male, const std::vector<trait_id> &traits,
                                   const ccb::sim::WorldRuntime *const world ) const
{
    std::list<item> result;
    auto add_legacy_items = [&result, world]( const itypedecvec & vec ) {
        for( const itypedec &elem : vec ) {
            item it( elem.type_id, advanced_spawn_time( world ), item::default_charges_tag {} );
            if( !elem.snip_id.is_null() ) {
                ccb::domains::items::set_snippet( it,  elem.snip_id );
            }
            it = ccb::domains::items::in_its_container( it );
            result.push_back( it );
        }
    };

    add_legacy_items( legacy_starting_items );
    add_legacy_items( male ? legacy_starting_items_male : legacy_starting_items_female );

    std::vector<item> group_both = item_group::items_from( _starting_items,
                                   advanced_spawn_time( world ), spawn_flags::none, world );
    std::vector<item> group_gender = item_group::items_from( male ? _starting_items_male :
                                     _starting_items_female, advanced_spawn_time( world ), spawn_flags::none, world );
    result.insert( result.begin(), std::make_move_iterator( group_both.begin() ),
                   std::make_move_iterator( group_both.end() ) );
    result.insert( result.begin(), std::make_move_iterator( group_gender.begin() ),
                   std::make_move_iterator( group_gender.end() ) );

    if( !has_flag( "NO_BONUS_ITEMS" ) ) {
        const std::vector<item> &items = item_substitutions.get_bonus_items( traits, world );
        for( const item &it : items ) {
            if( it.typeId() != no_bonus ) {
                result.push_back( it );
            }
        }
    }
    for( auto iter = result.begin(); iter != result.end(); ) {
        const std::vector<item> sub = item_substitutions.get_substitution( *iter, traits, world );
        if( !sub.empty() ) {
            result.insert( result.begin(), sub.begin(), sub.end() );
            iter = result.erase( iter );
        } else {
            ++iter;
        }
    }
    for( item &it : result ) {
        it.visit_items( []( item * it, item * ) {
            clear_faults( *it );
            return VisitResponse::NEXT;
        } );
        if( it.has_flag( flag_VARSIZE ) ) {
            it.set_flag( flag_FIT );
        }
    }

    if( result.empty() ) {
        // No need to do the below stuff. Plus it would cause said below stuff to crash
        return result;
    }

    // Merge charges for items that stack with each other
    for( auto outer = result.begin(); outer != result.end(); ++outer ) {
        if( !outer->count_by_charges() ) {
            continue;
        }
        for( auto inner = std::next( outer ); inner != result.end(); ) {
            if( outer->stacks_with( *inner ) ) {
                ccb::domains::items::merge_charges( *(outer),  *inner );
                inner = result.erase( inner );
            } else {
                ++inner;
            }
        }
    }

    result.sort( []( const item & first, const item & second ) {
        return ccb::domains::items::get_layer( first ) < ccb::domains::items::get_layer( second );
    } );
    return result;
}

void profession::load_item_substitutions( const JsonObject &jo )
{
    item_substitutions.load( jo );
}

void json_item_substitution::reset()
{
    substitutions.clear();
    bonuses.clear();
}

ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot
json_item_substitution::snapshot() const
{
    using namespace ccb::domains::registries;
    ProfessionItemSubstitutionNativeSnapshot result;
    result.substitutions.reserve( substitutions.size() );
    for( const auto &[item_id, source_rules] : substitutions ) {
        ProfessionItemSubstitutionNativeEntry entry;
        entry.item = item_id.str();
        entry.rules.reserve( source_rules.size() );
        for( const substitution &source_rule : source_rules ) {
            ProfessionItemSubstitutionNativeRule rule;
            for( const trait_id &trait : source_rule.trait_reqs.present ) {
                rule.requirements.present.push_back( trait.str() );
            }
            for( const trait_id &trait : source_rule.trait_reqs.absent ) {
                rule.requirements.absent.push_back( trait.str() );
            }
            rule.replacements.reserve( source_rule.infos.size() );
            for( const substitution::info &source_info : source_rule.infos ) {
                rule.replacements.push_back( { source_info.new_item.str(), source_info.ratio } );
            }
            entry.rules.push_back( std::move( rule ) );
        }
        result.substitutions.push_back( std::move( entry ) );
    }
    result.bonuses.reserve( bonuses.size() );
    for( const auto &[group_id, source_requirements] : bonuses ) {
        ProfessionItemBonusNativeEntry entry;
        entry.group = group_id.str();
        ProfessionItemSubstitutionNativeRequirement requirements;
        for( const trait_id &trait : source_requirements.present ) {
            requirements.present.push_back( trait.str() );
        }
        for( const trait_id &trait : source_requirements.absent ) {
            requirements.absent.push_back( trait.str() );
        }
        entry.requirements.push_back( std::move( requirements ) );
        result.bonuses.push_back( std::move( entry ) );
    }
    return result;
}

bool json_item_substitution::contains_substitution( const std::string &item ) const
{
    return substitutions.count( itype_id( item ) ) != 0;
}

bool json_item_substitution::contains_bonus( const std::string &group ) const
{
    return std::any_of( bonuses.begin(), bonuses.end(), [&group]( const auto & entry ) {
        return entry.first.str() == group;
    } );
}

void json_item_substitution::set_substitution(
    const ccb::domains::registries::ProfessionItemSubstitutionNativeEntry &entry )
{
    std::vector<substitution> native_rules;
    native_rules.reserve( entry.rules.size() );
    for( const ccb::domains::registries::ProfessionItemSubstitutionNativeRule &source_rule :
         entry.rules ) {
        substitution rule;
        for( const std::string &trait : source_rule.requirements.present ) {
            rule.trait_reqs.present.emplace_back( trait );
        }
        for( const std::string &trait : source_rule.requirements.absent ) {
            rule.trait_reqs.absent.emplace_back( trait );
        }
        rule.infos.reserve( source_rule.replacements.size() );
        for( const ccb::domains::registries::ProfessionItemSubstitutionNativeReplacement
             &source_info : source_rule.replacements ) {
            substitution::info info;
            info.new_item = itype_id( source_info.item );
            info.ratio = source_info.ratio;
            rule.infos.push_back( std::move( info ) );
        }
        native_rules.push_back( std::move( rule ) );
    }
    substitutions.insert_or_assign( itype_id( entry.item ), std::move( native_rules ) );
}

void json_item_substitution::set_bonus(
    const ccb::domains::registries::ProfessionItemBonusNativeEntry &entry )
{
    bonuses.erase( std::remove_if( bonuses.begin(), bonuses.end(),
    [&entry]( const auto & existing ) {
        return existing.first.str() == entry.group;
    } ), bonuses.end() );
    for( const ccb::domains::registries::ProfessionItemSubstitutionNativeRequirement
         &source_requirements : entry.requirements ) {
        trait_requirements requirements;
        for( const std::string &trait : source_requirements.present ) {
            requirements.present.emplace_back( trait );
        }
        for( const std::string &trait : source_requirements.absent ) {
            requirements.absent.emplace_back( trait );
        }
        bonuses.emplace_back( item_group_id( entry.group ), std::move( requirements ) );
    }
}

void json_item_substitution::restore(
    const ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot &snapshot )
{
    reset();
    for( const ccb::domains::registries::ProfessionItemSubstitutionNativeEntry &entry :
         snapshot.substitutions ) {
        set_substitution( entry );
    }
    for( const ccb::domains::registries::ProfessionItemBonusNativeEntry &entry :
         snapshot.bonuses ) {
        for( const ccb::domains::registries::ProfessionItemSubstitutionNativeRequirement
             &source_requirements : entry.requirements ) {
            trait_requirements requirements;
            for( const std::string &trait : source_requirements.present ) {
                requirements.present.emplace_back( trait );
            }
            for( const std::string &trait : source_requirements.absent ) {
                requirements.absent.emplace_back( trait );
            }
            bonuses.emplace_back( item_group_id( entry.group ), std::move( requirements ) );
        }
    }
}

ccb::domains::registries::ProfessionItemSubstitutionNativeSnapshot
ccb::domains::registries::profession_item_substitution_registry_snapshot()
{
    return item_substitutions.snapshot();
}

bool ccb::domains::registries::profession_item_substitution_registry_contains(
    const std::string &item )
{
    return item_substitutions.contains_substitution( item );
}

bool ccb::domains::registries::profession_item_bonus_registry_contains(
    const std::string &group )
{
    return item_substitutions.contains_bonus( group );
}

void ccb::domains::registries::profession_item_substitution_registry_set(
    const ProfessionItemSubstitutionNativeEntry &entry )
{
    item_substitutions.set_substitution( entry );
}

void ccb::domains::registries::profession_item_bonus_registry_set(
    const ProfessionItemBonusNativeEntry &entry )
{
    item_substitutions.set_bonus( entry );
}

void ccb::domains::registries::profession_item_substitution_registry_restore(
    const ProfessionItemSubstitutionNativeSnapshot &snapshot )
{
    item_substitutions.restore( snapshot );
}

json_item_substitution::substitution::info::info( const JsonValue &value )
{
    if( value.test_string() ) {
        value.read( new_item, true );
    } else {
        const JsonObject jo = value.get_object();
        jo.read( "item", new_item, true );
        ratio = jo.get_float( "ratio" );
        if( ratio <= 0.0 ) {
            jo.throw_error_at( "ratio", "Ratio must be positive" );
        }
    }
}

json_item_substitution::trait_requirements::trait_requirements( const JsonObject &obj )
{
    for( const std::string line : obj.get_array( "present" ) ) {
        present.emplace_back( line );
    }
    for( const std::string line : obj.get_array( "absent" ) ) {
        absent.emplace_back( line );
    }
}

void json_item_substitution::load( const JsonObject &jo )
{
    auto check_duplicate_item = [&]( const itype_id & it ) {
        return substitutions.find( it ) != substitutions.end();
    };

    if( jo.has_member( "item" ) ) {
        // items mode
        if( check_duplicate_item( itype_id( jo.get_string( "item" ) ) ) ) {
            jo.throw_error( "Duplicate definition of item" );
        }

        for( const JsonValue sub : jo.get_array( "sub" ) ) {
            substitution s;
            JsonObject obj = sub.get_object();
            s.trait_reqs = trait_requirements( obj );
            for( const JsonValue info : obj.get_array( "new" ) ) {
                s.infos.emplace_back( info );
            }
            substitutions[itype_id( jo.get_string( "item" ) )].push_back( s );
        }
    } else if( jo.has_member( "trait" ) ) {
        // traits mode
        for( const JsonObject sub : jo.get_array( "sub" ) ) {
            substitution s;
            itype_id old_it;
            sub.read( "item", old_it, true );
            if( check_duplicate_item( old_it ) ) {
                sub.throw_error( "Item substitutions can only be defined once.  Items with multiple substition traits should use arrays." );
            }
            s.trait_reqs.present.emplace_back( jo.get_string( "trait" ) );
            for( const JsonValue info : sub.get_array( "new" ) ) {
                s.infos.emplace_back( info );
            }
            substitutions[old_it].push_back( s );
        }
    } else if( jo.has_member( "bonus" ) ) {
        // bonuses mode
        const item_group_id &bonus_items = item_group::load_item_group( jo.get_member( "group" ),
            "collection", "bonus items" );
        bonuses.emplace_back( bonus_items, trait_requirements( jo.get_object( "bonus" ) ) );
    }
}

void json_item_substitution::check_consistency() const
{
    auto check_if_trait = []( const trait_id & t ) {
        if( !t.is_valid() ) {
            debugmsg( "%s is not a trait", t.c_str() );
        }
    };
    auto check_if_itype = []( const itype_id & i ) {
        if( !item::type_is_defined( i ) ) {
            debugmsg( "%s is not an itype_id", i.c_str() );
        }
    };
    auto check_if_igroup = []( const item_group_id & gr ) {
        if( !item_group::group_is_defined( gr ) ) {
            debugmsg( "%s is not an item_group_id", gr.c_str() );
        }
    };
    auto check_trait_reqs = [&check_if_trait]( const trait_requirements & tr ) {
        for( const trait_id &str : tr.present ) {
            check_if_trait( str );
        }
        for( const trait_id &str : tr.absent ) {
            check_if_trait( str );
        }
    };

    for( const auto &pair : substitutions ) {
        check_if_itype( pair.first );
        for( const substitution &s : pair.second ) {
            check_trait_reqs( s.trait_reqs );
            for( const substitution::info &inf : s.infos ) {
                check_if_itype( inf.new_item );
            }
        }
    }
    for( const auto &pair : bonuses ) {
        check_if_igroup( pair.first );
        check_trait_reqs( pair.second );
    }
}

bool json_item_substitution::trait_requirements::meets_condition( const std::vector<trait_id>
        &traits ) const
{
    const auto pred = [&traits]( const trait_id & s ) {
        return std::find( traits.begin(), traits.end(), s ) != traits.end();
    };
    return std::all_of( present.begin(), present.end(), pred ) &&
           std::none_of( absent.begin(), absent.end(), pred );
}

std::vector<item> json_item_substitution::get_substitution( const item &it,
        const std::vector<trait_id> &traits, const ccb::sim::WorldRuntime *const world ) const
{
    auto iter = substitutions.find( it.typeId() );
    std::vector<item> ret;
    if( iter == substitutions.end() ) {
        for( const item *con : it.all_items_top() ) {
            const auto sub = get_substitution( *con, traits, world );
            ret.insert( ret.end(), sub.begin(), sub.end() );
        }
        return ret;
    }

    const auto sub = std::find_if( iter->second.begin(),
    iter->second.end(), [&traits]( const substitution & s ) {
        return s.trait_reqs.meets_condition( traits );
    } );
    if( sub == iter->second.end() ) {
        return ret;
    }

    const int old_amt = it.count();
    for( const substitution::info &inf : sub->infos ) {
        item result( inf.new_item, advanced_spawn_time( world ) );
        int new_amount = std::max( 1, static_cast<int>( std::round( inf.ratio * old_amt ) ) );

        if( !result.count_by_charges() ) {
            for( int i = 0; i < new_amount; i++ ) {
                ret.push_back( ccb::domains::items::in_its_container( result ) );
            }
        } else {
            while( new_amount > 0 ) {
                const item pushed = ccb::domains::items::in_its_container( result,  new_amount );
                new_amount -= pushed.charges_of( inf.new_item );
                ret.push_back( pushed );
            }
        }
    }
    return ret;
}

std::vector<item> json_item_substitution::get_bonus_items( const std::vector<trait_id> &traits,
        const ccb::sim::WorldRuntime *const world ) const
{
    std::vector<item> ret;
    for( const auto &pair : bonuses ) {
        if( pair.second.meets_condition( traits ) ) {
            const std::vector<item> &items = item_group::items_from(
                                                 pair.first, advanced_spawn_time( world ), spawn_flags::none, world );
            // ret = ret + items
            ret.reserve( ret.size() + items.size() );
            ret.insert( ret.end(), items.begin(), items.end() );
        }
    }
    return ret;
}

void profession_detail::reset_item_substitutions()
{
    item_substitutions.reset();
}

void profession_detail::check_item_substitutions_consistency()
{
    item_substitutions.check_consistency();
}

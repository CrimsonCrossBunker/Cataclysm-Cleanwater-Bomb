#include "item_core_internal.h"

#include "domains/systems/cata_lazy.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"


static const item_category_id item_category_maps( "maps" );
static const itype_id itype_disassembly( "disassembly" );

bool ccb::domains::items::is_bionic( const item &item_self )
{
    return !!item_self.type->bionic;
}

bool item::is_comestible() const
{
    return !!get_comestible();
}

bool item::is_food() const
{
    if( !is_comestible() ) {
        return false;
    }
    const std::string &comest_type = get_comestible()->comesttype;
    return comest_type == "FOOD" || comest_type == "DRINK";
}

bool item::is_medication() const
{
    if( !is_comestible() ) {
        return false;
    }
    return get_comestible()->comesttype == "MED";
}

bool item::is_brewable() const
{
    return !!type->brewable;
}

bool item::is_compostable() const
{
    return !!type->compostable;
}

bool ccb::domains::items::is_food_container( const item &item_self )
{
    return ( !item_self.is_food() && item_self.has_item_with( []( const item & food ) {
        return food.is_food();
    } ) ) ||
    ( item_self.is_craft() && !item_self.runtime_state().craft_data_->disassembly &&
      ccb::domains::items::is_food_container( item_self.runtime_state().craft_data_->making->create_results().front() ) );
}

bool ccb::domains::items::has_temperature( const item &item_self )
{
    return ( item_self.is_comestible() && !item_self.has_flag( flag_NO_TEMP ) )  || item_self.is_corpse();
}

bool item::is_corpse() const
{
    return runtime_state_.corpse_ptr() != nullptr &&
           ( combined_hot_flags() & static_cast<uint64_t>( hot_flag_bit::CORPSE ) ) != 0;
}

const mtype *ccb::domains::items::get_mtype( const item &item_self )
{
    return item_self.runtime_state().corpse_ptr();
}

float ccb::domains::items::get_specific_heat_liquid( const item &item_self )
{
    if( item_self.is_comestible() ) {
        return item_self.get_comestible()->specific_heat_liquid;
    }
    return ccb::domains::items::made_of_types( item_self )[0]->specific_heat_liquid();
}

float ccb::domains::items::get_specific_heat_solid( const item &item_self )
{
    if( item_self.is_comestible() ) {
        return item_self.get_comestible()->specific_heat_solid;
    }
    return ccb::domains::items::made_of_types( item_self )[0]->specific_heat_solid();
}

float ccb::domains::items::get_latent_heat( const item &item_self )
{
    if( item_self.is_comestible() ) {
        return item_self.get_comestible()->latent_heat;
    }
    return ccb::domains::items::made_of_types( item_self )[0]->latent_heat();
}

units::temperature ccb::domains::items::get_freeze_point( const item &item_self )
{
    if( item_self.is_comestible() ) {
        return units::from_celsius( item_self.get_comestible()->freeze_point );
    }
    return units::from_celsius( ccb::domains::items::made_of_types( item_self )[0]->freeze_point() );
}

void ccb::domains::items::set_mtype( item &item_self,  const mtype *const m )
{
    // This is potentially dangerous, e.g. for corpse items, which *must* have a valid mtype pointer.
    if( m == nullptr ) {
        debugmsg( "setting item::corpse of %s to NULL", item_self.tname() );
        return;
    }
    item_self.runtime_state().ensure_corpse_data().corpse = m;
}

bool item::is_book() const
{
    return !!type->book;
}

std::string ccb::domains::items::get_book_skill( const item &item_self )
{
    if( item_self.is_book() ) {
        if( item_self.type->book->skill->ident() != skill_id::NULL_ID() ) {
            return item_self.type->book->skill->name();
        }
    }
    return "";
}

bool ccb::domains::items::is_map( const item &item_self )
{
    return ccb::domains::items::get_category_shallow( item_self ).get_id() == item_category_maps ||
           item_self.type->use_methods.count( "reveal_map" );
}

bool ccb::domains::items::is_engine( const item &item_self )
{
    return !!item_self.type->engine;
}

bool ccb::domains::items::is_wheel( const item &item_self )
{
    return !!item_self.type->wheel;
}

bool ccb::domains::items::is_irremovable( const item &item_self )
{
    return item_self.has_flag( flag_IRREMOVABLE );
}

bool ccb::domains::items::is_identifiable( const item &item_self )
{
    return item_self.is_book();
}

int ccb::domains::items::wheel_area( const item &item_self )
{
    return ccb::domains::items::is_wheel( item_self ) ? item_self.type->wheel->diameter * item_self.type->wheel->width : 0;
}

bool ccb::domains::items::is_salvageable( const item &item_self )
{
    if( item_self.is_null() ) {
        return false;
    }
    // None of the materials are salvageable or they turn into the original item
    const std::map<material_id, int> &mats = item_self.made_of();
    if( std::none_of( mats.begin(), mats.end(), [&item_self]( const std::pair<material_id, int> &m ) {
    return m.first->salvaged_into().has_value() && m.first->salvaged_into().value() != item_self.type->get_id();
    } ) ) {
        return false;
    }
    return !item_self.has_flag( flag_NO_SALVAGE );
}

bool ccb::domains::items::is_disassemblable( const item &item_self )
{
    return !item_self.ethereal && ( recipe_dictionary::get_uncraft( item_self.typeId() ) || item_self.typeId() == itype_disassembly );
}

bool item::is_craft() const
{
    return runtime_state_.craft_data_ != nullptr;
}

bool item::is_emissive() const
{
    if( runtime_state_.light.luminance > 0 || type->light_emission > 0 ) {
        return true;
    }

    for( const item_pocket *pkt : ccb::domains::items::get_container_and_mod_pockets( *this ) ) {
        if( pkt->transparent() ) {
            for( const item *it : pkt->all_items_top() ) {
                if( it->is_emissive() ) {
                    return true;
                }
            }
        }
    }

    return false;
}

bool ccb::domains::items::is_deployable( const item &item_self )
{
    return item_self.type->can_use( "deploy_furn" ) || item_self.type->can_use( "deploy_appliance" );
}

bool ccb::domains::items::is_transformable( const item &item_self )
{
    return item_self.type->use_methods.find( "transform" ) != item_self.type->use_methods.end();
}

bool item::is_relic() const
{
    return !!relic_data;
}

bool ccb::domains::items::is_same_relic( const item &item_self,  item const &rhs )
{
    return ( !item_self.is_relic() && !rhs.is_relic() ) ||
           ( item_self.is_relic() && rhs.is_relic() && *item_self.relic_data == *rhs.relic_data );
}

bool ccb::domains::items::is_same_temperature( const item &item_self,  item const &rhs )
{
    // Stackable items are treated as the same temperature regardless of
    // individual temperature flags, so they can stack and merge together.
    if( ccb::domains::items::is_stackable( item_self ) && ccb::domains::items::is_stackable( rhs ) ) {
        return true;
    }
    return ( !ccb::domains::items::has_temperature( item_self ) && !ccb::domains::items::has_temperature( rhs ) ) ||
           ( ccb::domains::items::has_temperature( item_self ) && ccb::domains::items::has_temperature( rhs ) &&
             item_self.has_flag( flag_HOT ) == rhs.has_flag( flag_HOT ) &&
             item_self.has_flag( flag_COLD ) == rhs.has_flag( flag_COLD ) &&
             item_self.has_flag( flag_FROZEN ) == rhs.has_flag( flag_FROZEN ) &&
             item_self.has_flag( flag_MELTS ) == rhs.has_flag( flag_MELTS ) );
}

bool ccb::domains::items::has_relic_recharge( const item &item_self )
{
    return item_self.is_relic() && item_self.relic_data->has_recharge();
}

bool ccb::domains::items::has_relic_activation( const item &item_self )
{
    return item_self.is_relic() && item_self.relic_data->has_activation();
}

bool ccb::domains::items::can_use_relic( const item &item_self,  const Character &guy )
{
    return item_self.is_relic() && item_self.relic_data->can_activate( item_self, guy );
}

std::vector<enchant_cache> ccb::domains::items::get_proc_enchantments( const item &item_self )
{
    if( !item_self.is_relic() ) {
        return std::vector<enchant_cache> {};
    }
    return item_self.relic_data->get_proc_enchantments();
}

std::vector<enchantment> ccb::domains::items::get_defined_enchantments( const item &item_self )
{
    if( !item_self.is_relic() || !item_self.type->relic_data ) {
        return std::vector<enchantment> {};
    }

    return item_self.type->relic_data->get_defined_enchantments();
}

double ccb::domains::items::calculate_by_enchantment_wield( const item &item_self,  const Character &owner, double modify,
        enchant_vals::mod value,
        bool round_value )
{
    double add_value = 0.0;
    double mult_value = 1.0;
    for( const enchant_cache &ench : ccb::domains::items::get_proc_enchantments( item_self ) ) {
        if( ench.active_wield() ) {
            add_value += ench.get_value_add( value );
            mult_value += ench.get_value_multiply( value );
        }
    }
    if( item_self.type->relic_data ) {
        for( const enchantment &ench : item_self.type->relic_data->get_defined_enchantments() ) {
            if( ench.active_wield() ) {
                add_value += ench.get_value_add( value, owner );
                mult_value += ench.get_value_multiply( value, owner );
            }
        }
    }
    modify += add_value;
    modify *= mult_value;
    if( round_value ) {
        modify = std::round( modify );
    }
    return modify;
}

book_proficiency_bonuses ccb::domains::items::get_book_proficiency_bonuses( const item &item_self )
{
    book_proficiency_bonuses ret;

    if( ccb::domains::items::is_estorage( item_self ) ) {
        for( const item *book : ccb::domains::items::ebooks( item_self ) ) {
            ret += ccb::domains::items::get_book_proficiency_bonuses( *(book) );
        }
    }

    if( !item_self.type->book ) {
        return ret;
    }
    for( const book_proficiency_bonus &bonus : item_self.type->book->proficiencies ) {
        ret.add( bonus );
    }
    return ret;
}

int ccb::domains::items::pages_in_book(  const itype &type )
{
    if( !type.book ) {
        return 0;
    }
    // an A4 sheet weights roughly 5 grams
    return std::max( 1, static_cast<int>( units::to_gram( type.weight ) / 5 ) );
}

int ccb::domains::items::get_chapters( const item &item_self )
{
    if( !item_self.type->book ) {
        return 0;
    }
    return item_self.type->book->chapters;
}

int ccb::domains::items::get_remaining_chapters( const item &item_self,  const Character &u )
{
    const itype_id &type = item_self.typeId();
    if( item_self.is_book() && type->book->generic ) {
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const std::string var = string_format( "remaining-chapters-%d", u.getID().get_value() );
        return item_self.get_var( var, ccb::domains::items::get_chapters( item_self ) );
    }
    const std::map<itype_id, int> &book_chapters = u.progression().book_chapters;
    auto find_chapters = book_chapters.find( type );
    if( find_chapters == book_chapters.end() ) {
        return ccb::domains::items::get_chapters( item_self );
    }
    return find_chapters->second;
}

void ccb::domains::items::mark_chapter_as_read( item &item_self,  Character &u )
{
    // books without chapters will always have remaining chapters == 0, so we don't need to store them
    if( item_self.is_book() && ccb::domains::items::get_chapters( item_self ) == 0 ) {
        return;
    }
    if( item_self.is_book() && item_self.type->book->generic ) {
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const std::string var = string_format( "remaining-chapters-%d", u.getID().get_value() );
        const int remain = std::max( 0, ccb::domains::items::get_remaining_chapters( item_self,  u ) - 1 );
        item_self.set_var( var, remain );
        return;
    }
    u.progression().book_chapters[item_self.typeId()] = std::max( 0, ccb::domains::items::get_remaining_chapters( item_self,  u ) - 1 );
}

std::set<recipe_id> ccb::domains::items::get_saved_recipes( const item &item_self )
{
    if( ccb::domains::items::is_broken_on_active( item_self ) ) {
        return {};
    }
    if( ccb::domains::items::is_estorage( item_self ) && efile_activity_actor::edevice_has_use( (&item_self) ) ) {
        const item *recipe_catalog = ccb::domains::items::get_recipe_catalog( item_self );
        if( recipe_catalog != nullptr ) {
            return ccb::domains::items::get_saved_recipes( *(recipe_catalog) );
        }
    }
    std::set<recipe_id> result;
    for( const std::string &rid_str : string_split( item_self.get_var( "EIPC_RECIPES" ), ',' ) ) {
        const recipe_id rid( rid_str );
        if( rid.is_empty() ) {
            continue;
        }
        if( !rid.is_valid() ) {
            DebugLog( D_WARNING, D_GAME ) << item_self.type->get_id().str() <<
            " contained invalid recipe id '" << rid.str() << "'";
            continue;
        }
        result.emplace( rid );
    }
    return result;
}

void ccb::domains::items::set_saved_recipes( item &item_self,  const std::set<recipe_id> &recipes )
{
    const std::string csv = string_join( recipes, "," );
    item_self.set_var( "EIPC_RECIPES", csv );
    // Compute from the persisted CSV so the cache reflects steady-state validity,
    // not transient state like is_broken_on_active().
    item_self.set_var( "EIPC_RECIPES_count", ccb::internal::item_core_split::count_valid_recipes( csv ) );
}

void ccb::domains::items::generate_recipes( item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    const memory_card_info *mmd = item_self.type->memory_card_data ? &*item_self.type->memory_card_data : nullptr;
    std::set<recipe_id> saved_recipes = ccb::domains::items::get_saved_recipes( item_self );
    if( mmd != nullptr ) {
        std::set<recipe_id> candidates;
        for( const auto& [rid, r] : recipe_dict ) {
            if( r.never_learn || r.obsolete || mmd->recipes_categories.count( r.category ) == 0 ||
                saved_recipes.count( rid ) ||
                r.difficulty > mmd->recipes_level_max || r.difficulty < mmd->recipes_level_min ||
                ( r.has_flag( "SECRET" ) && !mmd->secret_recipes ) ) {
                continue;
            }
            candidates.emplace( rid );
        }
        const int recipe_num = ccb::sim::random::range( world,  1, mmd->recipes_amount );
        for( int i = 0; i < recipe_num && !candidates.empty(); i++ ) {
            const recipe_id rid = random_entry_removed( world,  candidates );
            saved_recipes.emplace( rid );
        }
        ccb::domains::items::set_saved_recipes( item_self,  saved_recipes );
    }
}
std::vector<std::pair<const recipe *, int>> ccb::domains::items::get_available_recipes( const item &item_self, 
    const Character &u )
{
    std::vector<std::pair<const recipe *, int>> recipe_entries;
    if( item_self.is_book() ) {
        if( !u.has_identified( item_self.typeId() ) ) {
            return {};
        }

        for( const islot_book::recipe_with_description_t &elem : item_self.type->book->recipes ) {
            if( u.get_knowledge_level( elem.recipe->skill_used ) >= elem.skill_level ) {
                recipe_entries.emplace_back( elem.recipe, elem.skill_level );
            }
        }
    } else {
        for( const recipe_id &rid : ccb::domains::items::get_saved_recipes( item_self ) ) {
            const recipe *r = &rid.obj();
            if( u.get_knowledge_level( r->skill_used ) >= r->difficulty ) {
                recipe_entries.emplace_back( r, r->difficulty );
            }
        }
    }
    return recipe_entries;
}

const material_type &ccb::domains::items::get_random_material( const item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    std::vector<material_id> matlist;
    const std::map<material_id, int> &mats = item_self.made_of();
    matlist.reserve( mats.size() );
    for( const std::pair<const material_id, int> &mat : mats ) {
        matlist.emplace_back( mat.first );
    }
    return *random_entry( world,  matlist, material_id::NULL_ID() );
}

const material_type &ccb::domains::items::get_base_material( const item &item_self )
{
    // Monsters corpses are made out of what the monster is made of.
    // Corpses don't usally have specific itypes.
    if( item_self.is_corpse() && ccb::domains::items::get_corpse_mon( item_self ) ) {
        return ccb::domains::items::get_corpse_mon( item_self )->mat.begin()->first.obj();
    }
    return item_self.type->get_base_material();
}

bool operator<( const item &item_self, const item &other )
{
    const item_category &cat_a = ccb::domains::items::get_category_of_contents( item_self );
    const item_category &cat_b = ccb::domains::items::get_category_of_contents( other );
    if( cat_a != cat_b ) {
        return cat_a < cat_b;
    } else {

        if( item_self.typeId() == other.typeId() ) {
            if( ccb::domains::items::is_money( item_self ) ) {
                return item_self.charges > other.charges;
            }
            return item_self.charges < other.charges;
        } else {
            std::string n1 = item_self.type->nname( 1 );
            std::string n2 = other.type->nname( 1 );
            return localized_compare( n1, n2 );
        }
    }
}

std::vector<const item *> ccb::domains::items::softwares( const item &item_self )
{
    return item_self.get_contents().softwares();
}

std::vector<const item *> ccb::domains::items::ebooks( const item &item_self )
{
    return item_self.get_contents().ebooks();
}

std::vector< item *> ccb::domains::items::efiles( item &item_self )
{
    return item_self.get_contents().efiles();
}

std::vector<const item *> ccb::domains::items::efiles( const item &item_self )
{
    return item_self.get_contents().efiles();
}

const use_function *item::get_use( const std::string &use_name ) const
{
    const use_function *fun = nullptr;
    visit_items(
    [&fun, &use_name]( const item * it, auto ) {
        if( it == nullptr ) {
            return VisitResponse::SKIP;
        }
        fun = ccb::domains::items::get_use_internal( *(it),  use_name );
        if( fun != nullptr ) {
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );

    return fun;
}

const use_function *ccb::domains::items::get_use_internal( const item &item_self,  const std::string &use_name )
{
    if( item_self.type != nullptr ) {
        return item_self.type->get_use( use_name );
    }
    return nullptr;
}

template<typename Item>
static Item *get_usable_item_helper( Item &self, const std::string &use_name )
{
    Item *ret = nullptr;
    self.visit_items(
    [&ret, &use_name]( item * it, auto ) {
        if( it == nullptr ) {
            return VisitResponse::SKIP;
        }
        if( ccb::domains::items::get_use_internal( *(it),  use_name ) ) {
            ret = it;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );

    return ret;
}

const item *ccb::domains::items::get_usable_item( const item &item_self,  const std::string &use_name )
{
    return get_usable_item_helper( item_self, use_name );
}

item *ccb::domains::items::get_usable_item( item &item_self,  const std::string &use_name )
{
    return get_usable_item_helper( item_self, use_name );
}

itype_id item::typeId() const
{
    return type ? type->get_id() : itype_id::NULL_ID();
}

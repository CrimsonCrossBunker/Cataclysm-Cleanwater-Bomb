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
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/character.h"
#include "sim/world/world_runtime.h"


static const ammotype ammo_money( "money" );
static const item_category_id item_category_software( "software" );
static const itype_id itype_cash_card( "cash_card" );
static const itype_id itype_efile_photos( "efile_photos" );
static const itype_id itype_efile_recipes( "efile_recipes" );

bool ccb::domains::items::can_revive( const item &item_self )
{
    return item_self.is_corpse() && ( item_self.runtime_state().corpse_ptr()->has_flag( mon_flag_REVIVES ) || item_self.has_var( "zombie_form" ) ) &&
           item_self.damage() < item_self.max_damage() &&
           !( item_self.has_flag( flag_FIELD_DRESS ) || item_self.has_flag( flag_FIELD_DRESS_FAILED ) ||
              item_self.has_flag( flag_QUARTERED ) ||
              item_self.has_flag( flag_SKINNED ) || item_self.has_flag( flag_PULPED ) ||
              ( item_self.has_flag( flag_FROZEN ) && !item_self.runtime_state().corpse_ptr()->has_flag( mon_flag_DORMANT ) ) );
}

bool ccb::domains::items::ready_to_revive( const item &item_self,  map &here, const tripoint_bub_ms &pos )
{
    if( !ccb::domains::items::can_revive( item_self ) ) {
        return false;
    }
    if( here.veh_at( pos ) ) {
        return false;
    }
    if( !calendar::once_every( here.world(), 1_seconds ) ) {
        return false;
    }
    int age_in_hours = to_hours<int>( ccb::domains::items::age( item_self,
                                      calendar::now( here.world() ) ) );
    age_in_hours -= static_cast<int>( static_cast<float>( item_self.burnt ) /
                                      ( item_self.volume() / 250_ml ) );
    if( item_self.damage_level() > 0 ) {
        age_in_hours /= ( item_self.damage_level() + 1 );
    }
    int rez_factor = 48 - age_in_hours;

    // Arbitrary limit allowing you to take breaks to eat, instruct companions, etc., but not long enough to
    // easily be abused to keep corpses from rising as a strategy.
    bool butchery_block = calendar::now( here.world() ) -
                          ( calendar::start_of_cataclysm_for( here.world() ) +
                            time_duration::from_turns<double>(
                                item_self.get_var( butcher_progress_time_var(), 0.0 ) ) ) < 30_minutes;
    if( age_in_hours > 6 && !butchery_block && ( rez_factor <= 0 ||
            ccb::sim::random::chance( here.world(),  rez_factor ) ) ) {
        // If we're a special revival zombie, wait to get up until the player is nearby.
        const bool isReviveSpecial = item_self.has_flag( flag_REVIVE_SPECIAL );
        if( isReviveSpecial ) {
            const Character *const player_character =
                here.world() != nullptr ? here.world()->primary_character() : nullptr;
            if( player_character == nullptr ) {
                return false;
            }
            const int distance = rl_dist( pos, player_character->pos_bub() );
            if( distance > 3 ) {
                return false;
            }
            if( !ccb::sim::random::chance( here.world(),  distance + 1 ) ) {
                return false;
            }
        }

        return true;
    }
    return false;
}

bool ccb::domains::items::is_money( const item &item_self )
{
    return ccb::domains::items::is_money( item_self,  item_self.ammo_types() );
}

bool ccb::domains::items::is_money( const item & /*item_self*/,  const std::set<ammotype> &ammo )
{
    return ammo.count( ammo_money );
}

bool item::is_cash_card() const
{
    return typeId() == itype_cash_card;
}

bool ccb::domains::items::is_estorage( const item &item_self )
{
    return item_self.get_contents().has_pocket_type( pocket_type::E_FILE_STORAGE );
}

bool ccb::domains::items::is_estorage_usable( const item &item_self,  const Character &who )
{
    return ccb::domains::items::is_estorage( item_self ) && ccb::domains::items::is_browsed( item_self ) && efile_activity_actor::edevice_has_use( (&item_self) ) &&
           ccb::domains::items::ammo_sufficient( item_self,  &who );
}

bool ccb::domains::items::is_estorable( const item &item_self )
{
    return item_self.has_flag( flag_E_STORABLE ) || item_self.has_flag( flag_E_STORABLE_EXCLUSIVE ) || item_self.is_book();
}

bool ccb::domains::items::is_estorable_exclusive( const item &item_self )
{
    return item_self.has_flag( flag_E_STORABLE_EXCLUSIVE );
}

bool ccb::domains::items::is_browsed( const item &item_self )
{
    return item_self.get_var( "browsed", "false" ) == "true";
}

void ccb::domains::items::set_browsed( item &item_self,  bool browsed )
{
    if( browsed ) {
        item_self.set_var( "browsed", "true" );
    } else {
        item_self.set_var( "browsed", "false" );
    }
}

bool ccb::domains::items::is_ecopiable( const item &item_self )
{
    return item_self.has_flag( flag_E_COPIABLE ) || ( item_self.is_book() && !item_self.type->book->generic );
}

bool ccb::domains::items::efiles_all_browsed( const item &item_self )
{
    if( ccb::domains::items::is_browsed( item_self ) ) {
        return true;
    }
    std::vector<const item *> all_efiles = ccb::domains::items::efiles( item_self );
    if( !all_efiles.empty() ) {
        for( const item *i : all_efiles ) {
            if( !ccb::domains::items::is_browsed( *(i) ) ) {
                return false;
            }
        }
    }
    return true;
}

units::ememory ccb::domains::items::ememory_size( const item &item_self )
{
    units::ememory ememory_return = item_self.type->ememory_size;
    if( item_self.typeId() == itype_efile_recipes ) {
        if( ccb::domains::items::is_broken_on_active( item_self ) ) {
            return 0_KB;
        }
        // Reading a cached count avoids parsing EIPC_RECIPES and validating
        // every recipe_id in stacks_with.
        int n;
        if( item_self.has_var( "EIPC_RECIPES_count" ) ) {
            n = static_cast<int>( item_self.get_var( "EIPC_RECIPES_count", 0.0 ) );
        } else {
            n = ccb::internal::item_core_split::count_valid_recipes( item_self.get_var( "EIPC_RECIPES" ) );
            const_cast<item *>( (&item_self) )->set_var( "EIPC_RECIPES_count", n );
        }
        ememory_return *= n;
    } else if( item_self.typeId() == itype_efile_photos ) {
        ememory_return *= ccb::domains::items::total_photos( item_self );
    }
    return ememory_return;
}

units::ememory ccb::domains::items::occupied_ememory( const item &item_self )
{
    return item_self.get_contents().occupied_ememory();
}

units::ememory ccb::domains::items::total_ememory( const item &item_self )
{
    std::vector<const item_pocket *> pockets = item_self.get_contents().get_pockets( []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::E_FILE_STORAGE );
    } );
    if( pockets.size() > 1 ) {
        debugmsg( "no more than one E_FILE_STORAGE pocket is allowed" );
    }
    if( pockets.empty() ) {
        return 0_KB;
    }
    return pockets.back()->get_pocket_data()->ememory_max;
}

units::ememory ccb::domains::items::remaining_ememory( const item &item_self )
{
    return ccb::domains::items::total_ememory( item_self ) - ccb::domains::items::occupied_ememory( item_self );
}

item *ccb::domains::items::get_recipe_catalog( item &item_self )
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        cata::value_ptr<memory_card_info> recipe_gen = i.typeId()->memory_card_data;
        if( recipe_gen ) {
            return true;
        }
        return false;
    };
    if( filter( item_self ) ) {
        return (&item_self);
    }
    return item_self.get_contents().get_item_with( filter );
}

const item *ccb::domains::items::get_recipe_catalog( const item &item_self )
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        cata::value_ptr<memory_card_info> recipe_gen = i.typeId()->memory_card_data;
        if( recipe_gen ) {
            return true;
        }
        return false;
    };
    if( filter( item_self ) ) {
        return (&item_self);
    }
    return item_self.get_contents().get_item_with( filter );
}

item *ccb::domains::items::get_photo_gallery( item &item_self )
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        return i.typeId() == itype_efile_photos;
    };
    return item_self.get_contents().get_item_with( filter );
}

const item *ccb::domains::items::get_photo_gallery( const item &item_self )
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        return i.typeId() == itype_efile_photos;
    };
    return item_self.get_contents().get_item_with( filter );
}

int ccb::domains::items::total_photos( const item &item_self )
{
    // Reading a cached count avoids reparsing the JSON blob in stacks_with.
    const auto count_for = [&item_self]( const std::string & var_name ) -> int {
        const std::string count_var = var_name + "_count";
        if( item_self.has_var( count_var ) )
        {
            return static_cast<int>( item_self.get_var( count_var, 0.0 ) );
        }
        std::vector<item::extended_photo_def> v;
        ccb::domains::items::read_extended_photos( item_self,  v, var_name, true );
        const int n = static_cast<int>( v.size() );
        const_cast<item *>( (&item_self) )->set_var( count_var, n );
        return n;
    };
    return count_for( "CAMERA_EXTENDED_PHOTOS" ) + count_for( "CAMERA_MONSTER_PHOTOS" );
}

bool ccb::domains::items::is_software( const item &item_self )
{
    return item_self.type->category_force == item_category_software;
}

bool ccb::domains::items::made_of_any_food_components( const item &item_self,  bool deep_search )
{
    if( item_self.components.empty() ) {
        return false;
    }

    for( const std::pair<itype_id, std::vector<item>> pair : item_self.components ) {
        for( const item &it : pair.second ) {
            if( it.is_food() || ( deep_search && ccb::domains::items::made_of_any_food_components( it,  deep_search ) ) ) {
                return true;
            }
        }
    }
    return false;
}

bool item::count_by_charges() const
{
    return type->count_by_charges();
}

bool ccb::domains::items::is_stackable( const item &item_self )
{
    return item_self.type->is_stackable();
}

void ccb::domains::items::compress_charges_or_liquid( item &item_self,  int &compcount )
{
    if( item_self.count_by_charges() || item_self.made_of( phase_id::LIQUID ) ) {
        item_self.charges = compcount;
        compcount = 1;
    } else if( !ccb::domains::items::craft_has_charges( item_self ) && item_self.charges > 0 ) {
        // tools that can be unloaded should be created unloaded,
        // tools that can't be unloaded will keep their default charges.
        item_self.charges = 0;
    }
}

int item::count() const
{
    return count_by_charges() ? charges : 1;
}

bool ccb::domains::items::craft_has_charges( const item &item_self )
{
    return item_self.count_by_charges() || item_self.ammo_types().empty();
}

bool ccb::domains::items::is_two_handed( const item &item_self,  const Character &guy )
{
    if( item_self.has_flag( flag_ALWAYS_TWOHAND ) ) {
        return true;
    }
    ///\EFFECT_STR determines which weapons can be wielded with one hand
    return ( ( item_self.weight() / 113_gram ) > ccb::domains::character::get_arm_str( guy ) * 4 );
}

const std::map<material_id, int> &item::made_of() const
{
    if( is_corpse() ) {
        return runtime_state_.corpse_ptr()->mat;
    }
    return type->materials;
}

std::vector<const material_type *> ccb::domains::items::made_of_types( const item &item_self )
{
    std::vector<const material_type *> material_types_composed_of;
    if( item_self.is_corpse() ) {
        for( const auto &mat_id : item_self.made_of() ) {
            material_types_composed_of.push_back( &mat_id.first.obj() );
        }
    } else {
        for( const auto &mat_id : item_self.type->materials ) {
            material_types_composed_of.push_back( &mat_id.first.obj() );
        }
    }
    return material_types_composed_of;
}

bool ccb::domains::items::made_of_any( const item &item_self,  const std::set<material_id> &mat_idents )
{
    const std::map<material_id, int> &mats = item_self.made_of();
    if( mats.empty() ) {
        return false;
    }

    return std::any_of( mats.begin(),
    mats.end(), [&mat_idents]( const std::pair<material_id, int> &e ) {
        return mat_idents.count( e.first );
    } );
}

bool ccb::domains::items::only_made_of( const item &item_self,  const std::set<material_id> &mat_idents )
{
    const std::map<material_id, int> &mats = item_self.made_of();
    if( mats.empty() ) {
        return false;
    }

    return std::all_of( mats.begin(),
    mats.end(), [&mat_idents]( const std::pair<material_id, int> &e ) {
        return mat_idents.count( e.first );
    } );
}

int item::made_of( const material_id &mat_ident ) const
{
    const std::map<material_id, int> &materials = made_of();
    auto mat = materials.find( mat_ident );
    if( mat == materials.end() ) {
        return 0;
    }
    return mat->second;
}

bool item::made_of( phase_id phase ) const
{
    if( is_null() ) {
        return false;
    }
    return runtime_state_.current_phase == phase;
}

bool item::made_of_from_type( phase_id phase ) const
{
    if( is_null() ) {
        return false;
    }
    return type->phase == phase;
}

bool ccb::domains::items::conductive( const item &item_self )
{
    if( item_self.is_null() ) {
        return false;
    }

    if( item_self.has_flag( flag_CONDUCTIVE ) ) {
        return true;
    }

    if( item_self.has_flag( flag_NONCONDUCTIVE ) ) {
        return false;
    }

    // If any material has electricity resistance equal to or lower than flesh (1) we are conductive.
    const std::vector<const material_type *> &mats = ccb::domains::items::made_of_types( item_self );
    return std::any_of( mats.begin(), mats.end(), []( const material_type * mt ) {
        return mt->is_conductive();
    } );
}

void ccb::domains::items::select_itype_variant( item &item_self,
        const ccb::sim::WorldRuntime *world )
{
    // Empty/null items are also reconstruction placeholders. An empty choice
    // must not consume gameplay RNG merely because a replica is deserialized.
    if( item_self.type->variants.empty() ) {
        return;
    }
    weighted_int_list<std::string> variants;
    for( const itype_variant_data &iv : item_self.type->variants ) {
        variants.add( iv.id, iv.weight );
    }

    const std::string *selected = variants.pick( ccb::sim::random::bits( world ) );
    if( !selected ) {
        // No variants exist
        return;
    }

    ccb::domains::items::set_itype_variant( item_self,  *selected, world );
}

bool ccb::domains::items::can_have_itype_variant( const item &item_self )
{
    return !item_self.type->variants.empty();
}

bool ccb::domains::items::possible_itype_variant( const item &item_self,  const std::string &test )
{
    if( !ccb::domains::items::can_have_itype_variant( item_self ) ) {
        return false;
    }

    const auto variant_looking_for = [&test]( const itype_variant_data & variant ) {
        return variant.id == test;
    };

    return std::find_if( item_self.type->variants.begin(), item_self.type->variants.end(),
                         variant_looking_for ) != item_self.type->variants.end();
}

bool ccb::domains::items::has_itype_variant( const item &item_self,  bool check_option )
{
    return ccb::domains::items::has_itype_variant( item_self, check_option,
            item_self.runtime_state().world );
}

bool ccb::domains::items::has_itype_variant( const item &item_self,  bool check_option,
        const ccb::sim::WorldRuntime *world )
{
    if( item_self.runtime_state()._itype_variant == nullptr ) {
        return false;
    } else if( !check_option ) {
        return true;
    }

    switch( item_self.type->variant_kind ) {
        case itype_variant_kind::gun:
            return options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                    "SHOW_GUN_VARIANTS" );
        case itype_variant_kind::drug:
            return options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                    "SHOW_DRUG_VARIANTS" );
        default:
            return true;
    }
    return false;
}

const itype_variant_data &ccb::domains::items::itype_variant( const item &item_self )
{
    return *item_self.runtime_state()._itype_variant;
}

void ccb::domains::items::set_itype_variant( item &item_self,  const std::string &variant,
        const ccb::sim::WorldRuntime *world )
{
    if( variant.empty() || item_self.type->variants.empty() ) {
        return;
    }

    if( variant == "<any>" ) {
        ccb::domains::items::select_itype_variant( item_self, world );
        return;
    }

    for( const itype_variant_data &option : item_self.type->variants ) {
        if( option.id == variant ) {
            item_self.runtime_state()._itype_variant = &option;
            if( option.expand_snippets ) {
                item_self.set_var( "description",
                                   SNIPPET.expand( ccb::domains::items::variant_description( item_self ),
                                                   world ) );
            }
            return;
        }
    }

    debugmsg( "item '%s' has no variant '%s'!", item_self.typeId().str(), variant );
}

std::string ccb::domains::items::variant_description( const item &item_self )
{
    if( !ccb::domains::items::has_itype_variant( item_self ) ) {
        return "";
    }

    // append the description instead of fully overwriting it
    if( ccb::domains::items::itype_variant( item_self ).append ) {
        return string_format( pgettext( "variant description", "%s  %s" ), item_self.type->description.translated(),
                              ccb::domains::items::itype_variant( item_self ).alt_description.translated() );
    } else {
        return ccb::domains::items::itype_variant( item_self ).alt_description.translated();
    }
}

void ccb::domains::items::clear_itype_variant( item &item_self )
{
    item_self.runtime_state()._itype_variant = nullptr;
}

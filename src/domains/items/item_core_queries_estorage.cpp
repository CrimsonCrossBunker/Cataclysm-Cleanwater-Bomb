#include "item.h"
#include "item_core_internal.h"

#include <cata_lazy.h>
#include <crafting_enums.h>
#include <global_vars.h>
#include <item_components.h>
#include <item_contents.h>
#include <item_location.h>
#include <item_pocket.h>
#include <item_uid.h>
#include <math_parser_diag_value.h>
#include <safe_reference.h>
#include <type_id.h>
#include <visitable.h>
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

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "avatar.h"
#include "bionics.h"
#include "butchery.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "color.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "craft_command.h"
#include "creature.h"
#include "debug.h"
#include "effect.h" // for weed_msg
#include "enum_bitset.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "field_type.h"
#include "flag.h"
#include "flat_set.h"
#include "game.h"
#include "game_constants.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "mill.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_tname.h"
#include "item_transformation.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "localized_comparator.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "martialarts.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "recipe.h"
#include "recipe_dictionary.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "stomach.h"
#include "string_formatter.h"
#include "subbodypart.h"
#include "text_snippets.h"
#include "trait_group.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"
#include "weighted_list.h"


static const ammotype ammo_money( "money" );
static const item_category_id item_category_software( "software" );
static const itype_id itype_cash_card( "cash_card" );
static const itype_id itype_efile_photos( "efile_photos" );
static const itype_id itype_efile_recipes( "efile_recipes" );

bool item::can_revive() const
{
    return is_corpse() && ( corpse->has_flag( mon_flag_REVIVES ) || has_var( "zombie_form" ) ) &&
           damage() < max_damage() &&
           !( has_flag( flag_FIELD_DRESS ) || has_flag( flag_FIELD_DRESS_FAILED ) ||
              has_flag( flag_QUARTERED ) ||
              has_flag( flag_SKINNED ) || has_flag( flag_PULPED ) ||
              ( has_flag( flag_FROZEN ) && !corpse->has_flag( mon_flag_DORMANT ) ) );
}

bool item::ready_to_revive( map &here, const tripoint_bub_ms &pos ) const
{
    if( !can_revive() ) {
        return false;
    }
    if( here.veh_at( pos ) ) {
        return false;
    }
    if( !calendar::once_every( 1_seconds ) ) {
        return false;
    }
    int age_in_hours = to_hours<int>( age() );
    age_in_hours -= static_cast<int>( static_cast<float>( burnt ) / ( volume() / 250_ml ) );
    if( damage_level() > 0 ) {
        age_in_hours /= ( damage_level() + 1 );
    }
    int rez_factor = 48 - age_in_hours;

    // Arbitrary limit allowing you to take breaks to eat, instruct companions, etc., but not long enough to
    // easily be abused to keep corpses from rising as a strategy.
    bool butchery_block = calendar::turn - ( calendar::start_of_cataclysm +
        time_duration::from_turns<double>(
            get_var( butcher_progress_time_var(), 0.0 ) ) ) < 30_minutes;
    if( age_in_hours > 6 && !butchery_block && ( rez_factor <= 0 || one_in( rez_factor ) ) ) {
        // If we're a special revival zombie, wait to get up until the player is nearby.
        const bool isReviveSpecial = has_flag( flag_REVIVE_SPECIAL );
        if( isReviveSpecial ) {
            const int distance = rl_dist( pos, get_player_character().pos_bub() );
            if( distance > 3 ) {
                return false;
            }
            if( !one_in( distance + 1 ) ) {
                return false;
            }
        }

        return true;
    }
    return false;
}

bool item::is_money() const
{
    return is_money( ammo_types() );
}

bool item::is_money( const std::set<ammotype> &ammo ) const
{
    return ammo.count( ammo_money );
}

bool item::is_cash_card() const
{
    return typeId() == itype_cash_card;
}

bool item::is_estorage() const
{
    return contents.has_pocket_type( pocket_type::E_FILE_STORAGE );
}

bool item::is_estorage_usable( const Character &who ) const
{
    return is_estorage() && is_browsed() && efile_activity_actor::edevice_has_use( this ) &&
           ammo_sufficient( &who );
}

bool item::is_estorable() const
{
    return has_flag( flag_E_STORABLE ) || has_flag( flag_E_STORABLE_EXCLUSIVE ) || is_book();
}

bool item::is_estorable_exclusive() const
{
    return has_flag( flag_E_STORABLE_EXCLUSIVE );
}

bool item::is_browsed() const
{
    return get_var( "browsed", "false" ) == "true";
}

void item::set_browsed( bool browsed )
{
    if( browsed ) {
        set_var( "browsed", "true" );
    } else {
        set_var( "browsed", "false" );
    }
}

bool item::is_ecopiable() const
{
    return has_flag( flag_E_COPIABLE ) || ( is_book() && !type->book->generic );
}

bool item::efiles_all_browsed() const
{
    if( is_browsed() ) {
        return true;
    }
    std::vector<const item *> all_efiles = efiles();
    if( !all_efiles.empty() ) {
        for( const item *i : all_efiles ) {
            if( !i->is_browsed() ) {
                return false;
            }
        }
    }
    return true;
}

units::ememory item::ememory_size() const
{
    units::ememory ememory_return = type->ememory_size;
    if( typeId() == itype_efile_recipes ) {
        if( is_broken_on_active() ) {
            return 0_KB;
        }
        // Reading a cached count avoids parsing EIPC_RECIPES and validating
        // every recipe_id in stacks_with.
        int n;
        if( has_var( "EIPC_RECIPES_count" ) ) {
            n = static_cast<int>( get_var( "EIPC_RECIPES_count", 0.0 ) );
        } else {
            n = ccb::internal::item_core_split::count_valid_recipes( get_var( "EIPC_RECIPES" ) );
            const_cast<item *>( this )->set_var( "EIPC_RECIPES_count", n );
        }
        ememory_return *= n;
    } else if( typeId() == itype_efile_photos ) {
        ememory_return *= total_photos();
    }
    return ememory_return;
}

units::ememory item::occupied_ememory() const
{
    return contents.occupied_ememory();
}

units::ememory item::total_ememory() const
{
    std::vector<const item_pocket *> pockets = contents.get_pockets( []( item_pocket const & pocket ) {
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

units::ememory item::remaining_ememory() const
{
    return total_ememory() - occupied_ememory();
}

item *item::get_recipe_catalog()
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        cata::value_ptr<memory_card_info> recipe_gen = i.typeId()->memory_card_data;
        if( recipe_gen ) {
            return true;
        }
        return false;
    };
    if( filter( *this ) ) {
        return this;
    }
    return get_contents().get_item_with( filter );
}

const item *item::get_recipe_catalog() const
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        cata::value_ptr<memory_card_info> recipe_gen = i.typeId()->memory_card_data;
        if( recipe_gen ) {
            return true;
        }
        return false;
    };
    if( filter( *this ) ) {
        return this;
    }
    return get_contents().get_item_with( filter );
}

item *item::get_photo_gallery()
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        return i.typeId() == itype_efile_photos;
    };
    return get_contents().get_item_with( filter );
}

const item *item::get_photo_gallery() const
{
    const std::function<bool( const item &i )> filter = []( const item & i ) {
        return i.typeId() == itype_efile_photos;
    };
    return get_contents().get_item_with( filter );
}

int item::total_photos() const
{
    // Reading a cached count avoids reparsing the JSON blob in stacks_with.
    const auto count_for = [this]( const std::string & var_name ) -> int {
        const std::string count_var = var_name + "_count";
        if( has_var( count_var ) )
        {
            return static_cast<int>( get_var( count_var, 0.0 ) );
        }
        std::vector<item::extended_photo_def> v;
        read_extended_photos( v, var_name, true );
        const int n = static_cast<int>( v.size() );
        const_cast<item *>( this )->set_var( count_var, n );
        return n;
    };
    return count_for( "CAMERA_EXTENDED_PHOTOS" ) + count_for( "CAMERA_MONSTER_PHOTOS" );
}

bool item::is_software() const
{
    return type->category_force == item_category_software;
}

bool item::made_of_any_food_components( bool deep_search ) const
{
    if( components.empty() ) {
        return false;
    }

    for( const std::pair<itype_id, std::vector<item>> pair : components ) {
        for( const item &it : pair.second ) {
            if( it.is_food() || ( deep_search && it.made_of_any_food_components( deep_search ) ) ) {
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

bool item::is_stackable() const
{
    return type->stackable_;
}

void item::compress_charges_or_liquid( int &compcount )
{
    if( count_by_charges() || made_of( phase_id::LIQUID ) ) {
        charges = compcount;
        compcount = 1;
    } else if( !craft_has_charges() && charges > 0 ) {
        // tools that can be unloaded should be created unloaded,
        // tools that can't be unloaded will keep their default charges.
        charges = 0;
    }
}

int item::count() const
{
    return count_by_charges() ? charges : 1;
}

bool item::craft_has_charges() const
{
    return count_by_charges() || ammo_types().empty();
}

bool item::is_two_handed( const Character &guy ) const
{
    if( has_flag( flag_ALWAYS_TWOHAND ) ) {
        return true;
    }
    ///\EFFECT_STR determines which weapons can be wielded with one hand
    return ( ( weight() / 113_gram ) > guy.get_arm_str() * 4 );
}

const std::map<material_id, int> &item::made_of() const
{
    if( is_corpse() ) {
        return corpse->mat;
    }
    return type->materials;
}

std::vector<const material_type *> item::made_of_types() const
{
    std::vector<const material_type *> material_types_composed_of;
    if( is_corpse() ) {
        for( const auto &mat_id : made_of() ) {
            material_types_composed_of.push_back( &mat_id.first.obj() );
        }
    } else {
        for( const auto &mat_id : type->materials ) {
            material_types_composed_of.push_back( &mat_id.first.obj() );
        }
    }
    return material_types_composed_of;
}

bool item::made_of_any( const std::set<material_id> &mat_idents ) const
{
    const std::map<material_id, int> &mats = made_of();
    if( mats.empty() ) {
        return false;
    }

    return std::any_of( mats.begin(),
    mats.end(), [&mat_idents]( const std::pair<material_id, int> &e ) {
        return mat_idents.count( e.first );
    } );
}

bool item::only_made_of( const std::set<material_id> &mat_idents ) const
{
    const std::map<material_id, int> &mats = made_of();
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
    return current_phase == phase;
}

bool item::made_of_from_type( phase_id phase ) const
{
    if( is_null() ) {
        return false;
    }
    return type->phase == phase;
}

bool item::conductive() const
{
    if( is_null() ) {
        return false;
    }

    if( has_flag( flag_CONDUCTIVE ) ) {
        return true;
    }

    if( has_flag( flag_NONCONDUCTIVE ) ) {
        return false;
    }

    // If any material has electricity resistance equal to or lower than flesh (1) we are conductive.
    const std::vector<const material_type *> &mats = made_of_types();
    return std::any_of( mats.begin(), mats.end(), []( const material_type * mt ) {
        return mt->is_conductive();
    } );
}

void item::select_itype_variant()
{
    // Empty/null items are also reconstruction placeholders. An empty choice
    // must not consume gameplay RNG merely because a replica is deserialized.
    if( type->variants.empty() ) {
        return;
    }
    weighted_int_list<std::string> variants;
    for( const itype_variant_data &iv : type->variants ) {
        variants.add( iv.id, iv.weight );
    }

    const std::string *selected = variants.pick();
    if( !selected ) {
        // No variants exist
        return;
    }

    set_itype_variant( *selected );
}

bool item::can_have_itype_variant() const
{
    return !type->variants.empty();
}

bool item::possible_itype_variant( const std::string &test ) const
{
    if( !can_have_itype_variant() ) {
        return false;
    }

    const auto variant_looking_for = [&test]( const itype_variant_data & variant ) {
        return variant.id == test;
    };

    return std::find_if( type->variants.begin(), type->variants.end(),
                         variant_looking_for ) != type->variants.end();
}

bool item::has_itype_variant( bool check_option ) const
{
    if( _itype_variant == nullptr ) {
        return false;
    } else if( !check_option ) {
        return true;
    }

    switch( type->variant_kind ) {
        case itype_variant_kind::gun:
            return get_option<bool>( "SHOW_GUN_VARIANTS" );
        case itype_variant_kind::drug:
            return get_option<bool>( "SHOW_DRUG_VARIANTS" );
        default:
            return true;
    }
    return false;
}

const itype_variant_data &item::itype_variant() const
{
    return *_itype_variant;
}

void item::set_itype_variant( const std::string &variant )
{
    if( variant.empty() || type->variants.empty() ) {
        return;
    }

    if( variant == "<any>" ) {
        select_itype_variant();
        return;
    }

    for( const itype_variant_data &option : type->variants ) {
        if( option.id == variant ) {
            _itype_variant = &option;
            if( option.expand_snippets ) {
                set_var( "description", SNIPPET.expand( variant_description() ) );
            }
            return;
        }
    }

    debugmsg( "item '%s' has no variant '%s'!", typeId().str(), variant );
}

std::string item::variant_description() const
{
    if( !has_itype_variant() ) {
        return "";
    }

    // append the description instead of fully overwriting it
    if( itype_variant().append ) {
        return string_format( pgettext( "variant description", "%s  %s" ), type->description.translated(),
                              itype_variant().alt_description.translated() );
    } else {
        return itype_variant().alt_description.translated();
    }
}

void item::clear_itype_variant()
{
    _itype_variant = nullptr;
}

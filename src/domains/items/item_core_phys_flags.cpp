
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
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/character.h"
#include "sim/world/world_runtime.h"


static const itype_id itype_barrel_small( "barrel_small" );
static const quality_id qual_BOIL( "BOIL" );

units::length item::length() const
{
    if( made_of( phase_id::LIQUID ) || ( ccb::domains::items::is_soft( *this ) && ccb::domains::items::is_container_empty( *this ) ) ) {
        return 0_mm;
    }

    if( is_corpse() ) {
        return units::default_length_from_volume<int>( runtime_state_.corpse_ptr()->volume );
    }

    if( is_gun() ) {
        units::length length_adjusted = type->longest_side;

        //TODO: Unhardcode this now that integral_longest_side can be used
        if( ccb::domains::items::gunmod_find( *this,  itype_barrel_small ) ) {
            length_adjusted = type->longest_side - ccb::domains::items::sawn_off_reduction( *this  );
        }

        std::vector<const item *> mods = ccb::domains::items::gunmods( *this );
        // only the longest thing sticking off the gun matters for length adjustment
        // TODO: Differentiate from back end mods like stocks vs front end like bayonets and muzzle devices
        units::length max_length = 0_mm;
        units::length stock_length = 0_mm;
        units::length stock_accessory_length = 0_mm;
        for( const item *mod : mods ) {
            // stocks and accessories for stocks are added with whatever the longest thing on the front is
            // stock mount is added here for support for sawing off stocks
            if( mod->type->gunmod->location.str() == "stock mount" ) {
                if( has_flag( flag_REMOVED_STOCK ) ) {
                    // stock has been removed so slightly more length removed about 26cm
                    stock_length -= 26_cm;
                }
            } else if( mod->type->gunmod->location.str() == "stock" ) {
                stock_length = mod->type->integral_longest_side;
                if( has_flag( flag_COLLAPSED_STOCK ) || has_flag( flag_FOLDED_STOCK ) ) {
                    // stock is folded so need to reduce length

                    // folded stock length is estimated at about 20 cm, LOP for guns should be about
                    // 13.5 inches and a folding stock folds past the trigger and isn't perfectly efficient
                    stock_length -= 20_cm;
                }
            } else if( mod->type->gunmod->location.str() == "stock accessory" ) {
                stock_accessory_length = mod->type->integral_longest_side;
            } else {
                units::length l = mod->type->integral_longest_side;
                if( l > max_length ) {
                    max_length = l;
                }
            }
        }
        return length_adjusted + max_length + stock_length + stock_accessory_length;
    }

    units::length max = ccb::domains::items::is_soft( *this ) ? 0_mm : type->longest_side;
    max = std::max( contents.item_length_modifier(), max );
    return max;
}

units::volume ccb::domains::items::collapsed_volume_delta( const item &item_self )
{
    units::volume delta_volume = 0_ml;

    // COLLAPSIBLE_STOCK is the legacy version of this just here for mod support
    // TODO Remove at some point
    if( item_self.is_gun() && ( item_self.has_flag( flag_COLLAPSIBLE_STOCK ) || item_self.has_flag( flag_COLLAPSED_STOCK ) ||
                      item_self.has_flag( flag_REMOVED_STOCK ) ) ) {
        // consider only the base size of the gun (without mods)
        int tmpvol = item_self.get_var( "volume",
                              ( item_self.type->volume - item_self.type->gun->barrel_volume ) / 250_ml );
        if( tmpvol <= 3 ) {
            // intentional NOP
        } else if( tmpvol <= 5 ) {
            delta_volume = 250_ml;
        } else if( tmpvol <= 6 ) {
            delta_volume = 500_ml;
        } else if( tmpvol <= 9 ) {
            delta_volume = 750_ml;
        } else if( tmpvol <= 12 ) {
            delta_volume = 1000_ml;
        } else if( tmpvol <= 15 ) {
            delta_volume = 1250_ml;
        } else {
            delta_volume = 1500_ml;
        }
    }

    return delta_volume;
}

units::volume ccb::domains::items::corpse_volume( const item &item_self,  const mtype *corpse )
{
    units::volume corpse_volume = corpse->volume;
    if( item_self.has_flag( flag_QUARTERED ) ) {
        corpse_volume *= 0.25;
    }
    if( item_self.has_flag( flag_FIELD_DRESS ) || item_self.has_flag( flag_FIELD_DRESS_FAILED ) ) {
        corpse_volume *= 0.75;
    }
    if( item_self.has_flag( flag_GIBBED ) ) {
        corpse_volume *= 0.85;
    }
    if( item_self.has_flag( flag_SKINNED ) ) {
        corpse_volume *= 0.85;
    }
    if( corpse_volume > default_tile_volume ) {
        // Silently set volume so the corpse can still spawn but a mtype can have a volume > default_tile_volume
        corpse_volume = default_tile_volume;
    }
    if( corpse_volume > 0_ml ) {
        return corpse_volume;
    }
    debugmsg( "invalid monster volume for corpse of %s", corpse->id.str() );
    return 0_ml;
}

units::volume ccb::domains::items::base_volume( const item &item_self )
{
    if( item_self.is_null() ) {
        return 0_ml;
    }
    if( item_self.is_corpse() ) {
        return ccb::domains::items::corpse_volume( item_self,  item_self.runtime_state().corpse_ptr() );
    }

    if( item_self.is_craft() ) {
        units::volume ret = 0_ml;
        for( const item_components::type_vector_pair &tvp : item_self.components ) {
            for( const item &it : tvp.second ) {
                ret += ccb::domains::items::base_volume( it );
            }
        }
        return ret;
    }

    if( item_self.count_by_charges() && item_self.type->stack_size > 0 ) {
        if( item_self.type->volume % item_self.type->stack_size == 0_ml ) {
            return item_self.type->volume / item_self.type->stack_size;
        } else {
            return item_self.type->volume / item_self.type->stack_size + 1_ml;
        }
    }

    return item_self.type->volume;
}

units::volume item::volume( bool integral, bool ignore_contents, int charges_in_vol ) const
{
    charges_in_vol = charges_in_vol < 0 || charges_in_vol > charges ? charges : charges_in_vol;
    if( is_null() ) {
        return 0_ml;
    }

    if( is_corpse() ) {
        return ccb::domains::items::corpse_volume( *this,  runtime_state_.corpse_ptr() );
    }

    if( is_craft() ) {
        if( !runtime_state_.craft_data_->cached_volume ) {
            units::volume ret = 0_ml;
            for( const item_components::type_vector_pair &tvp : components ) {
                for( const item &it : tvp.second ) {
                    ret += it.volume();
                }
            }
            // 1 mL minimum craft volume to avoid 0 volume errors from practices or hammerspace
            runtime_state_.craft_data_->cached_volume = std::max( ret, 1_ml );
        }
        return *runtime_state_.craft_data_->cached_volume;
    }

    const int local_volume = get_var( "volume", -1 );
    units::volume ret;
    if( local_volume >= 0 ) {
        ret = local_volume * 250_ml;
    } else if( integral ) {
        ret = type->integral_volume;
    } else {
        ret = type->volume;
    }

    if( count_by_charges() || made_of( phase_id::LIQUID ) ) {
        units::quantity<int64_t, units::volume_in_milliliter_tag> num = ret * static_cast<int64_t>
            ( charges_in_vol );
        if( type->stack_size <= 0 ) {
            if( type->charges_default() <= 0 ) {
                debugmsg( "Item type %s has invalid default charges %d", typeId().str(), type->charges_default() );
            } else {
                debugmsg( "Item type %s has invalid stack_size %d", typeId().str(), type->stack_size );
            }
            ret = num;
        } else {
            ret = num / type->stack_size;
            if( num % type->stack_size != 0_ml ) {
                ret += 1_ml;
            }
        }
    }

    if( !ignore_contents ) {
        ret += contents.item_size_modifier();
    }

    // if it has additional pockets include the volume of those
    if( contents.has_additional_pockets() ) {
        ret += contents.get_additional_volume();
    }

    // TODO: do a check if the item is collapsed or not
    ret -= ccb::domains::items::collapsed_volume_delta( *this );

    if( is_gun() ) {
        for( const item *elem : ccb::domains::items::gunmods( *this ) ) {
            ret += elem->volume( true );
        }

        if( ccb::domains::items::gunmod_find( *this,  itype_barrel_small ) ) {
            ret -= type->gun->barrel_volume;
        }
    }

    return ret;
}

int ccb::domains::items::lift_strength( const item &item_self )
{
    const int mass = units::to_gram( item_self.weight() );
    return std::max( mass / 10000, 1 );
}

void ccb::domains::items::unset_flags( item &item_self )
{
    item_self.tags_state().item_tags.clear();
    item_self.tags_state().hot_flags_own = 0;
    item_self.tags_state().requires_tags_processing = true;
}

uint64_t item::combined_hot_flags() const
{
    return ( type ? type->hot_flag_bits : 0 ) | tags_state_.hot_flags_own | tags_state_.hot_flags_inherited;
}

bool item::has_own_flag( const flag_id &f ) const
{
    return tags_state_.item_tags.find( f ) != tags_state_.item_tags.end();
}

bool item::has_flag( const flag_id &f ) const
{
    if( !f.is_valid() ) {
        debugmsg( "Attempted to check invalid flag_id %s", f.str() );
        return false;
    }

    // Itype flags cover the common case; check them first.
    if( type->has_flag( f ) ) {
        return true;
    }
    if( tags_state_.inherited_tags_cache.find( f ) != tags_state_.inherited_tags_cache.end() ) {
        return true;
    }
    return has_own_flag( f );
}

item &item::set_flag( const flag_id &flag )
{
    if( flag.is_valid() ) {
        tags_state_.item_tags.insert( flag );
        tags_state_.hot_flags_own |= hot_bit_for( flag );
        ccb::domains::items::update_prefix_suffix_flags( *this,  flag );
        tags_state_.requires_tags_processing = true;
    } else {
        debugmsg( "Attempted to set invalid flag_id %s", flag.str() );
    }
    return *this;
}

bool ccb::domains::items::has_vitamin( const item &item_self,  const vitamin_id &v )
{
    if( !item_self.is_comestible() ) {
        return false;
    }
    const nutrients food_item = default_character_compute_effective_nutrients( item_self );
    for( auto const& [vit_id, amount] : food_item.vitamins() ) {
        if( vit_id == v ) {
            if( amount > 0 ) {
                return true;
            } else {
                break;
            }
        }
    }
    return false;
}

item &item::unset_flag( const flag_id &flag )
{
    tags_state_.item_tags.erase( flag );
    tags_state_.hot_flags_own &= ~hot_bit_for( flag );
    ccb::domains::items::update_prefix_suffix_flags( *this );
    tags_state_.requires_tags_processing = true;
    return *this;
}

item &ccb::domains::items::set_flag_recursive( item &item_self,  const flag_id &flag )
{
    item_self.set_flag( flag );
    for( item_components::type_vector_pair &tvp : item_self.components ) {
        for( item &it : tvp.second ) {
            ccb::domains::items::set_flag_recursive( it,  flag );
        }
    }
    return item_self;
}

const item::FlagsSetType &item::get_flags() const
{
    return tags_state_.item_tags;
}

const item::FlagsSetType &ccb::domains::items::get_prefix_flags( const item &item_self )
{
    return item_self.tags_state().prefix_tags_cache;
}

const item::FlagsSetType &ccb::domains::items::get_suffix_flags( const item &item_self )
{
    return item_self.tags_state().suffix_tags_cache;
}

bool ccb::domains::items::has_property( const item &item_self,  const std::string &prop )
{
    return item_self.type->properties.find( prop ) != item_self.type->properties.end();
}

std::string ccb::domains::items::get_property_string( const item &item_self,  const std::string &prop, const std::string &def )
{
    const auto it = item_self.type->properties.find( prop );
    return it != item_self.type->properties.end() ? it->second : def;
}

int64_t ccb::domains::items::get_property_int64_t( const item &item_self,  const std::string &prop, int64_t def )
{
    const auto it = item_self.type->properties.find( prop );
    if( it != item_self.type->properties.end() ) {
        char *e = nullptr;
        int64_t r = std::strtoll( it->second.c_str(), &e, 10 );
        if( !it->second.empty() && *e == '\0' ) {
            return r;
        }
        debugmsg( "invalid property '%s' for item '%s'", prop.c_str(), item_self.tname() );
    }
    return def;
}

bool ccb::domains::items::has_quality_nonrecursive( const item &item_self,  const quality_id &qual, int level )
{
    return ccb::domains::items::get_quality_nonrecursive( item_self,  qual ) >= level;
}

int ccb::domains::items::get_quality_nonrecursive( const item &item_self,  const quality_id &id, const bool strict_boiling )
{
    return ccb::domains::items::get_quality_nonrecursive( item_self, id, strict_boiling,
            item_self.runtime_state().world );
}

int ccb::domains::items::get_quality_nonrecursive( const item &item_self,  const quality_id &id,
        const bool strict_boiling, const ccb::sim::WorldRuntime *world )
{
    /**
     * EXCEPTION: Items with quality BOIL only count as such if they are empty.
     */
    if( strict_boiling && id == qual_BOIL && !item_self.get_contents().empty_container() ) {
        return INT_MIN;
    }

    int return_quality = INT_MIN;

    // Check for inherent item quality
    for( const auto &quality : item_self.type->qualities ) {
        if( quality.first == id ) {
            return_quality = quality.second.level;
        }
    }

    // If tool has charged qualities and enough charge to use at least once
    // (using ammo_remaining() with player character to include bionic/UPS power)
    const Character *const player_character = world != nullptr ? &world->player() : nullptr;
    if( !item_self.type->charged_qualities.empty() &&
        ccb::domains::items::ammo_sufficient( item_self, player_character ) ) {
        // see if any charged qualities are better than the current one
        for( const auto &quality : item_self.type->charged_qualities ) {
            if( quality.first == id ) {
                return_quality = std::max( return_quality, quality.second.level );
            }
        }
    }

    return return_quality;
}

int ccb::domains::items::get_quality( const item &item_self,  const quality_id &id, const bool strict_boiling )
{
    /**
     * EXCEPTION: Items with quality BOIL only count as such if they are empty.
     */
    if( strict_boiling && id == qual_BOIL && !item_self.get_contents().empty_container() ) {
        return INT_MIN;
    }

    // First check the item itself
    int return_quality = ccb::domains::items::get_quality_nonrecursive( item_self,  id, false );

    // If any contained item has a better quality, use that instead
    return_quality = std::max( return_quality, item_self.get_contents().best_quality( id ) );

    return return_quality;
}

float ccb::domains::items::get_quality_speed( const item &item_self,  const quality_id &id, int level,
                               const Character *crafter )
{
    // BOIL special case: empty containers only (mirrors get_quality)
    if( id == qual_BOIL && !item_self.get_contents().empty_container() ) {
        return 1.0f;
    }

    bool found = false;
    float best_speed = 1.0f;

    // Helper: consider a source that provides the quality at qual_level with speed s
    const auto consider = [&]( int qual_level, float s ) {
        if( qual_level >= level ) {
            if( !found || s < best_speed ) {
                best_speed = s;
                found = true;
            }
        }
    };

    // Inherent qualities
    auto it = item_self.type->qualities.find( id );
    if( it != item_self.type->qualities.end() ) {
        consider( it->second.level, it->second.speed );
    }

    // Charged qualities (only if crafter provided for ammo_sufficient check)
    if( crafter && !item_self.type->charged_qualities.empty() && ccb::domains::items::ammo_sufficient( item_self,  crafter ) ) {
        auto cit = item_self.type->charged_qualities.find( id );
        if( cit != item_self.type->charged_qualities.end() ) {
            consider( cit->second.level, cit->second.speed );
        }
    }

    // Contained items: recursive through contents (mirrors get_quality -> contents.best_quality)
    for( const item *contained : item_self.get_contents().all_items_top() ) {
        // Recurse: child checks its own inherent, charged, and contained items
        float child_speed = ccb::domains::items::get_quality_speed( *(contained),  id, level, crafter );
        // Child already returns 1.0 if it doesn't qualify, but we use found flag
        // to distinguish "qualifies at 1.0" from "doesn't qualify". Check the
        // child's quality level directly without leaking get_player_character():
        // use the same crafter-aware resolution we do above.
        int child_level = INT_MIN;
        auto cit = contained->type->qualities.find( id );
        if( cit != contained->type->qualities.end() ) {
            child_level = cit->second.level;
        }
        if( crafter && !contained->type->charged_qualities.empty() &&
            ccb::domains::items::ammo_sufficient( *(contained),  crafter ) ) {
            auto ccit = contained->type->charged_qualities.find( id );
            if( ccit != contained->type->charged_qualities.end() ) {
                child_level = std::max( child_level, ccit->second.level );
            }
        }
        if( child_level >= level ) {
            consider( child_level, child_speed );
        }
    }

    return best_speed;
}

int ccb::domains::items::get_comestible_fun( const item &item_self )
{
    if( !item_self.is_comestible() ) {
        return 0;
    }
    int fun = item_self.get_comestible()->get_fun();
    for( const flag_id &flag : item_self.tags_state().item_tags ) {
        fun += flag->taste_mod();
    }
    for( const flag_id &flag : item_self.type->get_flags() ) {
        fun += flag->taste_mod();
    }

    if( item_self.has_flag( flag_MUSHY ) ) {
        return std::min( -5, fun ); // defrosted MUSHY food is practically tasteless or tastes off
    }

    return fun;
}

int ccb::domains::items::get_env_resist( const item &item_self,  int override_base_resist )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->env_resist : 0;
    }
    // modify if item is a gas mask and has filter
    int resist_base = t->avg_env_resist();
    int resist_filter = item_self.get_var( "overwrite_env_resist", 0 );
    int resist = std::max( { resist_base, resist_filter, override_base_resist } );

    return std::lround( resist * ccb::domains::items::get_relative_health( item_self ) );
}

int ccb::domains::items::get_base_env_resist_w_filter( const item &item_self )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( item_self );
    if( t == nullptr ) {
        return ccb::domains::items::is_pet_armor( item_self ) ? item_self.type->pet_armor->env_resist_w_filter : 0;
    }
    return t->avg_env_resist_w_filter();
}

time_duration ccb::domains::items::brewing_time( const item &item_self,
        const ccb::sim::WorldRuntime *const world )
{
    const ccb::sim::WorldRuntime *const wr = world != nullptr ? world : item_self.runtime_state().world;
    return item_self.is_brewable() ?
           item_self.type->brewable->time * calendar::season_from_default_ratio( wr ) : 0_turns;
}

const std::map<std::pair<itype_id, std::string>, int> &ccb::domains::items::brewing_results( const item &item_self )
{
    static const std::map<std::pair<itype_id, std::string>, int> nulresult{};
    return item_self.is_brewable() ? item_self.type->brewable->results : nulresult;
}

time_duration ccb::domains::items::composting_time( const item &item_self,
        const ccb::sim::WorldRuntime *const world )
{
    const ccb::sim::WorldRuntime *const wr = world != nullptr ? world : item_self.runtime_state().world;
    return item_self.is_compostable() ?
           item_self.type->compostable->time * calendar::season_from_default_ratio( wr ) : 0_turns;
}

const std::map<std::pair<itype_id, std::string>, int> &ccb::domains::items::composting_results( const item &item_self )
{
    static const std::map<std::pair<itype_id, std::string>, int> nulresult{};
    return item_self.is_compostable() ? item_self.type->compostable->results : nulresult;
}

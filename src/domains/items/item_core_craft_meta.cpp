#include "item.h"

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


static const skill_id skill_survival( "survival" );

bool item::is_upgrade() const
{
    if( !type->bionic ) {
        return false;
    }
    return type->bionic->is_upgrade;
}

std::vector<item_comp> item::get_uncraft_components() const
{
    std::vector<item_comp> ret;
    if( components.empty() ) {
        //If item wasn't crafted with specific components use default recipe
        std::vector<std::vector<item_comp>> recipe = recipe_dictionary::get_uncraft(
                typeId() ).disassembly_requirements().get_components();
        for( std::vector<item_comp> &component : recipe ) {
            ret.push_back( component.front() );
        }
    } else {
        //Make a new vector of components from the registered components
        for( const item_components::type_vector_pair &tvp : components ) {
            for( const item &component : tvp.second ) {
                if( component.has_flag( flag_UNRECOVERABLE ) ) {
                    continue;
                }
                auto iter = std::find_if( ret.begin(), ret.end(), [&component]( item_comp & obj ) {
                    return obj.type == component.typeId();
                } );

                if( iter != ret.end() ) {
                    iter->count += component.count();
                } else {
                    ret.emplace_back( component.typeId(), component.count() );
                }
            }
        }
    }
    return ret;
}

void item::set_favorite( const bool favorite )
{
    is_favorite = favorite;
}

const recipe &item::get_making() const
{
    if( !craft_data_ ) {
        debugmsg( "'%s' is not a craft or has a null recipe", tname() );
        static const recipe dummy{};
        return dummy;
    }
    cata_assert( craft_data_->making );
    return *craft_data_->making;
}

int item::get_making_batch_size() const
{
    if( !craft_data_ ) {
        debugmsg( "'%s' is not a craft or has a null recipe", tname() );
        return 0;
    }
    cata_assert( craft_data_->batch_size );
    return craft_data_->batch_size;
}

void item::set_tools_to_continue( bool value )
{
    cata_assert( craft_data_ );
    craft_data_->tools_to_continue = value;
}

bool item::has_tools_to_continue() const
{
    cata_assert( craft_data_ );
    return craft_data_->tools_to_continue;
}

void item::set_step_tool_allocs( const std::vector<std::vector<step_tool_alloc>> &allocs )
{
    cata_assert( craft_data_ );
    craft_data_->step_tool_allocs = allocs;
}

craft_result_state &item::get_craft_results()
{
    return craft_data_->completion;
}

const craft_result_state &item::get_craft_results() const
{
    return craft_data_->completion;
}

const std::vector<std::vector<step_tool_alloc>> &item::get_step_tool_allocs() const
{
    cata_assert( craft_data_ );
    return craft_data_->step_tool_allocs;
}

int item::get_current_step() const
{
    cata_assert( craft_data_ );
    if( craft_data_->making && craft_data_->making->has_steps() ) {
        int max_step = static_cast<int>( craft_data_->making->steps().size() ) - 1;
        return std::clamp( craft_data_->current_step, 0, max_step );
    }
    return 0;
}

void item::set_current_step( int step )
{
    cata_assert( craft_data_ );
    craft_data_->current_step = step;
}

double item::get_step_progress() const
{
    cata_assert( craft_data_ );
    return craft_data_->step_progress;
}

void item::set_step_progress( double progress )
{
    cata_assert( craft_data_ );
    craft_data_->step_progress = progress;
}

void item::mod_step_progress( double delta )
{
    cata_assert( craft_data_ );
    craft_data_->step_progress += delta;
}

const std::vector<attention_plan> &item::get_step_plans() const
{
    cata_assert( craft_data_ );
    return craft_data_->step_plans;
}

void item::set_step_plans( std::vector<attention_plan> plans )
{
    cata_assert( craft_data_ );
    craft_data_->step_plans = std::move( plans );
}

time_point item::get_passive_started_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->passive_started_at;
}

void item::set_passive_started_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->passive_started_at = t;
}

time_point item::get_ready_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->ready_at;
}

void item::set_ready_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->ready_at = t;
}

time_point item::get_alarm_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->alarm_at;
}

void item::set_alarm_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->alarm_at = t;
}

time_point item::get_fail_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->fail_at;
}

void item::set_fail_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->fail_at = t;
}

time_point item::get_pause_started_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->pause_started_at;
}

void item::set_pause_started_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->pause_started_at = t;
}

time_point item::get_saved_ready_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->saved_ready_at;
}

void item::set_saved_ready_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->saved_ready_at = t;
}

time_point item::get_saved_alarm_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->saved_alarm_at;
}

void item::set_saved_alarm_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->saved_alarm_at = t;
}

time_point item::get_saved_fail_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->saved_fail_at;
}

void item::set_saved_fail_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->saved_fail_at = t;
}

time_point item::get_env_check_at() const
{
    cata_assert( craft_data_ );
    return craft_data_->env_check_at;
}

void item::set_env_check_at( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->env_check_at = t;
}

character_id item::get_crafter_id() const
{
    cata_assert( craft_data_ );
    return craft_data_->crafter_id;
}

void item::set_crafter_id( character_id id )
{
    cata_assert( craft_data_ );
    craft_data_->crafter_id = id;
}

int item::get_passive_start_counter() const
{
    cata_assert( craft_data_ );
    return craft_data_->passive_start_counter;
}

void item::set_passive_start_counter( int c )
{
    cata_assert( craft_data_ );
    craft_data_->passive_start_counter = c;
}

int item::get_passive_end_counter() const
{
    cata_assert( craft_data_ );
    return craft_data_->passive_end_counter;
}

void item::set_passive_end_counter( int c )
{
    cata_assert( craft_data_ );
    craft_data_->passive_end_counter = c;
}

bool item::is_awaiting_collection() const
{
    return craft_data_ && craft_data_->awaiting_collection;
}

void item::set_awaiting_collection( bool v )
{
    cata_assert( craft_data_ );
    craft_data_->awaiting_collection = v;
}

const std::vector<craft_reservation::binding> &item::get_reservations() const
{
    static const std::vector<craft_reservation::binding> none;
    return craft_data_ ? craft_data_->reservations : none;
}

void item::set_reservations( std::vector<craft_reservation::binding> b )
{
    cata_assert( craft_data_ );
    craft_data_->reservations = std::move( b );
}

std::optional<tripoint_abs_ms> item::get_reserved_tile() const
{
    return craft_data_ ? craft_data_->reserved_tile : std::nullopt;
}

void item::set_reserved_tile( std::optional<tripoint_abs_ms> tile )
{
    cata_assert( craft_data_ );
    craft_data_->reserved_tile = tile;
}

int64_t item::reservation_owner_token()
{
    cata_assert( craft_data_ );
    if( craft_data_->reservation_owner == 0 ) {
        // From the persisted uid counter, so this cannot collide with a restored token.
        craft_data_->reservation_owner = generate_next_item_uid();
    }
    return craft_data_->reservation_owner;
}

int64_t item::peek_reservation_owner_token() const
{
    return craft_data_ ? craft_data_->reservation_owner : 0;
}

time_point item::get_reservation_expiry() const
{
    return craft_data_ ? craft_data_->reservation_expires_at : calendar::before_time_starts;
}

void item::set_reservation_expiry( time_point t )
{
    cata_assert( craft_data_ );
    craft_data_->reservation_expires_at = t;
}

uint8_t item::get_reservation_search_attempts() const
{
    return craft_data_ ? craft_data_->reservation_search_attempts : 0;
}

void item::set_reservation_search_attempts( uint8_t n )
{
    cata_assert( craft_data_ );
    craft_data_->reservation_search_attempts = n;
}

uint64_t item::get_reservation_pool_fingerprint() const
{
    return craft_data_ ? craft_data_->reservation_pool_fingerprint : 0;
}

void item::set_reservation_pool_fingerprint( uint64_t f )
{
    cata_assert( craft_data_ );
    craft_data_->reservation_pool_fingerprint = f;
}

uint8_t item::get_reservation_pause_reason() const
{
    return craft_data_ ? craft_data_->reservation_pause_reason : 0;
}

void item::set_reservation_pause_reason( uint8_t r )
{
    cata_assert( craft_data_ );
    craft_data_->reservation_pause_reason = r;
}

const cata::value_ptr<islot_comestible> &item::get_comestible() const
{
    if( is_craft() && !craft_data_->disassembly ) {
        return find_type( craft_data_->making->result() )->comestible;
    } else {
        return type->comestible;
    }
}

int item::get_recursive_disassemble_moves( const Character &guy ) const
{
    int moves = recipe_dictionary::get_uncraft( type->get_id() ).time_to_craft_moves( guy,
        {}, recipe_time_flag::ignore_proficiencies );
    std::vector<item_comp> to_be_disassembled = get_uncraft_components();
    while( !to_be_disassembled.empty() ) {
        item_comp current_comp = to_be_disassembled.back();
        to_be_disassembled.pop_back();
        const recipe &r = recipe_dictionary::get_uncraft( current_comp.type->get_id() );
        if( r.ident() != recipe_id::NULL_ID() ) {
            moves += r.time_to_craft_moves( guy,
                                            crafting_cost_context::for_proficiencies( guy ) ) * current_comp.count;
            std::vector<item_comp> components = item( current_comp.type->get_id() ).get_uncraft_components();
            for( item_comp &component : components ) {
                component.count *= current_comp.count;
                to_be_disassembled.push_back( component );
            }
        }
    }
    return moves;
}

size_t item::num_item_stacks() const
{
    return contents.num_item_stacks();
}

bool is_preferred_component( const item &component )
{
    return is_preferred_component( component, get_player_character() );
}

bool is_preferred_component( const item &component, const Character &crafter )
{
    const float survival = crafter.get_greater_skill_or_knowledge_level( skill_survival );
    return component.is_container_empty() &&
           ( survival < 3 || !component.has_flag( flag_HIDDEN_POISON ) ) &&
           ( survival < 5 || !component.has_flag( flag_HIDDEN_HALLU ) );
}

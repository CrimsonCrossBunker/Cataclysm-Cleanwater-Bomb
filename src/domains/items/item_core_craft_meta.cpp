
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
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"


static const skill_id skill_survival( "survival" );

bool ccb::domains::items::is_upgrade( const item &item_self )
{
    if( !item_self.type->bionic ) {
        return false;
    }
    return item_self.type->bionic->is_upgrade;
}

std::vector<item_comp> ccb::domains::items::get_uncraft_components( const item &item_self )
{
    std::vector<item_comp> ret;
    if( item_self.components.empty() ) {
        //If item wasn't crafted with specific components use default recipe
        std::vector<std::vector<item_comp>> recipe = recipe_dictionary::get_uncraft(
                item_self.typeId() ).disassembly_requirements().get_components();
        for( std::vector<item_comp> &component : recipe ) {
            ret.push_back( component.front() );
        }
    } else {
        //Make a new vector of components from the registered components
        for( const item_components::type_vector_pair &tvp : item_self.components ) {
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

void ccb::domains::items::set_favorite( item &item_self,  const bool favorite )
{
    item_self.is_favorite = favorite;
}

const recipe &ccb::domains::items::get_making( const item &item_self )
{
    if( !item_self.runtime_state().craft_data_ ) {
        debugmsg( "'%s' is not a craft or has a null recipe", item_self.tname() );
        static const recipe dummy{};
        return dummy;
    }
    cata_assert( item_self.runtime_state().craft_data_->making );
    return *item_self.runtime_state().craft_data_->making;
}

int ccb::domains::items::get_making_batch_size( const item &item_self )
{
    if( !item_self.runtime_state().craft_data_ ) {
        debugmsg( "'%s' is not a craft or has a null recipe", item_self.tname() );
        return 0;
    }
    cata_assert( item_self.runtime_state().craft_data_->batch_size );
    return item_self.runtime_state().craft_data_->batch_size;
}

void ccb::domains::items::set_tools_to_continue( item &item_self,  bool value )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->tools_to_continue = value;
}

bool ccb::domains::items::has_tools_to_continue( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->tools_to_continue;
}

void ccb::domains::items::set_step_tool_allocs( item &item_self,  const std::vector<std::vector<step_tool_alloc>> &allocs )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->step_tool_allocs = allocs;
}

craft_result_state &ccb::domains::items::get_craft_results( item &item_self )
{
    return item_self.runtime_state().craft_data_->completion;
}

const craft_result_state &ccb::domains::items::get_craft_results( const item &item_self )
{
    return item_self.runtime_state().craft_data_->completion;
}

const std::vector<std::vector<step_tool_alloc>> &ccb::domains::items::get_step_tool_allocs( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->step_tool_allocs;
}

int ccb::domains::items::get_current_step( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    if( item_self.runtime_state().craft_data_->making && item_self.runtime_state().craft_data_->making->has_steps() ) {
        int max_step = static_cast<int>( item_self.runtime_state().craft_data_->making->steps().size() ) - 1;
        return std::clamp( item_self.runtime_state().craft_data_->current_step, 0, max_step );
    }
    return 0;
}

void ccb::domains::items::set_current_step( item &item_self,  int step )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->current_step = step;
}

double ccb::domains::items::get_step_progress( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->step_progress;
}

void ccb::domains::items::set_step_progress( item &item_self,  double progress )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->step_progress = progress;
}

void ccb::domains::items::mod_step_progress( item &item_self,  double delta )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->step_progress += delta;
}

const std::vector<attention_plan> &ccb::domains::items::get_step_plans( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->step_plans;
}

void ccb::domains::items::set_step_plans( item &item_self,  std::vector<attention_plan> plans )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->step_plans = std::move( plans );
}

time_point ccb::domains::items::get_passive_started_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->passive_started_at;
}

void ccb::domains::items::set_passive_started_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->passive_started_at = t;
}

time_point ccb::domains::items::get_ready_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->ready_at;
}

void ccb::domains::items::set_ready_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->ready_at = t;
}

time_point ccb::domains::items::get_alarm_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->alarm_at;
}

void ccb::domains::items::set_alarm_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->alarm_at = t;
}

time_point ccb::domains::items::get_fail_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->fail_at;
}

void ccb::domains::items::set_fail_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->fail_at = t;
}

time_point ccb::domains::items::get_pause_started_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->pause_started_at;
}

void ccb::domains::items::set_pause_started_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->pause_started_at = t;
}

time_point ccb::domains::items::get_saved_ready_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->saved_ready_at;
}

void ccb::domains::items::set_saved_ready_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->saved_ready_at = t;
}

time_point ccb::domains::items::get_saved_alarm_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->saved_alarm_at;
}

void ccb::domains::items::set_saved_alarm_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->saved_alarm_at = t;
}

time_point ccb::domains::items::get_saved_fail_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->saved_fail_at;
}

void ccb::domains::items::set_saved_fail_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->saved_fail_at = t;
}

time_point ccb::domains::items::get_env_check_at( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->env_check_at;
}

void ccb::domains::items::set_env_check_at( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->env_check_at = t;
}

character_id ccb::domains::items::get_crafter_id( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->crafter_id;
}

void ccb::domains::items::set_crafter_id( item &item_self,  character_id id )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->crafter_id = id;
}

int ccb::domains::items::get_passive_start_counter( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->passive_start_counter;
}

void ccb::domains::items::set_passive_start_counter( item &item_self,  int c )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->passive_start_counter = c;
}

int ccb::domains::items::get_passive_end_counter( const item &item_self )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    return item_self.runtime_state().craft_data_->passive_end_counter;
}

void ccb::domains::items::set_passive_end_counter( item &item_self,  int c )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->passive_end_counter = c;
}

bool ccb::domains::items::is_awaiting_collection( const item &item_self )
{
    return item_self.runtime_state().craft_data_ && item_self.runtime_state().craft_data_->awaiting_collection;
}

void ccb::domains::items::set_awaiting_collection( item &item_self,  bool v )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->awaiting_collection = v;
}

const std::vector<craft_reservation::binding> &ccb::domains::items::get_reservations( const item &item_self )
{
    static const std::vector<craft_reservation::binding> none;
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservations : none;
}

void ccb::domains::items::set_reservations( item &item_self,  std::vector<craft_reservation::binding> b )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reservations = std::move( b );
}

std::optional<tripoint_abs_ms> ccb::domains::items::get_reserved_tile( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reserved_tile : std::nullopt;
}

void ccb::domains::items::set_reserved_tile( item &item_self,  std::optional<tripoint_abs_ms> tile )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reserved_tile = tile;
}

int64_t ccb::domains::items::reservation_owner_token( item &item_self,
        const ccb::sim::WorldRuntime *const world )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    const ccb::sim::WorldRuntime *const effective_world =
        world != nullptr ? world : item_self.runtime_state().world;
    if( item_self.runtime_state().craft_data_->reservation_owner == 0 ) {
        // From the persisted uid counter, so this cannot collide with a restored token.
        item_self.runtime_state().craft_data_->reservation_owner =
            generate_next_item_uid( effective_world );
    }
    return item_self.runtime_state().craft_data_->reservation_owner;
}

void ccb::domains::items::bind_item_world( item &item_self,
        const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return;
    }
    ItemRuntimeState &rs = item_self.runtime_state();
    rs.world = world;
    if( !rs.uid_.is_valid() ) {
        rs.uid_.deserialize( generate_next_item_uid( world ) );
    }
    for( item *const child : item_self.get_contents().all_items_top(
             []( const item_pocket & ) { return true; } ) ) {
        if( child != nullptr ) {
            bind_item_world( *child, world );
        }
    }
    for( item_components::type_vector_pair &tvp : item_self.components ) {
        for( item &comp : tvp.second ) {
            bind_item_world( comp, world );
        }
    }
}

int64_t ccb::domains::items::peek_reservation_owner_token( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservation_owner : 0;
}

time_point ccb::domains::items::get_reservation_expiry( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservation_expires_at : calendar::before_time_starts;
}

void ccb::domains::items::set_reservation_expiry( item &item_self,  time_point t )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reservation_expires_at = t;
}

uint8_t ccb::domains::items::get_reservation_search_attempts( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservation_search_attempts : 0;
}

void ccb::domains::items::set_reservation_search_attempts( item &item_self,  uint8_t n )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reservation_search_attempts = n;
}

uint64_t ccb::domains::items::get_reservation_pool_fingerprint( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservation_pool_fingerprint : 0;
}

void ccb::domains::items::set_reservation_pool_fingerprint( item &item_self,  uint64_t f )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reservation_pool_fingerprint = f;
}

uint8_t ccb::domains::items::get_reservation_pause_reason( const item &item_self )
{
    return item_self.runtime_state().craft_data_ ? item_self.runtime_state().craft_data_->reservation_pause_reason : 0;
}

void ccb::domains::items::set_reservation_pause_reason( item &item_self,  uint8_t r )
{
    cata_assert( item_self.runtime_state().craft_data_ );
    item_self.runtime_state().craft_data_->reservation_pause_reason = r;
}

const cata::value_ptr<islot_comestible> &item::get_comestible() const
{
    if( is_craft() && !runtime_state_.craft_data_->disassembly ) {
        return find_type( runtime_state_.craft_data_->making->result() )->comestible;
    } else {
        return type->comestible;
    }
}

int ccb::domains::items::get_recursive_disassemble_moves( const item &item_self,  const Character &guy )
{
    int moves = recipe_dictionary::get_uncraft( item_self.type->get_id() ).time_to_craft_moves( guy,
        {}, recipe_time_flag::ignore_proficiencies );
    std::vector<item_comp> to_be_disassembled = ccb::domains::items::get_uncraft_components( item_self );
    while( !to_be_disassembled.empty() ) {
        item_comp current_comp = to_be_disassembled.back();
        to_be_disassembled.pop_back();
        const recipe &r = recipe_dictionary::get_uncraft( current_comp.type->get_id() );
        if( r.ident() != recipe_id::NULL_ID() ) {
            moves += r.time_to_craft_moves( guy,
                                            crafting_cost_context::for_proficiencies( guy ) ) * current_comp.count;
            std::vector<item_comp> components = ccb::domains::items::get_uncraft_components( item( current_comp.type->get_id() ) );
            for( item_comp &component : components ) {
                component.count *= current_comp.count;
                to_be_disassembled.push_back( component );
            }
        }
    }
    return moves;
}

size_t ccb::domains::items::num_item_stacks( const item &item_self )
{
    return item_self.get_contents().num_item_stacks();
}

bool is_preferred_component( const item &component, const Character &crafter )
{
    const float survival = ccb::domains::character::get_greater_skill_or_knowledge_level( crafter,  skill_survival );
    return ccb::domains::items::is_container_empty( component ) &&
           ( survival < 3 || !component.has_flag( flag_HIDDEN_POISON ) ) &&
           ( survival < 5 || !component.has_flag( flag_HIDDEN_HALLU ) );
}

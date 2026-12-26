#include "domains/creatures/creature.h"

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/character/character.h"

static const efftype_id effect_ridden( "ridden" );
static const material_id material_cotton( "cotton" );
static const material_id material_flesh( "flesh" );
static const material_id material_iflesh( "iflesh" );
static const material_id material_kevlar( "kevlar" );
static const material_id material_paper( "paper" );
static const material_id material_powder( "powder" );
static const material_id material_steel( "steel" );
static const material_id material_stone( "stone" );
static const material_id material_veggy( "veggy" );
static const material_id material_wood( "wood" );
static const material_id material_wool( "wool" );

const std::map<std::string, creature_size> Creature::size_map = {
    {"TINY",   creature_size::tiny},
    {"SMALL",  creature_size::small},
    {"MEDIUM", creature_size::medium},
    {"LARGE",  creature_size::large},
    {"HUGE",   creature_size::huge}
};

const std::set<material_id> Creature::cmat_flesh{
    material_flesh, material_iflesh
};
const std::set<material_id> Creature::cmat_fleshnveg{
    material_flesh,  material_iflesh, material_veggy
};
const std::set<material_id> Creature::cmat_flammable{
    material_paper, material_powder, material_wood,
    material_cotton, material_wool
};
const std::set<material_id> Creature::cmat_flameres{
    material_stone, material_kevlar, material_steel
};

Creature::Creature()
{
    moves = 0;
    pain = 0;
    killer = nullptr;
    speed_base = 100;
    underwater = false;
    location = tripoint_abs_ms( 20, 10, -500 ); // Some arbitrary position that will cause debugmsgs

    Creature::reset_bonuses();

    fake = false;
}

Creature::Creature( const Creature & ) = default;
Creature::Creature( Creature && ) noexcept( map_is_noexcept &&list_is_noexcept ) = default;
Creature &Creature::operator=( const Creature & ) = default;
Creature &Creature::operator=( Creature && ) noexcept = default;

Creature::~Creature() = default;

std::optional<color_grading_mask> Creature::get_color_grading_mask() const
{
    if( color_grading_override ) {
        return color_grading_override;
    }
    const monster *mon = as_monster();
    return mon ? mon->type->color_grading : std::nullopt;
}

void Creature::set_color_grading_mask( const std::optional<color_grading_mask> &mask )
{
    color_grading_override = mask;
}

safe_reference<Creature> Creature::get_safe_reference()
{
    return anchor->reference_to( this );
}

tripoint_bub_ms Creature::pos_bub() const
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map().get_bub( location );
}

tripoint_bub_ms Creature::pos_bub( const map &here ) const
{
    return here.get_bub( location );
}

void Creature::setpos( map &here, const tripoint_bub_ms &p, bool check_gravity/* = true*/ )
{
    if( world() == nullptr && here.world() != nullptr ) {
        bind_world( here.world() );
    }
    const tripoint_abs_ms old_loc = pos_abs();
    set_pos_abs_only( here.get_abs( p ) );
    on_move( old_loc );
    if( check_gravity ) {
        gravity_check( &here );
    }
}

void Creature::setpos( const tripoint_abs_ms &p, bool check_gravity/* = true*/ )
{
    const tripoint_abs_ms old_loc = pos_abs();
    set_pos_abs_only( p );
    on_move( old_loc );
    if( check_gravity ) {
        gravity_check();
    }
}

bool Creature::will_be_cramped_in_vehicle_tile( map &here, const tripoint_abs_ms &loc ) const
{
    const optional_vpart_position vp_there = here.veh_at( loc );
    if( !vp_there ) {
        return false;
    }

    vehicle &veh = vp_there->vehicle();

    std::vector<vehicle_part *> cargo_parts;
    cargo_parts = veh.get_parts_at( loc, "CARGO", part_status_flag::any );

    units::volume capacity = 0_ml;
    units::volume free_cargo = 0_ml;
    for( vehicle_part *part : cargo_parts ) {
        vehicle_stack contents = veh.get_items( *part );
        if( !vp_there.part_with_feature( "CARGO_PASSABLE", false ) &&
            !vp_there.part_with_feature( "APPLIANCE", false ) &&
            !vp_there.part_with_feature( "OBSTACLE", false ) ) {
            units::volume eff_max = contents.max_volume();
            if( part->info().has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) ) {
                if( part->info().cargo_passable_size &&
                    *part->info().cargo_passable_size < part->info().size ) {
                    eff_max = *part->info().cargo_passable_size;
                }
            } else if( part->info().cargo_passable_size ) {
                eff_max = std::max( *part->info().cargo_passable_size, eff_max );
            }
            capacity += eff_max;
            const units::volume stored = contents.stored_volume();
            free_cargo += eff_max > stored ? eff_max - stored : 0_ml;
        }
    }
    if( capacity > 0_ml ) {
        // First, we'll try to squeeze in. Open-topped vehicle parts have more room to step over cargo.
        if( !veh.enclosed_at( loc ) ) {
            free_cargo *= 1.2;
        }
        const creature_size size = get_size();
        const units::volume critter_volume = get_volume();

        if( critter_volume > free_cargo ) {
            return true;
        }

        // free_cargo * 0.75 < critter_volume && critter_volume <= free_cargo
        if( free_cargo * 0.75 < critter_volume ) {
            const std::string_view bodytype = creature_bodytype();
            if( !( bodytype == "snake" || bodytype == "blob" || bodytype == "fish" ||
                   has_flag( mon_flag_PLASTIC ) || has_flag( mon_flag_SMALL_HIDER ) ) ) {
                return true;
            }
        }

        if( size == creature_size::huge && !vp_there.part_with_feature( "AISLE", false ) &&
            !vp_there.part_with_feature( "HUGE_OK", false ) ) {
            return true;
        }
    }

    return false;
}

void Creature::move_to( const tripoint_abs_ms &loc )
{
    const tripoint_abs_ms old_loc = pos_abs();
    set_pos_abs_only( loc );
    on_move( old_loc );
}

void Creature::set_pos_bub_only( const map &here, const tripoint_bub_ms &p )
{
    if( here.world() != nullptr ) {
        bind_world( here.world() );
    }
    location = here.get_abs( p );
}

void Creature::set_pos_abs_only( const tripoint_abs_ms &loc )
{
    location = loc;
}

void Creature::on_move( const tripoint_abs_ms &old_pos )
{
    // Register a sprite glide from the old tile to the new one. Cheap and a no-op
    // when the option is off or in non-tiles builds; non-planar/teleport moves are filtered inside.
    const tripoint_abs_ms cur_pos = pos_abs();
    const ccb::sim::WorldRuntime *const wr = world();
    ccb::sim::session::start_creature_move_anim(
    { old_pos.x(), old_pos.y(), old_pos.z() },
    { cur_pos.x(), cur_pos.y(), cur_pos.z() },
    wr != nullptr && wr->primary_avatar() != nullptr && this == &wr->u() );
}

ccb::sim::ActorCapabilities Creature::capabilities() const
{
    return ccb::sim::ActorCapabilities::for_observer();
}

std::unique_ptr<talker> Creature::make_talker()
{
    debugmsg( "Invalid creature type %s.", get_name() );
    return std::make_unique<talker>();
}

std::unique_ptr<const_talker> Creature::make_const_talker() const
{
    debugmsg( "Invalid creature type %s.", get_name() );
    return std::make_unique<talker>();
}

void Creature::translocate( const std::set<tripoint_bub_ms> & )
{
}

std::vector<std::string> Creature::get_grammatical_genders() const
{
    // Returning empty list means we use the language-specified default
    return {};
}

void Creature::gravity_check()
{
}

void Creature::gravity_check( map * )
{
}

void Creature::normalize()
{
}

void Creature::reset()
{
    reset_bonuses();
    reset_stats();
}

void Creature::bleed( map &here ) const
{
    ccb::domains::maps::add_splatter( here,  bloodType(), pos_bub( here ) );
}

void Creature::reset_bonuses()
{
    num_blocks = 1;
    num_dodges = 1;
    num_free_dodges = 0;
    num_blocks_bonus = 0;
    num_dodges_bonus = 0;

    armor_bonus.clear();

    speed_bonus = 0;
    dodge_bonus = 0;
    block_bonus = 0;
    hit_bonus = 0;
    bash_bonus = 0;
    cut_bonus = 0;
    size_bonus = 0;

    bash_mult = 1.0f;
    cut_mult = 1.0f;

    melee_quiet = false;
    throw_resist = 0;
}

bool Creature::process_turn_no_moves()
{
    decrement_summon_timer();
    if( is_dead_state() ) {
        return true;
    }
    reset_bonuses();

    if( !process_effects() ) {
        return false;
    }

    process_damage_over_time();

    // Call this in case any effects have changed our stats
    reset_stats();
    return true;
}

bool Creature::process_turn()
{
    if( !process_turn_no_moves() ) {
        return false;
    }

    // add an appropriate number of moves
    if( !has_effect( effect_ridden ) ) {
        moves += get_speed();
    }
    return true;
}

bool Creature::is_symbol_highlighted() const
{
    return false;
}

void Creature::check_dead_state( map *here )
{
    if( is_dead_state() ) {
        die( here, killer );
    }
}

void Creature::knock_back_from( const tripoint_bub_ms &p )
{
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const tripoint_bub_ms pos = pos_bub( here );

    if( p == pos ) {
        return; // No effect
    }
    if( hallucination_die( &here, nullptr ) ) {
        return;
    }
    tripoint_bub_ms to = pos;
    if( p.x() < pos.x() ) {
        to.x()++;
    }
    if( p.x() > pos.x() ) {
        to.x()--;
    }
    if( p.y() < pos.y() ) {
        to.y()++;
    }
    if( p.y() > pos.y() ) {
        to.y()--;
    }

    knock_back_to( to );
}

namespace
{
std::vector<int> dispersion_for_even_chance_of_good_hit_storage = { {
        1731, 859, 573, 421, 341, 286, 245, 214, 191, 175,
        151, 143, 129, 118, 114, 107, 101, 94, 90, 78,
        78, 78, 74, 71, 68, 66, 62, 61, 59, 57,
        46, 46, 46, 46, 46, 46, 45, 45, 44, 42,
        41, 41, 39, 39, 38, 37, 36, 35, 34, 34,
        33, 33, 32, 30, 30, 30, 30, 29, 28
    }
};
} // namespace

std::vector<int> &Creature::even_good_hit_dispersion()
{
    return dispersion_for_even_chance_of_good_hit_storage;
}

void Creature::load_hit_range( const JsonObject &jo )
{
    if( jo.has_array( "even_good" ) ) {
        jo.read( "even_good", even_good_hit_dispersion() );
    }
}

tripoint_abs_ms Creature::pos_abs() const
{
    return location;
}

tripoint_abs_sm Creature::pos_abs_sm() const
{
    return project_to<coords::sm>( location );
}

tripoint_abs_omt Creature::pos_abs_omt() const
{
    return project_to<coords::omt>( location );
}

std::unique_ptr<talker> talker::create( Creature &me )
{
    return me.make_talker();
}

std::unique_ptr<const_talker> get_const_talker_for( const Creature &me )
{
    return me.make_const_talker();
}

std::unique_ptr<talker> talker::create( Creature *me )
{
    if( !me ) {
        debugmsg( "Null creature type." );
        return std::make_unique<talker>();
    }
    return talker::create( *me );
}

units::volume Creature::get_volume() const
{
    return 0_ml;
}

std::string Creature::display_name_and_activity() const
{
    return disp_name();
}

namespace
{
template<typename Service>
Service &require_world_service( const ccb::sim::WorldRuntime *rt,
                                Service * ( ccb::sim::WorldRuntime::*getter )() const noexcept )
{
    cata_assert( rt != nullptr );
    Service *const service = ( rt->*getter )();
    cata_assert( service != nullptr );
    return *service;
}
} // namespace

map &Creature::active_map() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::active_map_context ).get();
}

map &Creature::bubble_map() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::primary_map );
}

overmapbuffer &Creature::overmaps() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::overmaps );
}

creature_tracker &Creature::creatures() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::creatures );
}

weather_manager &Creature::weather() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::weather );
}

event_bus &Creature::events() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::events );
}

zone_manager &Creature::zones() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::zones );
}

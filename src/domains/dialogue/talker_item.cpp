#include "domains/dialogue/talker_item.h"

#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/units.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const ammotype ammo_battery( "battery" );

static const itype_id itype_battery( "battery" );

ccb::sim::WorldRuntime *talker_item_const::world() const noexcept
{
    return me_it_const != nullptr ? me_it_const->world() : nullptr;
}

std::string talker_item_const::disp_name() const
{
    const item *it = me_it_const != nullptr ? me_it_const->get_item() : nullptr;
    return it != nullptr ? it->display_name() : std::string();
}

std::string talker_item_const::get_name() const
{
    const item *it = me_it_const != nullptr ? me_it_const->get_item() : nullptr;
    return it != nullptr ? it->type_name() : std::string();
}

int talker_item_const::posx( const map &here ) const
{
    return me_it_const->pos_bub( here ).x();
}

int talker_item_const::posy( const map &here ) const
{
    return me_it_const->pos_bub( here ).y();
}

int talker_item_const::posz() const
{
    return me_it_const->pos_abs().z();
}

tripoint_bub_ms talker_item_const::pos_bub( const map &here ) const
{
    return me_it_const->pos_bub( here );
}

tripoint_abs_ms talker_item_const::pos_abs() const
{
    return me_it_const->pos_abs();
}

tripoint_abs_omt talker_item_const::pos_abs_omt() const
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr != nullptr && wr->primary_character() != nullptr ) {
        return wr->player().pos_abs_omt();
    }
    return tripoint_abs_omt::invalid;
}

diag_value const *talker_item_const::maybe_get_value( const std::string &var_name ) const
{
    return me_it_const->get_item()->maybe_get_value( var_name );
}

bool talker_item_const::has_flag( const flag_id &f ) const
{
    add_msg_debug( debugmode::DF_TALKER, "Item %s checked for flag %s",
                   me_it_const->get_item()->tname(),
                   f.c_str() );
    return me_it_const->get_item()->has_flag( f );
}

std::vector<std::string> talker_item_const::get_topics( bool ) const
{
    return me_it_const->get_item()->typeId()->chat_topics;
}

bool talker_item_const::will_talk_to_u( const Character &you, bool ) const
{
    return !you.is_dead_state();
}

int talker_item_const::get_cur_hp( const bodypart_id & ) const
{
    return me_it_const->get_item()->max_damage() - me_it_const->get_item()->damage();
}

int talker_item_const::get_degradation() const
{
    return me_it_const->get_item()->degradation();
}

int talker_item_const::get_hp_max( const bodypart_id & ) const
{
    return me_it_const->get_item()->max_damage();
}

units::energy talker_item_const::power_cur() const
{
    return 1_mJ * me_it_const->get_item()->ammo_remaining( );
}

units::energy talker_item_const::power_max() const
{
    return 1_mJ * ccb::domains::items::ammo_capacity( *( me_it_const->get_item() ), ammo_battery, false,
            world() );
}

int talker_item_const::get_artifact_resonance() const
{
    int ret = 0;
    for( enchant_cache &this_ench : ccb::domains::items::get_proc_enchantments( *
            ( me_it_const->get_item() ) ) ) {
        ret += this_ench.get_value_add( enchant_vals::mod::ARTIFACT_RESONANCE );
    }
    return ret;
}

int talker_item_const::get_count() const
{
    return me_it_const->get_item()->count();
}

int talker_item_const::coverage_at( bodypart_id &id ) const
{
    return ccb::domains::items::get_coverage( *( me_it_const->get_item() ),  id );
}

int talker_item_const::encumbrance_at( bodypart_id &id ) const
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_character() == nullptr ) {
        return 0;
    }
    return ccb::domains::items::get_encumber( *( me_it_const->get_item() ), wr->player(), id );
}

int talker_item_const::get_volume() const
{

    return units::to_milliliter( me_it_const->get_item()->volume() );
}

int talker_item_const::get_weight() const
{

    return units::to_milligram( me_it_const->get_item()->weight() );
}

int talker_item_const::get_quality( const std::string &quality, bool strict ) const
{
    return me_it_const->get_quality( quality, strict );
}

void talker_item::set_value( const std::string &var_name, diag_value const &value )
{
    me_it->get_item()->set_var( var_name, value );
}

void talker_item::remove_value( const std::string &var_name )
{
    me_it->get_item()->erase_var( var_name );
}

void talker_item::set_power_cur( units::energy value )
{
    me_it->get_item()->ammo_set( itype_battery, clamp( static_cast<int>( value.value() ), 0,
                                 ccb::domains::items::ammo_capacity( *( me_it->get_item() ), ammo_battery, false,
                                         world() ) ) );
}

void talker_item::set_all_parts_hp_cur( int set )
{
    me_it->get_item()->set_damage( me_it->get_item()->max_damage() - set );
}

void talker_item::set_degradation( int set )
{
    me_it->get_item()->set_degradation( set );
}

void talker_item::die( map * )
{
    me_it->remove_item();
}

void talker_item::set_fault( const fault_id &fault_id, bool force, const Character *holder )
{
    ccb::domains::items::set_fault( *( me_it->get_item() ),  fault_id, force, holder );
}

void talker_item::set_random_fault_of_type( const std::string &fault_type, bool force,
        const Character *holder )
{
    ccb::domains::items::set_random_fault_of_type( *( me_it->get_item() ),  fault_type, force, holder );
}

int talker_item_const::get_price() const
{
    return ccb::domains::items::price( *( me_it_const->get_item() ),  false );
}

int talker_item_const::get_price_postapoc() const
{
    return ccb::domains::items::price( *( me_it_const->get_item() ),  true );
}
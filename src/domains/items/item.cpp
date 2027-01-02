#include "item.h"

#include "domains/systems/cata_lazy.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>

#include "domains/items/ammo.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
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
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/item_reload.h"


#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
static const itype_id itype_corpse( "corpse" );
static const itype_id itype_corpse_generic_human( "corpse_generic_human" );
static const itype_id itype_craft( "craft" );
static const itype_id itype_disassembly( "disassembly" );

light_emission nolight = {0, 0, 0};

// Returns the default item type, used for the null item (default constructed),
// the returned pointer is always valid, it's never cleared by the @ref Item_factory.
static const itype *nullitem()
{
    static const itype nullitem_m;
    return &nullitem_m;
}

const int item::INFINITE_CHARGES = INT_MAX;

item::item()
{
    runtime_state_.bday = calendar::turn_zero;
    type = nullitem();
    charges = 0;
    contents = item_contents( type->pockets );
    ccb::domains::items::select_itype_variant( *this );
}

static void collapse_default_pockets( item &it )
{
    if( it.type->pockets.empty() ) {
        return;
    }
    if( it.has_flag( flag_COLLAPSE_CONTENTS ) ) {
        for( item_pocket *pocket : it.get_contents().get_standard_pockets() ) {
            pocket->settings.set_collapse( true );
        }
        return;
    }
    auto const mag_filter = []( item_pocket const & pck ) {
        return pck.is_type( pocket_type::MAGAZINE ) || pck.is_type( pocket_type::MAGAZINE_WELL );
    };
    for( item_pocket *pocket : it.get_contents().get_pockets( mag_filter ) ) {
        pocket->settings.set_collapse( true );
    }
}

item::item( const itype *type, time_point turn, int qty,
            const ccb::sim::WorldRuntime *const world ) : type( type )
{
    runtime_state_.world = world;
    runtime_state_.uid_.deserialize( generate_next_item_uid( world ) );
    runtime_state_.bday = turn;
    contents = item_contents( type->pockets );
    if( type->countdown_interval > 0_seconds ) {
        countdown_point = turn + type->countdown_interval;
    }
    tags_state_.item_vars = type->item_variables;
    tags_state_.has_item_vars_ = !tags_state_.item_vars.empty();

    ccb::domains::items::update_prefix_suffix_flags( *this );
    if( has_flag( flag_CORPSE ) ) {
        runtime_state_.ensure_corpse_data().corpse = &type->source_monster.obj();
        if( !type->source_monster.is_null() && !type->source_monster->zombify_into.is_empty() &&
            options_manager::get_option<bool>(
                world ? world->options() : DynamicDataLoader::get_instance().options(),
                "ZOMBIFY_INTO_ENABLED" ) ) {
            set_var( "zombie_form", type->source_monster->zombify_into.c_str() );
        }
    }

    if( qty >= 0 ) {
        if( type->can_have_charges() ) {
            charges = qty;
        } else if( qty > 1 ) {
            debugmsg( "Tried to set charges for item %s that could not have them!", tname() );
        }
    } else {
        charges = type->charges_default();
    }

    if( has_flag( flag_SPAWN_ACTIVE ) ) {
        activate();
    }

    if( has_flag( flag_ENERGY_SHIELD ) ) {
        const islot_armor *sh = ccb::domains::items::find_armor_data( *this );
        set_var( "MAX_ENERGY_SHIELD_HP", sh->max_energy_shield_hp );
        set_var( "ENERGY_SHIELD_HP", sh->max_energy_shield_hp );
    }

    collapse_default_pockets( *this );

    if( has_flag( flag_NANOFAB_TEMPLATE ) ) {
        itype_id nanofab_recipe =
            item_group::item_from( type->nanofab_template_group, world ).typeId();
        set_var( "NANOFAB_ITEM_ID", nanofab_recipe.str() );
    }

    if( type->trait_group.is_valid() ) {
        for( const trait_and_var &tr : trait_group::traits_from( type->trait_group, world ) ) {
            template_traits.push_back( tr.trait );
        }
    }

    ccb::domains::items::select_itype_variant( *this, world );
    if( type->gun ) {
        for( const itype_id &mod : type->gun->built_in_mods ) {
            item it( mod, turn, qty, world );
            it.set_flag( flag_IRREMOVABLE );
            put_in( it, pocket_type::MOD );
        }
        for( const itype_id &mod : type->gun->default_mods ) {
            put_in( item( mod, turn, qty, world ), pocket_type::MOD );
        }

    } else if( type->magazine ) {
        if( type->magazine->count > 0 ) {
            put_in( item( type->magazine->default_ammo, turn, type->magazine->count, world ),
                    pocket_type::MAGAZINE );
        }

    } else if( ccb::domains::items::has_temperature( *this ) ) {
        active = true;
        runtime_state_.last_temp_check = runtime_state_.bday;

    } else if( type->tool ) {
        if( ammo_remaining( ) && !ammo_types().empty() ) {
            ammo_set( ammo_default(), ammo_remaining( ) );
        }
    }

    if( ( type->gun || type->tool ) && !ccb::domains::items::magazine_integral( *this ) ) {
        set_var( "magazine_converted", 1 );
    }

    if( !type->snippet_category.empty() ) {
        snip_id = SNIPPET.random_id_from_category( type->snippet_category, world );
    }

    if( type->expand_snippets ) {
        set_var( "description", SNIPPET.expand( type->description.translated(), world ) );
    }

    if( ccb::domains::items::has_itype_variant( *this ) &&
        ccb::domains::items::itype_variant( *this ).expand_snippets ) {
        set_var( "description", SNIPPET.expand( ccb::domains::items::variant_description( *this ),
                                                world ) );
    }

    if( runtime_state_.current_phase == phase_id::PNULL ) {
        runtime_state_.current_phase = type->phase;
    }
    // item always has any relic properties from itype.
    if( type->relic_data ) {
        relic_data = type->relic_data;
    }
}

item::item( const itype_id &id, time_point turn, int qty,
            const ccb::sim::WorldRuntime *const world )
    : item( find_type( id ), turn, qty, world ) {}

item::item( const itype *type, time_point turn, default_charges_tag,
            const ccb::sim::WorldRuntime *const world )
    : item( type, turn, type->charges_default(), world ) {}

item::item( const itype_id &id, time_point turn, default_charges_tag tag,
            const ccb::sim::WorldRuntime *const world )
    : item( find_type( id ), turn, tag, world ) {}

item::item( const itype *type, time_point turn, solitary_tag,
            const ccb::sim::WorldRuntime *const world )
    : item( type, turn, type->count_by_charges() ? 1 : -1, world ) {}

item::item( const itype_id &id, time_point turn, solitary_tag tag,
            const ccb::sim::WorldRuntime *const world )
    : item( find_type( id ), turn, tag, world ) {}

safe_reference<item> item::get_safe_reference()
{
    return anchor->reference_to( this );
}

item::item( const recipe *rec, int qty, item_components items, std::vector<item_comp> selections,
            bool should_add_faults, time_point turn )
    : item( itype_craft, turn )
{
    runtime_state_.craft_data_ = cata::make_value<craft_data>();
    runtime_state_.craft_data_->making = rec;
    runtime_state_.craft_data_->disassembly = false;
    runtime_state_.craft_data_->batch_size = qty;
    components = std::move( items );
    runtime_state_.craft_data_->comps_used = std::move( selections );

    const bool fresh_rot = rec && rec->get_rot_inherit() == rot_inherit_mode::FRESH;
    if( ccb::domains::items::has_temperature( *this ) && !fresh_rot ) {
        active = true;
        runtime_state_.last_temp_check = runtime_state_.bday;
        if( ccb::domains::items::goes_bad( *this ) ) {
            ccb::domains::items::inherit_rot_from_components( *this,  *this );
        }
    }

    if( should_add_faults ) {
        set_flag( flag_FAULT_ON_COMPLETION );
    }

    const ccb::sim::WorldRuntime *inferred_world = nullptr;
    for( item_components::type_vector_pair &tvp : components ) {
        for( item &component : tvp.second ) {
            if( inferred_world == nullptr && component.runtime_state().world != nullptr ) {
                inferred_world = component.runtime_state().world;
            }
            for( const flag_id &f : component.get_flags() ) {
                if( f->craft_inherit() ) {
                    set_flag( f );
                }
            }
            for( const flag_id &f : component.type->get_flags() ) {
                if( f->craft_inherit() ) {
                    set_flag( f );
                }
            }
        }
    }
    if( inferred_world != nullptr ) {
        ccb::domains::items::bind_item_world( *this, inferred_world );
    }
}

item::item( const recipe *rec, int qty, item &component, time_point turn )
    : item( itype_disassembly, turn )
{
    runtime_state_.craft_data_ = cata::make_value<craft_data>();
    runtime_state_.craft_data_->making = rec;
    runtime_state_.craft_data_->disassembly = true;
    runtime_state_.craft_data_->batch_size = qty;
    item_components items;
    items.add( component );
    components = items;

    if( component.runtime_state().world != nullptr ) {
        ccb::domains::items::bind_item_world( *this, component.runtime_state().world );
    }

    if( ccb::domains::items::has_temperature( *this ) ) {
        active = true;
        runtime_state_.last_temp_check = runtime_state_.bday;
        if( ccb::domains::items::goes_bad( *this ) ) {
            ccb::domains::items::inherit_rot_from_components( *this,  *this );
        }
    }

    for( item_components::type_vector_pair &tvp : components ) {
        for( item &comp : tvp.second ) {
            for( const flag_id &f : comp.get_flags() ) {
                if( f->craft_inherit() ) {
                    set_flag( f );
                }
            }
            for( const flag_id &f : comp.type->get_flags() ) {
                if( f->craft_inherit() ) {
                    set_flag( f );
                }
            }
        }
    }
}

item::item( const item & ) = default;
item::item( item && ) noexcept = default;
item::~item() = default;
item &item::operator=( const item & ) = default;
item &item::operator=( item && ) noexcept = default;

void item::reuse_current_nodes( std::list<item> &existing, std::list<item> &incoming )
{
    std::unordered_map<int64_t, std::list<item>::iterator> by_uid;
    for( auto it = existing.begin(); it != existing.end(); ++it ) {
        by_uid.emplace( it->uid().get_value(), it );
    }
    for( auto it = incoming.begin(); it != incoming.end(); ) {
        const auto match = by_uid.find( it->uid().get_value() );
        const auto old = match == by_uid.end() ? existing.end() : match->second;
        if( old == existing.end() ) {
            ++it;
            continue;
        }
        old->apply_current_state( std::move( *it ) );
        it = incoming.erase( it );
        incoming.splice( it, existing, old );
        by_uid.erase( match );
    }
}

item item::make_corpse( const mtype_id &mt, time_point turn, const std::string &name,
                        const int upgrade_time, const ccb::sim::WorldRuntime *world )
{
    if( !mt.is_valid() ) {
        debugmsg( "tried to make a corpse with an invalid mtype id" );
    }

    itype_id corpse_type = mt == mtype_id::NULL_ID() ? itype_corpse_generic_human : itype_corpse;

    item result( corpse_type, turn );
    result.runtime_state_.ensure_corpse_data().corpse = &mt.obj();

    if( result.runtime_state_.corpse_ptr()->has_flag( mon_flag_REVIVES ) ) {
        if( ccb::sim::random::chance( world,  20 ) ) {
            result.set_flag( flag_REVIVE_SPECIAL );
        }
        result.set_var( "upgrade_time", upgrade_time );
    }

    if( !mt->zombify_into.is_empty() &&
        options_manager::get_option<bool>(
            world ? world->options() : DynamicDataLoader::get_instance().options(),
            "ZOMBIFY_INTO_ENABLED" ) ) {
        result.set_var( "zombie_form", mt->zombify_into.c_str() );
    }

    // This is unconditional because the const itemructor above sets result.name to
    // "human corpse".
    result.runtime_state_.ensure_corpse_data().corpse_name = name;

    return result;
}

item &item::convert( const itype_id &new_type, Character *carrier )
{
    ccb::sim::scripting::domain_script_port(
        ( carrier != nullptr && carrier->world() != nullptr ) ? carrier->world() : runtime_state_.world )
    .retire_item_handle_identity( *this );
    // Carry over relative rot similar to crafting
    const double rel_rot = ccb::domains::items::get_relative_rot( *this );
    const bool was_counted_by_charges = count_by_charges();
    type = find_type( new_type );
    const time_point convert_now =
        ( carrier != nullptr && carrier->world() != nullptr )
        ? calendar::now( carrier->world() )
        : ( runtime_state_.last_temp_check != calendar::turn_zero
            ? runtime_state_.last_temp_check : runtime_state_.bday );
    ccb::domains::items::set_relative_rot( *this,  rel_rot, convert_now );
    tags_state_.requires_tags_processing = true; // new type may have "active" flags
    item temp( *this );
    temp.contents = item_contents( type->pockets );
    for( const item *it : contents.mods() ) {
        if( !temp.put_in( *it, pocket_type::MOD ).success() ) {
            debugmsg( "failed to insert mod" );
        }
    }
    ccb::domains::items::update_modified_pockets( temp );
    temp.contents.combine( contents, true );
    contents = temp.contents;
    runtime_state_.current_phase = new_type->phase;
    if( was_counted_by_charges != count_by_charges() ) {
        charges = new_type->charges_default();
    }

    const ccb::sim::WorldRuntime *const effective_world =
        ( carrier != nullptr && carrier->world() != nullptr ) ? carrier->world() : runtime_state_.world;
    const time_point now = calendar::now( effective_world );
    if( temp.type->countdown_interval > 0_seconds ) {
        countdown_point = now + type->countdown_interval;
        active = true;
    }
    if( carrier && carrier->has_item( *this ) ) {
        ccb::domains::character::on_item_acquire( *( carrier ),  *this );
    }

    item_counter = 0;
    ccb::domains::items::update_link_traits( *this, now );
    ccb::domains::items::update_inherited_flags( *this );
    ccb::domains::items::update_prefix_suffix_flags( *this );
    return *this;
}

item &item::deactivate( Character *ch, bool alert )
{
    if( !active ) {
        return *this; // no-op
    }

    if( type->transform_into ) {
        if( ch && alert && !type->tool->revert_msg.empty() ) {
            ch->add_msg_if_player( m_info, type->tool->revert_msg.translated(), tname() );
        }
        type->transform_into.value().transform( ch, *this, true );
        active = false;

        if( ch ) {
            ccb::domains::character::clear_inventory_search_cache( *( ch ) );
        }
    }
    return *this;
}

item &item::activate()
{
    if( active ) {
        return *this; // no-op
    }

    active = true;

    return *this;
}

bool ccb::domains::items::activate_thrown( map &here, item &item_self,
        const tripoint_bub_ms &pos )
{
    return item_self.type->invoke( nullptr, item_self, &here, pos ).value_or( 0 );
}

bool ccb::domains::items::activate_thrown( item &item_self, const tripoint_bub_ms &pos )
{
    // WAVE2-CROSS-SHARD
    return item_self.type->invoke( nullptr, item_self, pos ).value_or( 0 );
}

item item::split( int qty )
{
    if( !count_by_charges() || qty <= 0 || qty >= charges ) {
        return item();
    }
    if( is_container() && !ccb::domains::items::container_type_pockets_empty( *this ) ) {
        debugmsg( "tried to split stackable container with contents: %s", tname() );
        return item();
    }
    item res = *this;
    res.charges = qty;
    charges -= qty;
    return res;
}

bool item::is_null() const
{
    // Actually, type should never by null at all.
    return ( type == nullptr || type == nullitem() || typeId().is_null() );
}

bool ccb::domains::items::is_frozen_liquid( const item &item_self )
{
    return item_self.made_of( phase_id::SOLID ) && item_self.made_of_from_type( phase_id::LIQUID );
}

int ccb::domains::items::charges_per_volume( const item &item_self,  const units::volume &vol,
        bool suppress_warning )
{
    int64_t ret;
    if( item_self.count_by_charges() ) {
        if( item_self.type->volume == 0_ml ) {
            if( !suppress_warning ) {
                debugmsg( "Item '%s' with zero volume", item_self.tname() );
            }
            return item::INFINITE_CHARGES;
        }
        // Type cast to prevent integer overflow with large volume containers like the cargo
        // dimension
        ret = vol * static_cast<int64_t>( item_self.type->stack_size ) / item_self.type->volume;
    } else {
        units::volume my_volume = item_self.volume();
        if( my_volume == 0_ml ) {
            if( !suppress_warning ) {
                debugmsg( "Item '%s' with zero volume", item_self.tname() );
            }
            return item::INFINITE_CHARGES;
        }
        ret = vol / my_volume;
    }
    return std::min( ret, static_cast<int64_t>( item::INFINITE_CHARGES ) );
}

int ccb::domains::items::charges_per_weight( const item &item_self,  const units::mass &m,
        bool suppress_warning )
{
    int64_t ret;
    units::mass my_weight = item_self.count_by_charges() ? item_self.type->weight : item_self.weight();
    if( my_weight == 0_gram ) {
        if( !suppress_warning ) {
            debugmsg( "Item '%s' with zero weight", item_self.tname() );
        }
        ret = item::INFINITE_CHARGES;
    } else {
        ret = m / my_weight;
    }
    return std::min( ret, static_cast<int64_t>( item::INFINITE_CHARGES ) );
}

bool is_crafting_component( const item &component )
{
    return ( ccb::domains::items::allow_crafting_component( component ) ||
             component.count_by_charges() ) && !component.is_filthy();
}

namespace ccb::domains::items
{

bool is_fresh( const item &item_self )
{
    return goes_bad( item_self ) && get_relative_rot( item_self ) < 0.1;
}

bool is_going_bad( const item &item_self )
{
    return get_relative_rot( item_self ) > 0.9;
}

bool rotten( const item &item_self )
{
    return get_relative_rot( item_self ) > 1.0;
}

time_duration get_rot( const item &item_self )
{
    return item_self.runtime_state().rot;
}

void mod_rot( item &item_self, const time_duration &val )
{
    item_self.runtime_state().rot += val;
}

void set_old_owner( item &item_self, const faction_id &temp_owner )
{
    item_self.runtime_state().old_owner = temp_owner;
}

void remove_old_owner( const item &item_self )
{
    item_self.runtime_state().old_owner = faction_id::NULL_ID();
}

void remove_owner( const item &item_self )
{
    item_self.runtime_state().owner = faction_id::NULL_ID();
}

ItemRuntimeState::ItemRuntimeState() = default;
ItemRuntimeState::~ItemRuntimeState() = default;

ItemRuntimeState::ItemRuntimeState( const ItemRuntimeState &other )
    : _itype_variant( other._itype_variant ),
      color_grading_override( other.color_grading_override ),
      craft_data_( other.craft_data_ ),
      corpse_data_( other.corpse_data_ ),
      link_( other.link_ ),
      rot( other.rot ),
      last_temp_check( other.last_temp_check ),
      bday( other.bday ),
      current_phase( other.current_phase ),
      owner( other.owner ),
      old_owner( other.old_owner ),
      damage_( other.damage_ ),
      degradation_( other.degradation_ ),
      light( other.light ),
      cached_relative_encumbrance( other.cached_relative_encumbrance ),
      cached_category( other.cached_category ),
      browsed( other.browsed ),
      additional_encumbrance( other.additional_encumbrance ),
      uid_( generate_next_item_uid( other.world ) ),
      world( other.world ) {}

ItemRuntimeState &ItemRuntimeState::operator=( const ItemRuntimeState &other )
{
    if( this == &other ) {
        return *this;
    }
    _itype_variant = other._itype_variant;
    color_grading_override = other.color_grading_override;
    craft_data_ = other.craft_data_;
    corpse_data_ = other.corpse_data_;
    link_ = other.link_;
    rot = other.rot;
    last_temp_check = other.last_temp_check;
    bday = other.bday;
    current_phase = other.current_phase;
    owner = other.owner;
    old_owner = other.old_owner;
    damage_ = other.damage_;
    degradation_ = other.degradation_;
    light = other.light;
    cached_relative_encumbrance = other.cached_relative_encumbrance;
    cached_category = other.cached_category;
    browsed = other.browsed;
    additional_encumbrance = other.additional_encumbrance;
    if( other.world != nullptr ) {
        world = other.world;
    }
    uid_.deserialize( generate_next_item_uid( world ) );
    return *this;
}

ItemRuntimeState::ItemRuntimeState( ItemRuntimeState &&other ) noexcept = default;

ItemRuntimeState &ItemRuntimeState::operator=( ItemRuntimeState &&other ) noexcept
{
    if( this == &other ) {
        return *this;
    }
    _itype_variant = other._itype_variant;
    color_grading_override = std::move( other.color_grading_override );
    craft_data_ = std::move( other.craft_data_ );
    corpse_data_ = std::move( other.corpse_data_ );
    link_ = std::move( other.link_ );
    rot = other.rot;
    last_temp_check = other.last_temp_check;
    bday = other.bday;
    current_phase = other.current_phase;
    owner = other.owner;
    old_owner = other.old_owner;
    damage_ = other.damage_;
    degradation_ = other.degradation_;
    light = other.light;
    cached_relative_encumbrance = std::move( other.cached_relative_encumbrance );
    cached_category = std::move( other.cached_category );
    browsed = other.browsed;
    additional_encumbrance = other.additional_encumbrance;
    uid_ = std::move( other.uid_ );
    if( other.world != nullptr ) {
        world = other.world;
    }
    return *this;
}

} // namespace ccb::domains::items

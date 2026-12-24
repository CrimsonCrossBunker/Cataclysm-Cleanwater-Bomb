#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_io.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json_loader.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mtype.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"

static const itype_id itype_camera( "camera" );
static const itype_id itype_camera_pro( "camera_pro" );
static const itype_id itype_efile_photos( "efile_photos" );
static const itype_id itype_efile_recipes( "efile_recipes" );
static const itype_id itype_eink_tablet_pc( "eink_tablet_pc" );
static const itype_id itype_ksg( "ksg" );
static const itype_id itype_ksg_aux_shotgun( "ksg_aux_shotgun" );
static const itype_id itype_laptop( "laptop" );
static const itype_id itype_memory_card( "memory_card" );
static const itype_id itype_rad_badge( "rad_badge" );
static const itype_id itype_radio( "radio" );
static const itype_id itype_radio_on( "radio_on" );
static const itype_id itype_smart_phone( "smart_phone" );
static const itype_id itype_usb_drive( "usb_drive" );

static const std::string TIED_DOWN_FURNITURE = "tied_down_furniture";

// Template parameter because item::craft_data is private and I don't want to make it public.
template<typename T>
static void load_legacy_craft_data( io::JsonObjectInputArchive &archive, T &value )
{
    archive.allow_omitted_members();
    if( archive.has_member( "making" ) ) {
        value = cata::make_value<typename T::element_type>();
        value->deserialize( archive );
    }
}

// Dummy function as we never load anything from an output archive.
template<typename T>
static void load_legacy_craft_data( io::JsonObjectOutputArchive &, T & )
{
}

namespace
{

template<typename Archive>
void io_item_vars_and_state_fields( item &it, Archive &archive, item_load_context context,
                                    int &cur_phase )
{
    auto &rt = it.runtime_state();
    auto &tags = it.tags_state();

    archive.io( "energy", it.energy, 0_mJ );

    cur_phase = static_cast<int>( rt.current_phase );
    archive.io( "burnt", it.burnt, 0 );
    archive.io( "poison", it.poison, 0 );
    archive.io( "frequency", it.frequency, 0 );
    archive.io( "snip_id", it.snip_id, snippet_id::NULL_ID() );
    // NB! field is named `irridation` in legacy files
    archive.io( "irridation", it.irradiation, 0 );
    archive.io( "bday", rt.bday, calendar::turn_zero );
    archive.io( "mission_id", it.mission_id, -1 );
    archive.io( "player_id", it.player_id, -1 );
    archive.io( "item_vars", tags.item_vars, io::empty_default_tag() );
    if constexpr( Archive::is_input::value ) {
        tags.has_item_vars_ = !tags.item_vars.empty();
    }

    if( Archive::is_input::value && context == item_load_context::saved_game &&
        savegame_loading_version < 36 ) {
        const std::string prefix = "npctalk_var_";
        for( auto i = tags.item_vars.begin(); i != tags.item_vars.end(); ) {
            if( i->first.rfind( prefix, 0 ) == 0 ) {
                global_variables::impl_t::node_type extracted = ( *tags.item_vars ).extract( i++ );
                std::string new_key = extracted.key().substr( prefix.size() );
                extracted.key() = new_key;
                tags.item_vars.insert( std::move( extracted ) );
            } else {
                ++i;
            }
        }
    }

    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        if( auto var = tags.item_vars.find( TIED_DOWN_FURNITURE ); var != tags.item_vars.end() ) {
            const furn_str_id furnstr( var->second.str() );
            if( auto mig = ccb::internal::savegame_split::furn_migrations().find( furnstr );
                mig != ccb::internal::savegame_split::furn_migrations().end() ) {
                it.set_var( TIED_DOWN_FURNITURE, mig->second.second.str() );
            }
        }
    }

    std::string tmp_corpse_name = rt.corpse_name_ref();
    archive.io( "name", tmp_corpse_name, std::string() );
    if constexpr( Archive::is_input::value ) {
        if( !tmp_corpse_name.empty() || rt.corpse_data_ ) {
            rt.ensure_corpse_data().corpse_name = std::move( tmp_corpse_name );
        }
    }
    archive.io( "owner", rt.owner, faction_id::NULL_ID() );
    archive.io( "old_owner", rt.old_owner, faction_id::NULL_ID() );
    archive.io( "invlet", it.invlet, '\0' );
    archive.io( "damaged", rt.damage_, 0 );
    archive.io( "degradation", rt.degradation_, 0 );
    archive.io( "active", it.active, false );
    archive.io( "is_favorite", it.is_favorite, false );
    archive.io( "item_counter", it.item_counter, static_cast<decltype( it.item_counter )>( 0 ) );
    archive.io( "countdown_point", it.countdown_point, calendar::turn_max );
    archive.io( "wetness", it.wetness, 0 );
    harvest_drop_type_id tmp_dropped_from = rt.dropped_from_id();
    archive.io( "dropped_from", tmp_dropped_from, harvest_drop_type_id::NULL_ID() );
    if constexpr( Archive::is_input::value ) {
        if( !tmp_dropped_from.is_null() || rt.corpse_data_ ) {
            rt.ensure_corpse_data().dropped_from = tmp_dropped_from;
        }
    }
    archive.io( "rot", rt.rot, 0_turns );
    archive.io( "last_temp_check", rt.last_temp_check, calendar::turn_zero );
    archive.io( "current_phase", cur_phase, static_cast<int>( it.type->phase ) );
    archive.io( "techniques", tags.techniques, io::empty_default_tag() );
    archive.io( "faults", it.faults, io::empty_default_tag() );
    archive.io( "item_tags", tags.item_tags, io::empty_default_tag() );
}

template<typename Archive>
void io_item_components_and_attachments( item &it, Archive &archive, item_load_context context,
        const itype_id &orig )
{
    auto &rt = it.runtime_state();
    const auto load_corpse = [&rt]( const std::string & id ) {
        if( itype_id( id ).is_null() ) {
            if( rt.corpse_data_ ) {
                rt.corpse_data_->corpse = nullptr;
            }
        } else {
            rt.ensure_corpse_data().corpse = &mtype_id( id ).obj();
        }
    };

    if( !it.has_flag( flag_NUTRIENT_OVERRIDE ) ) {
        if constexpr( Archive::is_input::value ) {
            if( context == item_load_context::current_state ) {
                it.components.clear();
                if( archive.has_member( "components" ) ) {
                    it.components.deserialize( archive.get_member( "components" ), context );
                }
            } else {
                archive.io( "components", it.components, io::empty_default_tag() );
            }
        } else {
            archive.io( "components", it.components, io::empty_default_tag() );
        }
    }
    archive.io( "specific_energy", it.specific_energy, units::from_joule_per_gram( -10.f ) );
    archive.io( "temperature", it.temperature, units::from_kelvin( 0.f ) );
    archive.io( "recipe_charges", it.recipe_charges, 1 );
    archive.io( "template_traits", it.template_traits );
    // Legacy: remove flag check/unset after 0.F
    archive.io( "ethereal", it.ethereal, it.has_flag( flag_ETHEREAL_ITEM ) );
    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        it.unset_flag( flag_ETHEREAL_ITEM );
    }
    const mtype *tmp_corpse = rt.corpse_ptr();
    archive.template io<const mtype>( "corpse", tmp_corpse, load_corpse,
    []( const mtype & i ) {
        return i.id.str();
    } );
    if constexpr( Archive::is_input::value ) {
        if( rt.corpse_data_ && rt.corpse_data_->corpse == nullptr &&
            rt.corpse_data_->corpse_name.empty() &&
            rt.corpse_data_->dropped_from.is_null() ) {
            rt.corpse_data_.reset();
        }
    }
    archive.io( "craft_data", rt.craft_data_, decltype( rt.craft_data_ )() );
    const auto ivload = [&it, context]( const std::string & variant ) {
        if( ccb::domains::items::possible_itype_variant( it, variant ) ) {
            ccb::domains::items::set_itype_variant( it, variant );
        } else if( context == item_load_context::saved_game ) {
            item_controller->migrate_item_from_variant( it, variant );
        }
    };
    const auto ivsave = []( const itype_variant_data * iv ) {
        return iv->id;
    };
    archive.io( "variant", rt._itype_variant, ivload, ivsave, false );
    archive.io( "color_grading_mask", rt.color_grading_override,
                std::optional<color_grading_mask>() );
    archive.io( "light", rt.light.luminance, nolight.luminance );
    archive.io( "light_width", rt.light.width, nolight.width );
    archive.io( "light_dir", rt.light.direction, nolight.direction );

    static const cata::value_ptr<relic> null_relic_ptr = nullptr;
    archive.io( "relic_data", it.relic_data, null_relic_ptr );
    if( Archive::is_input::value && context == item_load_context::saved_game &&
        it.relic_data && it.type->relic_data ) {
        it.relic_data->restore_template_behaviors( *it.type->relic_data );
    }
    static const cata::value_ptr<item::link_data> null_link_ptr = nullptr;
    archive.io( "link_data", rt.link_, null_link_ptr );
    if constexpr( Archive::is_input::value ) {
        if( ccb::domains::items::has_link_data( it ) ) {
            ccb::sim::WorldRuntime *const world = archive.world();
            if( world != nullptr && world->active_map_context() != nullptr ) {
                const optional_vpart_position vp =
                    world->current_map().veh_at( ccb::domains::items::link( it ).t_abs_pos );
                if( vp ) {
                    ccb::domains::items::link( it ).t_veh = vp.value().vehicle().get_safe_reference();
                }
            }
        }
    }
    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        item_controller->migrate_item( orig, it );
    }
}

template<typename Archive>
void migrate_loaded_item_legacy_fields( item &it, Archive &archive )
{
    auto &rt = it.runtime_state();
    auto &tags = it.tags_state();

    load_legacy_craft_data( archive, rt.craft_data_ );

    int note = 0;
    const bool note_read = archive.read( "note", note );
    if( it.poison != 0 && note == 0 && !it.type->snippet_category.empty() ) {
        std::swap( note, it.poison );
    }
    if( it.poison != 0 && it.frequency == 0 &&
        ( it.typeId() == itype_radio_on || it.typeId() == itype_radio ) ) {
        std::swap( it.frequency, it.poison );
    }
    if( it.poison != 0 && it.irradiation == 0 && it.typeId() == itype_rad_badge ) {
        std::swap( it.irradiation, it.poison );
    }

    if( it.temperature > 100000_K ) {
        it.temperature /= 100000;
        it.specific_energy /= 100000;
    }

    erase_if( tags.item_tags, [&]( const flag_id & f ) {
        return !f.is_valid();
    } );

    tags.hot_flags_own = 0;
    const item::FlagsSetType &owned = tags.item_tags;
    for( const flag_id &f : owned ) {
        tags.hot_flags_own |= hot_bit_for( f );
    }

    if( note_read ) {
        it.snip_id = SNIPPET.migrate_hash_to_id( note );
    } else {
        std::optional<std::string> snip;
        if( archive.read( "snippet_id", snip ) && snip ) {
            it.snip_id = snippet_id( snip.value() );
        }
    }

    if( it.count_by_charges() && it.charges <= 0 ) {
        it.charges = item( it.type, calendar::turn_zero ).charges;
    }

    if( ccb::domains::items::has_temperature( it ) ) {
        it.active = true;
    }
    if( !it.active && ( it.has_own_flag( flag_HOT ) || it.has_own_flag( flag_COLD ) ||
                        it.has_own_flag( flag_WET ) ) ) {
        it.active = true;
    }

    if( !ccb::domains::items::has_temperature( it ) &&
        ( rt.last_temp_check != calendar::turn_zero || it.has_own_flag( flag_HOT ) ||
          it.has_own_flag( flag_COLD ) || it.has_own_flag( flag_FROZEN ) ) ) {
        bool abort = false;
        if( it.active ) {
            if( ccb::internal::savegame_split::temperature_removal_blacklist().count(
                    it.type->get_id() ) != 0 ) {
                it.active = false;
            } else {
                debugmsg( "Item %s is active and tracking temperature, but it should not!",
                          it.type->get_id().str() );
                abort = true;
            }
        }
        if( !abort ) {
            rt.last_temp_check = calendar::turn_zero;
            it.unset_flag( flag_HOT );
            it.unset_flag( flag_COLD );
            it.unset_flag( flag_FROZEN );
        }
    }

    std::string mode;
    if( archive.read( "mode", mode ) ) {
        ccb::domains::items::gun_set_mode( it, gun_mode_id( mode ) );
    }

    if( ccb::domains::items::get_chapters( it ) == 0 ) {
        for( auto iter = tags.item_vars.begin(); iter != tags.item_vars.end(); ) {
            if( iter->first.compare( 0, 19, "remaining-chapters-" ) == 0 ) {
                tags.item_vars.erase( iter++ );
            } else {
                ++iter;
            }
        }
    }
}

void finalize_loaded_item_phase_and_charges( item &it, int cur_phase )
{
    auto &rt = it.runtime_state();
    auto &tags = it.tags_state();

    static const std::set<std::string> removed_item_vars = {
        "SL_PREFER_UP", "SL_PREFER_DOWN", "SL_PREFER_RIGHT", "SL_PREFER_LEFT",
        "SL_SPOT_X", "SL_SPOT_Y", "SL_POWER", "SL_DIR",
        "item_label_type", "item_note_type"
    };
    for( const std::string &var : removed_item_vars ) {
        tags.item_vars.erase( var );
    }
    tags.has_item_vars_ = !tags.item_vars.empty();

    rt.current_phase = static_cast<phase_id>( cur_phase );
    if( !ccb::domains::items::has_temperature( it ) && it.type->phase == phase_id::LIQUID ) {
        it.unset_flag( flag_FROZEN );
        rt.current_phase = it.type->phase;
    }
    if( it.has_own_flag( flag_FROZEN ) && rt.current_phase == phase_id::LIQUID ) {
        rt.current_phase = phase_id::SOLID;
    }
    if( it.is_corpse() && !it.active ) {
        it.active = true;
    }
    if( it.active && it.type->countdown_action && it.countdown_point == calendar::turn_max ) {
        it.countdown_point = calendar::turn_zero + time_duration::from_seconds( it.charges ) +
                             time_duration::from_seconds( it.item_counter );
        it.charges = 0;
        it.item_counter = 0;
    }
    if( it.charges != 0 && !it.type->can_have_charges() ) {
        bool still_has_charges = false;
        if( ccb::internal::savegame_split::charge_removal_blacklist().count(
                it.type->get_id() ) == 0 ) {
            for( int i = 0; i < it.charges - 1; i++ ) {
                item copy( it.type );
                if( copy.charges != 0 ) {
                    still_has_charges = true;
                    copy.charges = 0;
                }
                it.put_in( copy, pocket_type::MIGRATION );
            }
            if( still_has_charges ) {
                debugmsg( "Item %s can't have charges, but still had them after migration.",
                          it.type->get_id().str() );
            }
        }
        it.charges = 0;
    }
}

void migrate_loaded_item_ksg_and_edevices( item &it )
{
    // Restore the separate second tube in saves from the combined-magazine KSG.
    // Do this after reading saved mods so an existing tube is never duplicated.
    if( it.typeId() == itype_ksg && !ccb::domains::items::gunmod_find( it, itype_ksg_aux_shotgun ) ) {
        it.put_in( item( itype_ksg_aux_shotgun, ccb::domains::items::birthday( it ) ), pocket_type::MOD );
        item *second_tube = ccb::domains::items::gunmod_find( it, itype_ksg_aux_shotgun );
        if( second_tube && it.ammo_remaining() > 0 &&
            it.ammo_remaining() > ccb::domains::items::ammo_capacity( it,
                    ccb::domains::items::first_ammo( it ).ammo_type(), false,
                    it.runtime_state().world ) ) {
            // Preserve rounds loaded into the former 14-round combined magazine.
            const int excess = it.ammo_remaining() - ccb::domains::items::ammo_capacity( it,
                               ccb::domains::items::first_ammo( it ).ammo_type(), false,
                               it.runtime_state().world );
            const int transfer = std::min( excess,
                                           ccb::domains::items::remaining_ammo_capacity( *second_tube ) );
            item rounds = ccb::domains::items::first_ammo( it );
            rounds.charges = transfer;
            if( transfer > 0 && second_tube->put_in( rounds, pocket_type::MAGAZINE ).success() ) {
                ccb::domains::items::first_ammo( it ).charges -= transfer;
            }
        }
    }

    const std::set<itype_id> migrated_edevice_itypes = {
        itype_camera, itype_camera_pro, itype_laptop, itype_eink_tablet_pc,
        itype_smart_phone, itype_memory_card, itype_usb_drive
    };
    if( migrated_edevice_itypes.find( it.typeId() ) != migrated_edevice_itypes.end() ) {
        item *recipe_catalog = ccb::domains::items::get_recipe_catalog( it );
        const std::set<recipe_id> recipes = ccb::domains::items::get_saved_recipes( it );
        if( !recipes.empty() && recipe_catalog == nullptr ) {
            item new_recipe_catalog( itype_efile_recipes );
            ccb::domains::items::set_saved_recipes( new_recipe_catalog, recipes );
            it.put_in( new_recipe_catalog, pocket_type::E_FILE_STORAGE );
        }
        std::vector<item::extended_photo_def> extended_photos;
        ccb::domains::items::read_extended_photos( it, extended_photos, "CAMERA_EXTENDED_PHOTOS", true );
        ccb::domains::items::read_extended_photos( it, extended_photos, "MC_EXTENDED_PHOTOS", true );
        ccb::domains::items::read_extended_photos( it, extended_photos, "EIPC_EXTENDED_PHOTOS", true );
        item *photo_gallery = ccb::domains::items::get_photo_gallery( it );
        if( !extended_photos.empty() && photo_gallery == nullptr ) {
            item new_photo_gallery( itype_efile_photos );
            ccb::domains::items::write_extended_photos( new_photo_gallery, extended_photos,
                    "CAMERA_EXTENDED_PHOTOS" );
            it.put_in( new_photo_gallery, pocket_type::E_FILE_STORAGE );
        }
    }
    if( !ccb::domains::items::has_itype_variant( it, false ) &&
        ccb::domains::items::can_have_itype_variant( it ) ) {
        if( ccb::domains::items::possible_itype_variant( it, it.typeId().str() ) ) {
            ccb::domains::items::set_itype_variant( it, it.typeId().str() );
        } else {
            ccb::domains::items::select_itype_variant( it );
        }
    }
}

} // namespace

template<typename Archive>
void item::io( Archive &archive, item_load_context context )
{
    itype_id orig;
    const auto load_type = [&]( const std::string & id ) {
        orig = itype_id( id );
        if( context == item_load_context::current_state ) {
            type = find_type( orig );
            contents = item_contents( type->pockets );
        } else {
            convert( item_controller->migrate_id( orig ) );
        }
    };
    archive.template io<const itype>( "typeid", type, load_type, []( const itype & i ) {
        return i.get_id().str();
    }, io::required_tag() );

    archive.io( "uid", runtime_state_.uid_, item_uid() );
    if constexpr( Archive::is_input::value ) {
        if( runtime_state_.world != nullptr ) {
            if( runtime_state_.uid_.is_valid() ) {
                runtime_state_.world->observe_item_uid( runtime_state_.uid_.get_value() );
            } else if( context == item_load_context::saved_game ) {
                runtime_state_.uid_ = item_uid( generate_next_item_uid( runtime_state_.world ) );
            }
        }
    }

    archive.io( "charges", charges, 0 );
    if constexpr( Archive::is_input::value ) {
        if( context == item_load_context::saved_game ) {
            charges = std::max( charges, 0 );
        }
    }

    int cur_phase = 0;
    io_item_vars_and_state_fields( *this, archive, context, cur_phase );
    io_item_components_and_attachments( *this, archive, context, orig );

    if( !Archive::is_input::value ) {
        return;
    }
    if( context == item_load_context::current_state ) {
        runtime_state_.current_phase = static_cast<phase_id>( cur_phase );
        tags_state_.requires_tags_processing = true;
        return;
    }
    migrate_loaded_item_legacy_fields( *this, archive );
    finalize_loaded_item_phase_and_charges( *this, cur_phase );
}

void ccb::domains::items::migrate_content_item( item &item_self,  const item &contained )
{
    if( contained.is_gunmod() || ccb::domains::items::is_toolmod( contained ) ) {
        item_self.put_in( contained, pocket_type::MOD );
    } else if( item_self.typeId() == itype_usb_drive ) {
        // as of this migration, only usb_drive has any software in it.
        item_self.put_in( contained, pocket_type::E_FILE_STORAGE );
    } else if( item_self.get_contents().insert_item( contained, pocket_type::MAGAZINE ).success() ||
               item_self.get_contents().insert_item( contained, pocket_type::MAGAZINE_WELL ).success() ) {
        // left intentionally blank
    } else if( item_self.is_corpse() ) {
        item_self.put_in( contained, pocket_type::CORPSE );
    } else if( ccb::domains::items::can_contain( item_self,  contained ).success() ) {
        item_self.put_in( contained, pocket_type::CONTAINER );
    } else {
        // we want this to silently fail - the contents will fall out later
        item_self.put_in( contained, pocket_type::MIGRATION );
    }
}

namespace
{

void migrate_legacy_software_pockets( item &target )
{
    auto pockets_e_legacy = []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::SOFTWARE );
    };
    auto pockets_new_efile = []( item_pocket const & pocket ) {
        return pocket.is_type( pocket_type::E_FILE_STORAGE );
    };
    std::vector<item_pocket *> pockets = target.get_contents().get_pockets( pockets_new_efile );
    item_pocket *const new_efile_storage = !pockets.empty() ? pockets.front() : nullptr;

    for( item_pocket *const pocket : target.get_contents().get_pockets( pockets_e_legacy ) ) {
        for( const item *const it : pocket->all_items_top() ) {
            if( new_efile_storage == nullptr ) {
                debugmsg( "efile storage pocket needed for item: %s", target.tname() );
                continue;
            }
            std::optional<item> removed_item = pocket->remove_item( *it );
            if( removed_item ) {
                new_efile_storage->add( *removed_item );
            }
        }
    }
}

} // namespace

void item::deserialize( const JsonObject &data, item_load_context context )
{
    data.allow_omitted_members();
    if( runtime_state_.world == nullptr && data.world() != nullptr ) {
        runtime_state_.world = data.world();
    }
    // Since deserialization is handled by the archive, don't check it here.
    // CATA_DO_NOT_CHECK_SERIALIZE
    io::JsonObjectInputArchive archive( data );
    io( archive, context );
    archive.allow_omitted_members();
    data.copy_visited_members( archive );

    //*** ITEM MIGRATION (remove in O.I) ***
    if( data.has_object( "contents" ) ) {
        item_contents read_contents;
        read_contents.deserialize( data.get_object( "contents" ), context );
        contents.read_mods( read_contents );
        ccb::domains::items::update_modified_pockets( *this );
        contents.combine( std::move( read_contents ), false, true, false, true );

        if( context == item_load_context::saved_game ) {
            migrate_legacy_software_pockets( *this );
        }
        // contents may not be empty if other migration happened in item::io
    } else if( contents.empty() ) { // empty contents was not serialized, recreate pockets from the type
        contents = item_contents( type->pockets );
    }

    if( runtime_state_.world != nullptr ) {
        ccb::domains::items::bind_item_world( *this, runtime_state_.world );
    }
    if( context == item_load_context::current_state ) {
        ccb::domains::items::update_inherited_flags( *this );
        ccb::domains::items::update_prefix_suffix_flags( *this );
        return;
    }

    migrate_loaded_item_ksg_and_edevices( *this );
    ccb::domains::items::update_inherited_flags( *this );
}

item item::from_current_state( const JsonObject &data )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( data.world() ) );
    const itype_id id( data.get_string( "typeid" ) );
    if( !id.is_valid() ) {
        data.throw_error_at( "typeid", "Unknown current item type" );
    }
    int64_t stored_uid = 0;
    if( !data.read( "uid", stored_uid ) || stored_uid <= 0 ) {
        data.throw_error_at( "uid", "Current item state requires a valid identity" );
    }
    item restored;
    restored.deserialize( data, item_load_context::current_state );
    return restored;
}

void item::apply_current_state( item &&state, bool include_contents )
{
    // safe_reference_anchor intentionally invalidates references even on move.
    // Apply the archive fields in place instead of assigning the C++ object:
    // the lifetime/anchor stays untouched and new serialized fields are covered.
    const ccb::sim::WorldRuntime *const target_world =
        runtime_state_.world != nullptr ? runtime_state_.world : state.runtime_state_.world;
    std::ostringstream encoded;
    {
        JsonOut out( encoded );
        state.store_current_state( out );
    }
    const JsonValue encoded_value = json_loader::from_string( encoded.str() );
    encoded_value.bind_world( const_cast<ccb::sim::WorldRuntime *>( target_world ) );
    const JsonObject data = encoded_value.get_object();
    if( include_contents ) {
        contents.apply_current_state( std::move( state.contents ) );
    }
    auto retained_contents = std::move( contents );
    components.clear();
    io::JsonObjectInputArchive archive( data );
    io( archive, item_load_context::current_state );
    archive.allow_omitted_members();
    data.allow_omitted_members();
    contents = std::move( retained_contents );
    if( target_world != nullptr ) {
        ccb::domains::items::bind_item_world( *this, target_world );
    }
    on_contents_changed();
    ccb::domains::items::update_prefix_suffix_flags( *this );
}

void item::store_current_state( JsonOut &json ) const
{
    // Scalar state only. Contents are replicated independently unless their
    // topology changes, so a running tool does not serialize its whole backpack.
    io::JsonObjectOutputArchive archive( json );
    const_cast<item *>( this )->io( archive, item_load_context::current_state );
}

void item::serialize( JsonOut &json ) const
{
    // Skip the serialization check because this is forwarding serialization to
    // another function
    // CATA_DO_NOT_CHECK_SERIALIZE

    io::JsonObjectOutputArchive archive( json );
    const_cast<item *>( this )->io( archive );
    if( !contents.empty_with_no_mods() || contents.has_additional_pockets() ) {
        json.member( "contents", contents );
    }
}

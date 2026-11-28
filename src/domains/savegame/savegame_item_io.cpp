#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_io.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "debug.h"
#include "faction.h"
#include "flag.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_pocket.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "mtype.h"
#include "relic.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "text_snippets.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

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

template<typename Archive>
void item::io( Archive &archive, item_load_context context )
{

    itype_id orig; // original ID as loaded from JSON
    const auto load_type = [&]( const std::string & id ) {
        orig = itype_id( id );
        if( context == item_load_context::current_state ) {
            type = find_type( orig );
            contents = item_contents( type->pockets );
        } else {
            convert( item_controller->migrate_id( orig ) );
        }
    };

    const auto load_corpse = [this]( const std::string & id ) {
        if( itype_id( id ).is_null() ) {
            // backwards compatibility, nullptr should not be stored at all
            if( runtime_state_.corpse_data_ ) {
                runtime_state_.corpse_data_->corpse = nullptr;
            }
        } else {
            runtime_state_.ensure_corpse_data().corpse = &mtype_id( id ).obj();
        }
    };
    archive.template io<const itype>( "typeid", type, load_type, []( const itype & i ) {
        return i.get_id().str();
    }, io::required_tag() );

    // Persistent unique identifier for item instances
    archive.io( "uid", uid_, item_uid() );
    if constexpr( Archive::is_input::value ) {
        if( context == item_load_context::saved_game && !uid_.is_valid() ) {
            uid_ = item_uid( generate_next_item_uid() );
        }
    }

    // normalize legacy saves to always have charges >= 0
    archive.io( "charges", charges, 0 );
    if constexpr( Archive::is_input::value ) {
        if( context == item_load_context::saved_game ) {
            charges = std::max( charges, 0 );
        }
    }

    archive.io( "energy", energy, 0_mJ );

    int cur_phase = static_cast<int>( runtime_state_.current_phase );
    archive.io( "burnt", burnt, 0 );
    archive.io( "poison", poison, 0 );
    archive.io( "frequency", frequency, 0 );
    archive.io( "snip_id", snip_id, snippet_id::NULL_ID() );
    // NB! field is named `irridation` in legacy files
    archive.io( "irridation", irradiation, 0 );
    archive.io( "bday", runtime_state_.bday, calendar::start_of_cataclysm );
    archive.io( "mission_id", mission_id, -1 );
    archive.io( "player_id", player_id, -1 );
    // item variables
    archive.io( "item_vars", tags_state_.item_vars, io::empty_default_tag() );
    // archive.io fills item_vars without touching has_item_vars_; set it now so
    // the var accessors are correct for the load-time migrations that run below.
    // (The final resync near the end of this function fixes the post-erase state.)
    if constexpr( Archive::is_input::value ) {
        tags_state_.has_item_vars_ = !tags_state_.item_vars.empty();
    }

    // game::legacy_migrate_npctalk_var_prefix( item_vars );
    // doesn't work here, because item_vars is cata::heap<std::map<>>, not std::unordered_map<>
    // remove after 0.J
    if( Archive::is_input::value && context == item_load_context::saved_game &&
        savegame_loading_version < 36 ) {
        const std::string prefix = "npctalk_var_";
        for( auto i = tags_state_.item_vars.begin(); i != tags_state_.item_vars.end(); ) {
            if( i->first.rfind( prefix, 0 ) == 0 ) {
                global_variables::impl_t::node_type extracted = ( *tags_state_.item_vars ).extract( i++ );
                std::string new_key = extracted.key().substr( prefix.size() );
                extracted.key() = new_key;
                tags_state_.item_vars.insert( std::move( extracted ) );
            } else {
                ++i;
            }
        }
    }

    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        if( auto var = tags_state_.item_vars.find( TIED_DOWN_FURNITURE ); var != tags_state_.item_vars.end() ) {
            const furn_str_id furnstr( var->second.str() );
            if( auto it = ccb::internal::savegame_split::furn_migrations().find( furnstr );
                it != ccb::internal::savegame_split::furn_migrations().end() ) {
                set_var( TIED_DOWN_FURNITURE, it->second.second.str() );
            }
        }
    }

    // TODO: change default to empty string
    std::string tmp_corpse_name = runtime_state_.corpse_name_ref();
    archive.io( "name", tmp_corpse_name, std::string() );
    if constexpr( Archive::is_input::value ) {
        if( !tmp_corpse_name.empty() || runtime_state_.corpse_data_ ) {
            runtime_state_.ensure_corpse_data().corpse_name = std::move( tmp_corpse_name );
        }
    }
    archive.io( "owner", runtime_state_.owner, faction_id::NULL_ID() );
    archive.io( "old_owner", runtime_state_.old_owner, faction_id::NULL_ID() );
    archive.io( "invlet", invlet, '\0' );
    archive.io( "damaged", runtime_state_.damage_, 0 );
    archive.io( "degradation", runtime_state_.degradation_, 0 );
    archive.io( "active", active, false );
    archive.io( "is_favorite", is_favorite, false );
    archive.io( "item_counter", item_counter, static_cast<decltype( item_counter )>( 0 ) );
    archive.io( "countdown_point", countdown_point, calendar::turn_max );
    archive.io( "wetness", wetness, 0 );
    harvest_drop_type_id tmp_dropped_from = runtime_state_.dropped_from_id();
    archive.io( "dropped_from", tmp_dropped_from, harvest_drop_type_id::NULL_ID() );
    if constexpr( Archive::is_input::value ) {
        if( !tmp_dropped_from.is_null() || runtime_state_.corpse_data_ ) {
            runtime_state_.ensure_corpse_data().dropped_from = tmp_dropped_from;
        }
    }
    archive.io( "rot", runtime_state_.rot, 0_turns );
    archive.io( "last_temp_check", runtime_state_.last_temp_check, calendar::start_of_cataclysm );
    archive.io( "current_phase", cur_phase, static_cast<int>( type->phase ) );
    archive.io( "techniques", tags_state_.techniques, io::empty_default_tag() );
    archive.io( "faults", faults, io::empty_default_tag() );
    archive.io( "item_tags", tags_state_.item_tags, io::empty_default_tag() );
    if( !has_flag( flag_NUTRIENT_OVERRIDE ) ) {
        if constexpr( Archive::is_input::value ) {
            if( context == item_load_context::current_state ) {
                components.clear();
                if( archive.has_member( "components" ) ) {
                    components.deserialize( archive.get_member( "components" ), context );
                }
            } else {
                archive.io( "components", components, io::empty_default_tag() );
            }
        } else {
            archive.io( "components", components, io::empty_default_tag() );
        }
    }
    archive.io( "specific_energy", specific_energy, units::from_joule_per_gram( -10.f ) );
    archive.io( "temperature", temperature, units::from_kelvin( 0.f ) );
    archive.io( "recipe_charges", recipe_charges, 1 );
    archive.io( "template_traits", template_traits );
    // Legacy: remove flag check/unset after 0.F
    archive.io( "ethereal", ethereal, has_flag( flag_ETHEREAL_ITEM ) );
    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        unset_flag( flag_ETHEREAL_ITEM );
    }
    const mtype *tmp_corpse = runtime_state_.corpse_ptr();
    archive.template io<const mtype>( "corpse", tmp_corpse, load_corpse,
    []( const mtype & i ) {
        return i.id.str();
    } );
    if constexpr( Archive::is_input::value ) {
        if( runtime_state_.corpse_data_ && runtime_state_.corpse_data_->corpse == nullptr &&
            runtime_state_.corpse_data_->corpse_name.empty() &&
            runtime_state_.corpse_data_->dropped_from.is_null() ) {
            runtime_state_.corpse_data_.reset();
        }
    }
    archive.io( "craft_data", runtime_state_.craft_data_, decltype( runtime_state_.craft_data_ )() );
    const auto ivload = [this, context]( const std::string & variant ) {
        if( ccb::domains::items::possible_itype_variant( *this,  variant ) ) {
            ccb::domains::items::set_itype_variant( *this,  variant );
        } else if( context == item_load_context::saved_game ) {
            item_controller->migrate_item_from_variant( *this, variant );
        }
    };
    const auto ivsave = []( const itype_variant_data * iv ) {
        return iv->id;
    };
    archive.io( "variant", runtime_state_._itype_variant, ivload, ivsave, false );
    archive.io( "light", runtime_state_.light.luminance, nolight.luminance );
    archive.io( "light_width", runtime_state_.light.width, nolight.width );
    archive.io( "light_dir", runtime_state_.light.direction, nolight.direction );

    static const cata::value_ptr<relic> null_relic_ptr = nullptr;
    archive.io( "relic_data", relic_data, null_relic_ptr );
    if( Archive::is_input::value && context == item_load_context::saved_game &&
        relic_data && type->relic_data ) {
        relic_data->restore_template_behaviors( *type->relic_data );
    }
    static const cata::value_ptr<link_data> null_link_ptr = nullptr;
    archive.io( "link_data", runtime_state_.link_, null_link_ptr );
    if( Archive::is_input::value && ccb::domains::items::has_link_data( *this ) ) {
        const optional_vpart_position vp = get_map().veh_at( ccb::domains::items::link( *this ).t_abs_pos );
        if( vp ) {
            ccb::domains::items::link( *this ).t_veh = vp.value().vehicle().get_safe_reference();
        }
    }

    if( Archive::is_input::value && context == item_load_context::saved_game ) {
        item_controller->migrate_item( orig, *this );
    }

    if( !Archive::is_input::value ) {
        return;
    }
    if( context == item_load_context::current_state ) {
        runtime_state_.current_phase = static_cast<phase_id>( cur_phase );
        tags_state_.requires_tags_processing = true;
        return;
    }
    /* Loading has finished, following code is to ensure consistency and fixes bugs in saves. */

    load_legacy_craft_data( archive, runtime_state_.craft_data_ );

    int note = 0;
    const bool note_read = archive.read( "note", note );

    // Old saves used to only contain one of those values (stored under "poison"), it would be
    // loaded into a union of those members. Now they are separate members and must be set separately.
    if( poison != 0 && note == 0 && !type->snippet_category.empty() ) {
        std::swap( note, poison );
    }
    if( poison != 0 && frequency == 0 && ( typeId() == itype_radio_on || typeId() == itype_radio ) ) {
        std::swap( frequency, poison );
    }
    if( poison != 0 && irradiation == 0 && typeId() == itype_rad_badge ) {
        std::swap( irradiation, poison );
    }

    // Compatibility with old 0.F saves
    // Tempreature used to be saved as 0.00001 K integer.
    // specific_energy used to be saved as 0.00001 J/g integer.
    if( temperature > 100000_K ) {
        temperature /= 100000;
        specific_energy /= 100000;
    }

    // erase all invalid flags (not defined in flags.json)
    // warning was generated earlier on load
    erase_if( tags_state_.item_tags, [&]( const flag_id & f ) {
        return !f.is_valid();
    } );

    tags_state_.hot_flags_own = 0;
    const item::FlagsSetType &owned = tags_state_.item_tags;
    for( const flag_id &f : owned ) {
        tags_state_.hot_flags_own |= hot_bit_for( f );
    }

    if( note_read ) {
        snip_id = SNIPPET.migrate_hash_to_id( note );
    } else {
        std::optional<std::string> snip;
        if( archive.read( "snippet_id", snip ) && snip ) {
            snip_id = snippet_id( snip.value() );
        }
    }

    // Compatibility for item type changes: for example soap changed from being a generic item
    // (item::charges -1 or 0 or anything else) to comestible (and thereby counted by charges),
    // old saves still have invalid charges, this fixes the charges value to the default charges.
    if( count_by_charges() && charges <= 0 ) {
        charges = item( type, calendar::turn_zero ).charges;
    }

    // Items from old saves before those items were temperature tracked need activating.
    if( ccb::domains::items::has_temperature( *this ) ) {
        active = true;
    }
    if( !active && ( has_own_flag( flag_HOT ) || has_own_flag( flag_COLD ) ||
                     has_own_flag( flag_WET ) ) ) {
        // Some hot/cold items from legacy saves may be inactive
        active = true;
    }

    // Former comestibles that no longer need temperature tracking
    if( !ccb::domains::items::has_temperature( *this ) && ( runtime_state_.last_temp_check != calendar::turn_zero || has_own_flag( flag_HOT ) ||
                                has_own_flag( flag_COLD ) || has_own_flag( flag_FROZEN ) ) ) {
        bool abort = false;
        if( active ) {
            if( ccb::internal::savegame_split::temperature_removal_blacklist().count( type->get_id() ) != 0 ) {
                // list of items that are safe for straightforward deactivation
                // NOTE: items that may be active for additional reasons other than temperature tracking
                // should be handled in separate special cases containing item-specific deactivation logic
                active = false;
            } else {
                // warn and bail in unexpected cases -- should be investigated
                debugmsg( "Item %s is active and tracking temperature, but it should not!", type->get_id().str() );
                // erroneous unsetting of last_temp_check/flags is hard to detect/rectify, so do not proceed
                abort = true;
            }
        }
        if( !abort ) {
            runtime_state_.last_temp_check = calendar::turn_zero;
            unset_flag( flag_HOT );
            unset_flag( flag_COLD );
            unset_flag( flag_FROZEN );
        }
    }

    std::string mode;
    if( archive.read( "mode", mode ) ) {
        // only for backward compatibility (nowadays mode is stored in item_vars)
        ccb::domains::items::gun_set_mode( *this,  gun_mode_id( mode ) );
    }

    // Books without any chapters don't need to store a remaining-chapters
    // counter, it will always be 0 and it prevents proper stacking.
    if( ccb::domains::items::get_chapters( *this ) == 0 ) {
        for( auto it = tags_state_.item_vars.begin(); it != tags_state_.item_vars.end(); ) {
            if( it->first.compare( 0, 19, "remaining-chapters-" ) == 0 ) {
                tags_state_.item_vars.erase( it++ );
            } else {
                ++it;
            }
        }
    }

    static const std::set<std::string> removed_item_vars = {
        // Searchlight monster setting vars
        "SL_PREFER_UP", "SL_PREFER_DOWN", "SL_PREFER_RIGHT", "SL_PREFER_LEFT", "SL_SPOT_X", "SL_SPOT_Y", "SL_POWER", "SL_DIR",
        // Remove stored translated gerund in favor of storing the inscription tool type
        "item_label_type", "item_note_type"
    };

    for( const std::string &var : removed_item_vars ) {
        tags_state_.item_vars.erase( var );
    }
    // The legacy erase loops above may have emptied item_vars; keep the flag exact.
    tags_state_.has_item_vars_ = !tags_state_.item_vars.empty();

    runtime_state_.current_phase = static_cast<phase_id>( cur_phase );
    // Liquids that no longer track temperature cannot thaw themselves after loading.
    // Restore their declared phase even if an older save recorded them as frozen.
    if( !ccb::domains::items::has_temperature( *this ) && type->phase == phase_id::LIQUID ) {
        unset_flag( flag_FROZEN );
        runtime_state_.current_phase = type->phase;
    }
    // override phase if frozen, needed for legacy save
    if( has_own_flag( flag_FROZEN ) && runtime_state_.current_phase == phase_id::LIQUID ) {
        runtime_state_.current_phase = phase_id::SOLID;
    }

    // Activate corpses from old saves
    if( is_corpse() && !active ) {
        active = true;
    }

    // Migrate items with timer. #66161
    // Do not remove this migration until all timer items are migrated to countdown_action
    if( active && type->countdown_action && countdown_point == calendar::turn_max ) {
        countdown_point  = calendar::turn + time_duration::from_seconds( charges ) +
                           time_duration::from_seconds( item_counter );
        charges = 0;
        item_counter = 0;
    }

    if( charges != 0 && !type->can_have_charges() ) {
        // Types that are known to have charges, but should not have them.
        // We fix it here, but it's expected from bugged saves and does not require a message.
        bool still_has_charges = false;
        if( ccb::internal::savegame_split::charge_removal_blacklist().count( type->get_id() ) == 0 ) {
            for( int i = 0; i < charges - 1; i++ ) {
                item copy( type );
                if( copy.charges != 0 ) {
                    still_has_charges = true;
                    copy.charges = 0;
                }
                put_in( copy, pocket_type::MIGRATION );
            }
            if( still_has_charges ) {
                debugmsg( "Item %s can't have charges, but still had them after migration.", type->get_id().str() );
            }
        }
        charges = 0;
    }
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

void item::deserialize( const JsonObject &data, item_load_context context )
{
    data.allow_omitted_members();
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
            //migrate SOFTWARE pocket
            auto pockets_e_legacy = []( item_pocket const & pocket ) {
                return pocket.is_type( pocket_type::SOFTWARE );
            };
            auto pockets_new_efile = []( item_pocket const & pocket ) {
                return pocket.is_type( pocket_type::E_FILE_STORAGE );
            };
            std::vector<item_pocket *> pockets = contents.get_pockets( pockets_new_efile );
            item_pocket *new_efile_storage = !pockets.empty() ? pockets.front() : nullptr;

            for( item_pocket *pocket : contents.get_pockets( pockets_e_legacy ) ) {
                for( const item *it : pocket->all_items_top() ) {
                    if( new_efile_storage == nullptr ) {
                        debugmsg( "efile storage pocket needed for item: %s", tname() );
                    } else {
                        std::optional<item> removed_item = pocket->remove_item( *it );
                        if( removed_item ) {
                            new_efile_storage->add( *removed_item );
                        }
                    }
                }
            }
        }
        // contents may not be empty if other migration happened in item::io
    } else if( contents.empty() ) { // empty contents was not serialized, recreate pockets from the type
        contents = item_contents( type->pockets );
    }

    if( context == item_load_context::current_state ) {
        ccb::domains::items::update_inherited_flags( *this );
        ccb::domains::items::update_prefix_suffix_flags( *this );
        return;
    }

    // Restore the separate second tube in saves from the combined-magazine KSG.
    // Do this after reading saved mods so an existing tube is never duplicated.
    if( typeId() == itype_ksg && !ccb::domains::items::gunmod_find( *this,  itype_ksg_aux_shotgun ) ) {
        put_in( item( itype_ksg_aux_shotgun, ccb::domains::items::birthday( *this ) ), pocket_type::MOD );
        item *second_tube = ccb::domains::items::gunmod_find( *this,  itype_ksg_aux_shotgun );
        if( second_tube && ammo_remaining() > 0 &&
            ammo_remaining() > ccb::domains::items::ammo_capacity( *this,  ccb::domains::items::first_ammo( *this ).ammo_type() ) ) {
            // Preserve rounds loaded into the former 14-round combined magazine.
            const int excess = ammo_remaining() - ccb::domains::items::ammo_capacity( *this,  ccb::domains::items::first_ammo( *this ).ammo_type() );
            const int transfer = std::min( excess, ccb::domains::items::remaining_ammo_capacity( *(second_tube) ) );
            item rounds = ccb::domains::items::first_ammo( *this );
            rounds.charges = transfer;
            if( transfer > 0 && second_tube->put_in( rounds, pocket_type::MAGAZINE ).success() ) {
                ccb::domains::items::first_ammo( *this ).charges -= transfer;
            }
        }
    }

    std::set<itype_id> migrated_edevice_itypes = { itype_camera, itype_camera_pro,
                                                   itype_laptop, itype_eink_tablet_pc, itype_smart_phone, itype_memory_card, itype_usb_drive
                                                 };
    if( migrated_edevice_itypes.find( typeId() ) != migrated_edevice_itypes.end() ) {
        //move recipes to E_FILE_STORAGE
        item *recipe_catalog = ccb::domains::items::get_recipe_catalog( *this );
        std::set<recipe_id> recipes = ccb::domains::items::get_saved_recipes( *this );
        if( !recipes.empty() && recipe_catalog == nullptr ) {
            item new_recipe_catalog( itype_efile_recipes );
            ccb::domains::items::set_saved_recipes( new_recipe_catalog,  recipes );
            put_in( new_recipe_catalog, pocket_type::E_FILE_STORAGE );
        }
        //move photos to E_FILE_STORAGE
        std::vector<item::extended_photo_def> extended_photos;
        ccb::domains::items::read_extended_photos( *this,  extended_photos, "CAMERA_EXTENDED_PHOTOS", true );
        ccb::domains::items::read_extended_photos( *this,  extended_photos, "MC_EXTENDED_PHOTOS", true );
        ccb::domains::items::read_extended_photos( *this,  extended_photos, "EIPC_EXTENDED_PHOTOS", true );
        item *photo_gallery = ccb::domains::items::get_photo_gallery( *this );
        if( !extended_photos.empty() && photo_gallery == nullptr ) {
            item new_photo_gallery( itype_efile_photos );
            ccb::domains::items::write_extended_photos( new_photo_gallery,  extended_photos, "CAMERA_EXTENDED_PHOTOS" );
            put_in( new_photo_gallery, pocket_type::E_FILE_STORAGE );
        }
    }
    if( !ccb::domains::items::has_itype_variant( *this,  false ) && ccb::domains::items::can_have_itype_variant( *this ) ) {
        if( ccb::domains::items::possible_itype_variant( *this,  typeId().str() ) ) {
            ccb::domains::items::set_itype_variant( *this,  typeId().str() );
        } else {
            ccb::domains::items::select_itype_variant( *this );
        }
    }
    ccb::domains::items::update_inherited_flags( *this );
}

item item::from_current_state( const JsonObject &data )
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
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
    std::ostringstream encoded;
    {
        JsonOut out( encoded );
        state.store_current_state( out );
    }
    const JsonObject data = json_loader::from_string( encoded.str() ).get_object();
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

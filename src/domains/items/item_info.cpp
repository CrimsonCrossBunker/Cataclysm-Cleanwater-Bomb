#include "item.h" // IWYU pragma: associated
#include "domains/systems/cata_utility.h"
#include "domains/items/item_sub_internal.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/output_text.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/mod_manager.h"
#include "domains/dialogue/talker.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"

#include "domains/systems/options.h"
#include "domains/game/init.h"
using namespace ccb::internal::item_sub_split;

static const item_category_id item_category_container( "container" );
static const itype_id itype_disassembly( "disassembly" );

void ccb::domains::items::basic_info( const item &item_self,  std::vector<iteminfo> &info,
                                      const iteminfo_query *parts, int batch,
                                      bool /* debug */, const ccb::sim::WorldRuntime *world )
{
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "SHOW_OVERMAP_MOD_SOURCE" ) &&
        parts->test( iteminfo_parts::BASE_MOD_SRC ) ) {
        const mod_manager *const mman =
            ( world != nullptr && world->worlds() != nullptr ) ? &world->worlds()->get_mod_manager() : nullptr;
        info.emplace_back( "BASE", get_origin( item_self.type->src, mman ) );
        insert_separation_line( info );
    }

    const std::string space = "  ";
    if( parts->test( iteminfo_parts::BASE_MATERIAL ) ) {
        const std::vector<const material_type *> mat_types = ccb::domains::items::made_of_types( item_self );
        if( !mat_types.empty() ) {
            const std::string material_list = enumerate_as_string( mat_types,
            []( const material_type * material ) {
                return string_format( "<stat>%s</stat>", material->name() );
            }, enumeration_conjunction::none );
            info.emplace_back( "BASE", string_format( _( "Material: %s" ), material_list ) );
        }
    }
    if( parts->test( iteminfo_parts::BASE_VOLUME ) ) {
        info.push_back( vol_to_info( "BASE", _( "Volume: " ), item_self.volume() * batch, 3 ) );
    }
    if( parts->test( iteminfo_parts::BASE_WEIGHT ) ) {
        info.push_back( weight_to_info( "BASE", space + _( "Weight: " ), item_self.weight() * batch ) );
        info.back().bNewLine = true;
    }
    if( parts->test( iteminfo_parts::BASE_LENGTH ) && item_self.length() > 0_mm ) {
        info.emplace_back( "BASE", _( "Length: " ),
                           string_format( "<num> %s", length_units( item_self.length() ) ),
                           iteminfo::lower_is_better,
                           convert_length( item_self.length() ), item_self.length().value() );
    }
    if( parts->test( iteminfo_parts::BASE_EMEMORY ) && ccb::domains::items::ememory_size( item_self ) > 0_KB ) {
        info.emplace_back( "BASE", string_format( "%s %s", _( "Memory:" ),
                units::display( ccb::domains::items::ememory_size( item_self ) ) ) );
    }
    if( parts->test( iteminfo_parts::BASE_OWNER ) && !item_self.runtime_state().owner.is_null() ) {
        info.emplace_back( "BASE", string_format( _( "Owner: %s" ),
                ccb::domains::items::get_owner_name( item_self, world ) ) );
    }
    if( parts->test( iteminfo_parts::BASE_CATEGORY ) ) {
        info.emplace_back( "BASE", _( "Category: " ),
                           "<header>" + ccb::domains::items::get_category_shallow( item_self ).name_header() + "</header>" );
    }

    if( parts->test( iteminfo_parts::DESCRIPTION ) ) {
        insert_separation_line( info );
        global_variables::impl_t::const_iterator const idescription =
            item_self.tags_state().item_vars.find( "description" );
        const std::optional<translation> snippet = SNIPPET.get_snippet_by_id( item_self.snip_id );
        if( snippet.has_value() ) {
            // Just use the dynamic description
            info.emplace_back( "DESCRIPTION", snippet.value().translated() );

            // only ever do the effect for a snippet the first time you see it
            if( world != nullptr && world->primary_avatar() != nullptr ) {
                Character &player_character = world->u();
                if( !ccb::domains::character::has_seen_snippet( player_character, item_self.snip_id ) ) {
                    // Lua-first snippets dispatch their named policy directly and
                    // never store an EOC.  Legacy snippets retain their old path.
                    const bool lua_first_snippet =
                        ccb::sim::scripting::domain_script_port( world ).invoke_snippet_examine_handler(
                            item_self.snip_id.str(), item_self.typeId().str(), player_character );
                    if( !lua_first_snippet ) {
                        const std::optional<talk_effect_t> examine_effect =
                            SNIPPET.get_EOC_by_id( item_self.snip_id );
                        if( examine_effect.has_value() ) {
                            dialogue d( talker::create( player_character ), nullptr );
                            examine_effect.value().apply( d );
                        }
                    }

                    //note that you have seen the snippet
                    ccb::domains::character::add_snippet( player_character, item_self.snip_id );
                }
            }
        } else if( idescription != item_self.tags_state().item_vars.end() ) {
            info.emplace_back( "DESCRIPTION", idescription->second.str() );
        } else if( ccb::domains::items::has_itype_variant( item_self ) ) {
            info.emplace_back( "DESCRIPTION", ccb::domains::items::variant_description( item_self ) );
        } else {
            if( item_self.has_flag( flag_MAGIC_FOCUS ) ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "This item is a <info>magical focus</info>.  "
                                      "You can cast spells with it in your hand." ) );
            }
            if( item_self.is_craft() ) {
                const std::string desc = ( item_self.typeId() == itype_disassembly ) ?
                                         _( "This is an in progress disassembly of %s.  "
                   "It is %d percent complete." ) : _( "This is an in progress %s.  "
                   "It is %d percent complete." );
                const int percent_progress = item_self.item_counter / 100000;
                info.emplace_back( "DESCRIPTION", string_format( desc,
                        item_self.runtime_state().craft_data_->making->result_name(),
                        percent_progress ) );
            } else {
                info.emplace_back( "DESCRIPTION", item_self.type->description.translated() );
            }
        }
        insert_separation_line( info );
    }

    insert_separation_line( info );

    if( parts->test( iteminfo_parts::BASE_REQUIREMENTS ) ) {
        // Display any minimal stat or skill requirements for the item
        std::vector<std::string> req;
        const int req_str = ccb::domains::items::get_min_str( item_self, world );
        if( req_str > 0 ) {
            int min_str = 0;
            for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
                min_str += mod->type->gunmod->min_str_required_mod_if_prone;
            }
            if( min_str != 0 && world != nullptr && world->primary_avatar() != nullptr &&
                !world->player().is_prone() ) {
                req.push_back( string_format( "%s %d (%d %s)", _( "strength" ), req_str,
                                              req_str + min_str, _( "if prone" ) ) );
            } else {
                req.push_back( string_format( "%s %d", _( "strength" ), req_str ) );
            }
        }
        if( item_self.type->min_dex > 0 ) {
            req.push_back( string_format( "%s %d", _( "dexterity" ), item_self.type->min_dex ) );
        }
        if( item_self.type->min_int > 0 ) {
            req.push_back( string_format( "%s %d", _( "intelligence" ), item_self.type->min_int ) );
        }
        if( item_self.type->min_per > 0 ) {
            req.push_back( string_format( "%s %d", _( "perception" ), item_self.type->min_per ) );
        }
        for( const std::pair<skill_id, int> &sk : sorted_lex( item_self.type->min_skills ) ) {
            req.push_back( string_format( "%s %d", sk.first->name(), sk.second ) );
        }
        if( !req.empty() ) {
            info.emplace_back( "BASE", _( "<bold>Minimum requirements</bold>:" ) );
            info.emplace_back( "BASE", enumerate_as_string( req ) );
            insert_separation_line( info );
        }
    }

    if( item_self.has_var( "contained_name" ) && parts->test( iteminfo_parts::BASE_CONTENTS ) ) {
        info.emplace_back( "BASE", string_format( _( "Contains: %s" ),
                item_self.get_var( "contained_name" ) ) );
    }
}

void ccb::domains::items::debug_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /* batch */,
                       bool debug, const ccb::sim::WorldRuntime *world )
{
    if( debug && parts->test( iteminfo_parts::BASE_DEBUG ) ) {
        if( world != nullptr ) {
            const time_point now = calendar::now( *world );
            info.emplace_back( "BASE", string_format( "itype_id: %s",
                    item_self.typeId().str() ) );
            if( !item_self.runtime_state().old_owner.is_null() ) {
                info.emplace_back( "BASE", string_format( _( "Old owner: %s" ),
                        ccb::domains::items::get_old_owner_name( item_self, world ) ) );
            }
            info.emplace_back( "BASE", _( "age (hours): " ), "", iteminfo::lower_is_better,
                               to_hours<int>( ccb::domains::items::age( item_self, now ) ) );
            info.emplace_back( "BASE", _( "charges: " ), "", iteminfo::lower_is_better,
                               item_self.charges );
            info.emplace_back( "BASE", _( "damage: " ), "", iteminfo::lower_is_better,
                               item_self.runtime_state().damage_ );
            info.emplace_back( "BASE", _( "degradation: " ), "", iteminfo::lower_is_better,
                               item_self.runtime_state().degradation_ );
            info.emplace_back( "BASE", _( "active: " ), "", iteminfo::lower_is_better,
                               item_self.active );
            info.emplace_back( "BASE", _( "burn: " ), "", iteminfo::lower_is_better,
                               item_self.burnt );
            info.emplace_back( "BASE", _( "counter: " ), "", iteminfo::lower_is_better,
                               item_self.item_counter );
            if( item_self.countdown_point != calendar::turn_max ) {
                info.emplace_back( "BASE", _( "countdown: " ), "", iteminfo::lower_is_better,
                                   to_seconds<int>( item_self.countdown_point - now ) );
            }

            const std::string tags_listed = enumerate_as_string( item_self.tags_state().item_tags,
            []( const flag_id & f ) {
                return f.str();
            }, enumeration_conjunction::none );
            info.emplace_back( "BASE", string_format( _( "tags: %s" ), tags_listed ) );

            const std::string flags_listed = enumerate_as_string( item_self.type->get_flags(),
            []( const flag_id & f ) {
                return f.str();
            }, enumeration_conjunction::none );

            info.emplace_back( "BASE", string_format( _( "flags: %s" ), flags_listed ) );
            for( auto const &imap : item_self.tags_state().item_vars ) {
                info.emplace_back( "BASE",
                                   string_format( _( "item var: %s, %s" ), imap.first,
                                                  imap.second.to_string() ) );
            }

            info.emplace_back( "BASE", _( "wetness: " ),
                               "", iteminfo::lower_is_better,
                               item_self.wetness );

            const std::string space = "  ";
            if( ccb::domains::items::goes_bad( item_self ) ) {
                info.emplace_back( "BASE", _( "age (turns): " ),
                                   "", iteminfo::lower_is_better,
                                   to_turns<int>( ccb::domains::items::age( item_self, now ) ) );
                info.emplace_back( "BASE", _( "rot (turns): " ),
                                   "", iteminfo::lower_is_better,
                                   to_turns<int>( item_self.runtime_state().rot ) );
                info.emplace_back( "BASE", space + _( "max rot (turns): " ),
                                   "", iteminfo::lower_is_better,
                                   to_turns<int>( ccb::domains::items::get_shelf_life( item_self ) ) );
            }
            if( ccb::domains::items::has_temperature( item_self ) ) {
                info.emplace_back( "BASE", _( "last temp: " ),
                                   "", iteminfo::lower_is_better,
                                   to_turn<int>( item_self.runtime_state().last_temp_check ) );
                info.emplace_back( "BASE", _( "Temp: " ), "", iteminfo::lower_is_better | iteminfo::is_decimal,
                                   units::to_kelvin( item_self.temperature ) );
                info.emplace_back( "BASE", _( "Spec ener: " ), "",
                                   iteminfo::lower_is_better | iteminfo::is_decimal,
                                   units::to_joule_per_gram( item_self.specific_energy ) );
                info.emplace_back( "BASE", _( "Spec heat lq: " ), "",
                                   iteminfo::lower_is_better | iteminfo::is_decimal,
                                   ccb::domains::items::get_specific_heat_liquid( item_self ) );
                info.emplace_back( "BASE", _( "Spec heat sld: " ), "",
                                   iteminfo::lower_is_better | iteminfo::is_decimal,
                                   ccb::domains::items::get_specific_heat_solid( item_self ) );
                info.emplace_back( "BASE", _( "latent heat: " ), "",
                                   iteminfo::lower_is_better,
                                   ccb::domains::items::get_latent_heat( item_self ) );
                info.emplace_back( "BASE", _( "Freeze point: " ), "",
                                   iteminfo::lower_is_better | iteminfo::is_decimal,
                                   units::to_kelvin( ccb::domains::items::get_freeze_point( item_self ) ) );
            }

            std::string faults;
            for( const std::pair<fault_id, int> &fault : item_self.type->faults ) {
                const int weight_percent = static_cast<float>( fault.second ) / item_self.type->faults.get_weight() * 100;
                faults += colorize( fault.first.str() + string_format( " (%d, %d%%)\n", fault.second,
                    weight_percent ), ccb::domains::items::has_fault( item_self,  fault.first ) ? c_yellow : c_white );
            }
            info.emplace_back( "BASE", string_format( _( "faults: %s" ), faults ) );

            units::mass sum_of_components_weight;
            for( const item_comp &c : ccb::domains::items::get_uncraft_components( item_self ) ) {
                sum_of_components_weight += c.type->weight * c.count;
            }
            info.emplace_back( "BASE", string_format( _( "weight of uncraft components: %d grams" ),
                    static_cast<int>( std::round( to_gram( sum_of_components_weight ) ) ) ) );
        }
    }
}


void ccb::domains::items::ascii_art_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query * /* parts */,
                           int  /* batch */,
                           bool /* debug */ )
{
    if( item_self.is_null() ) {
        return;
    }

    ascii_art_id art = item_self.type->picture_id;
    if( ccb::domains::items::has_itype_variant( item_self ) && ccb::domains::items::itype_variant( item_self ).art.is_valid() ) {
        art = ccb::domains::items::itype_variant( item_self ).art;
    }
    if( art.is_valid() ) {
        insert_separation_line( info );
        for( const std::string &line : art->picture ) {
            info.emplace_back( "DESCRIPTION", rtrim( line ), iteminfo::is_art );
        }
    }
}

std::vector<iteminfo> ccb::domains::items::get_info( const item &item_self,  bool showtext,
        const ccb::sim::WorldRuntime *world )
{
    return ccb::domains::items::get_info( item_self, showtext, 1, world );
}

std::vector<iteminfo> ccb::domains::items::get_info( const item &item_self,  bool showtext, int batch,
        const ccb::sim::WorldRuntime *world )
{
    return ccb::domains::items::get_info( item_self,
                                          showtext ? &iteminfo_query::all : &iteminfo_query::notext,
                                          batch, world );
}

std::vector<iteminfo> ccb::domains::items::get_info( const item &item_self,  const iteminfo_query *parts, int batch,
        const ccb::sim::WorldRuntime *world )
{
    std::vector<iteminfo> info = {};
    const bool debug = world != nullptr && debug_mode;

    if( parts == nullptr ) {
        parts = &iteminfo_query::all;
    }

    if( !item_self.is_null() ) {
        ccb::domains::items::basic_info( item_self,  info, parts, batch, debug, world );
        ccb::domains::items::debug_info( item_self,  info, parts, batch, debug, world );
    }

    // Different items might want to present the info blocks in different order, depending on what
    // they consider more relevant.
    std::vector<std::string> all_info_blocks = {"big_block_of_stuff", "contents", "melee_combat_info", "footer"};
    std::vector<std::string> prio_info_blocks = { };
    item_category_id my_cat_id = ccb::domains::items::get_category_shallow( item_self ).id;
    if( ccb::domains::items::is_maybe_melee_weapon( item_self ) ) {
        prio_info_blocks.emplace_back( "melee_combat_info" );
    } else if( my_cat_id == item_category_container ) {
        prio_info_blocks.emplace_back( "contents" );
    }
    std::vector<std::string> info_block_ordered = prio_info_blocks;
    for( const std::string &blockname : all_info_blocks ) {
        if( std::find( info_block_ordered.begin(), info_block_ordered.end(),
                       blockname ) == info_block_ordered.end() ) {
            info_block_ordered.push_back( blockname );
        }
    }

    const Character *const viewer = ( world != nullptr && world->primary_avatar() != nullptr )
                                    ? &world->player() : nullptr;

    for( const auto &blockname : info_block_ordered ) {
        if( blockname == "melee_combat_info" ) {

            ccb::domains::items::melee_combat_info( item_self,  info, parts, batch, debug, world );

        } else if( blockname == "big_block_of_stuff" ) {

            if( item_self.is_medication() ) {
                ccb::domains::items::med_info( item_self,  (&item_self), info, parts, batch, debug, world );
            }

            if( item_self.is_food() ) {
                ccb::domains::items::food_info( item_self,  (&item_self), info, parts, batch, debug, world );
            }

            ccb::domains::items::magazine_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::ammo_info( item_self,  info, parts, batch, debug );

            const item *gun = nullptr;
            if( item_self.is_gun() ) {
                gun = (&item_self);
                const gun_mode aux = ccb::domains::items::gun_current_mode( item_self );
                // if we have an active auxiliary gunmod display stats for this instead
                if( aux && aux->is_gunmod() && aux->is_gun() &&
                    parts->test( iteminfo_parts::DESCRIPTION_AUX_GUNMOD_HEADER ) ) {
                    gun = &*aux;
                    info.emplace_back( "DESCRIPTION",
                                       string_format( _( "Stats of the active <info>gunmod (%s)</info> "
                                                         "are shown." ), gun->tname() ) );
                }
            }
            if( gun != nullptr ) {
                ccb::domains::items::gun_info( item_self,  gun, info, parts, batch, debug, world );
            }

            ccb::domains::items::gunmod_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::armor_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::animal_armor_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::book_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::battery_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::tool_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::actions_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::throwing_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::component_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::qualities_info( item_self,  info, parts, batch, debug, world );

            // Uses for item (bandaging quality, holster capacity, grenade activation)
            if( parts->test( iteminfo_parts::DESCRIPTION_USE_METHODS ) ) {
                for( const std::pair<const std::string, use_function> &method : item_self.type->use_methods ) {
                    insert_separation_line( info );
                    method.second.dump_info( item_self, info, viewer );
                }
            }

            ccb::domains::items::repair_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::enchantment_info( item_self,  info, parts, batch, debug );
            ccb::domains::items::disassembly_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::properties_info( item_self,  info, parts, batch, debug, world );
            ccb::domains::items::bionic_info( item_self,  info, parts, batch, debug, world );

        } else if( blockname == "contents" ) {

            const use_function *action = item_self.type->get_use( "attach_molle" );
            if( action ) {
                if( const std::optional<int> capacity = action->get_actor_ptr()->molle_pocket_capacity() ) {
                    const int size = *capacity;
                    const int vacancies = size - item_self.get_contents().get_additional_space_used();
                    insert_separation_line( info );
                    info.emplace_back( "CONTAINER",
                                       _( "* <bold><info>MOLLE-compatible</info> pouches can be attached to this item</bold>." ) );
                    info.emplace_back( "CONTAINER", _( "Total space: " ), _( "<num>.  " ), iteminfo::no_newline, size );
                    info.emplace_back( "CONTAINER", _( "Spare space: " ), _( "<num>." ), iteminfo::no_flags,
                                       vacancies );
                }
            }
            item_self.get_contents().info( info, parts, viewer );
            ccb::domains::items::contents_info( item_self,  info, parts, batch, debug, world );

        } else if( blockname == "footer" ) {

            ccb::domains::items::final_info( item_self,  info, parts, batch, debug, world );

            if( parts->test( iteminfo_parts::DESCRIPTION_ASCII_ART ) &&
                options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                                   "ENABLE_ASCII_ART" ) ) {
                ccb::domains::items::ascii_art_info( item_self,  info, parts, batch, debug );
            }
        } else {

            debugmsg( "Trying to show info block named %s which is not valid.", blockname );

        }
    }

    if( !info.empty() && info.back().sName == "--" ) {
        info.pop_back();
    }
    return info;
}

std::string ccb::domains::items::info( const item &item_self,  bool showtext,
                                       const ccb::sim::WorldRuntime *world )
{
    std::vector<iteminfo> dummy;
    return ccb::domains::items::info( item_self, showtext, dummy, world );
}

std::string ccb::domains::items::info( const item &item_self,  bool showtext, std::vector<iteminfo> &iteminfo,
                                       const ccb::sim::WorldRuntime *world )
{
    return ccb::domains::items::info( item_self, showtext, iteminfo, 1, world );
}

std::string ccb::domains::items::info( const item &item_self,  bool showtext, std::vector<iteminfo> &iteminfo,
                                       int batch, const ccb::sim::WorldRuntime *world )
{
    return ccb::domains::items::info( item_self, iteminfo,
                                      showtext ? &iteminfo_query::all : &iteminfo_query::notext,
                                      batch, world );
}

std::string ccb::domains::items::info( const item &item_self,  std::vector<iteminfo> &info,
                                       const iteminfo_query *parts, int batch,
                                       const ccb::sim::WorldRuntime *world )
{
    info = ccb::domains::items::get_info( item_self, parts, batch, world );
    return format_item_info( info, {} );
}

iteminfo::iteminfo( const std::string &Type, const std::string &Name, const std::string &Fmt,
                    flags Flags, double Value, double UnitVal )
{
    sType = Type;
    sName = replace_colors( Name );
    sFmt = replace_colors( Fmt );
    is_int = !( Flags & is_decimal || Flags & is_three_decimal );
    three_decimal = ( Flags & is_three_decimal );
    dValue = Value;
    dUnitAdjustedVal = UnitVal < std::numeric_limits<float>::epsilon() &&
                       UnitVal > -std::numeric_limits<float>::epsilon() ? Value : UnitVal;
    bShowPlus = static_cast<bool>( Flags & show_plus );
    std::stringstream convert;
    if( bShowPlus ) {
        convert << std::showpos;
    }
    if( is_int ) {
        convert << std::setprecision( 0 );
    } else if( three_decimal ) {
        convert << std::setprecision( 3 );
    } else {
        convert << std::setprecision( 2 );
    }
    convert << std::fixed << Value;
    sValue = convert.str();
    bNewLine = !( Flags & no_newline );
    bLowerIsBetter = static_cast<bool>( Flags & lower_is_better );
    bDrawName = !( Flags & no_name );
    bIsArt = Flags & is_art;
    this->isTable = Flags & is_table;
}

iteminfo::iteminfo( const std::string &Type, const std::string &Name, flags Flags )
    : iteminfo( Type, Name, "", Flags )
{
}

iteminfo::iteminfo( const std::string &Type, const std::string &Name, double Value,
                    double UnitVal )
    : iteminfo( Type, Name, "", no_flags, Value, UnitVal )
{
}

iteminfo vol_to_info( const std::string &type, const std::string &left,
                      const units::volume &vol, int decimal_places, bool lower_is_better )
{
    iteminfo::flags f = iteminfo::no_newline;
    if( lower_is_better ) {
        f |= iteminfo::lower_is_better;
    }
    int converted_volume_scale = 0;
    const double converted_volume =
        round_up( convert_volume( vol.value(), &converted_volume_scale ), decimal_places );
    if( converted_volume_scale != 0 ) {
        f |= iteminfo::is_decimal;
    }
    return iteminfo( type, left, string_format( "<num> %s", volume_units_abbr() ), f,
                     converted_volume );
}

iteminfo weight_to_info( const std::string &type, const std::string &left,
                         const units::mass &weight, int /* decimal_places */, bool lower_is_better )
{
    iteminfo::flags f = iteminfo::no_newline;
    if( lower_is_better ) {
        f |= iteminfo::lower_is_better;
    }
    const double converted_weight = convert_weight( weight );
    f |= iteminfo::is_decimal;
    return iteminfo( type, left, string_format( "<num> %s", weight_units() ), f,
                     converted_weight );
}

static std::string format_table( std::string_view s )
{
    std::string table;

    std::vector<std::string> rows = string_split( s, '\n' );

    if( rows.empty() ) {
        return table;
    }

    std::vector<std::string> header = string_split( rows[0], ';' );
    table += header[0] + ":";
    for( size_t col = 1; col < header.size(); col++ ) {
        table += ( col == 1 ? " " : ", " ) + header[col];
    }
    if( rows.size() > 1 ) {
        table += '\n';
    }

    for( size_t row = 1; row < rows.size(); row++ ) {
        if( rows[row].empty() ) {
            continue;
        }
        std::vector<std::string> cols = string_split( rows[row], ';' );
        table += "  " + cols[0] + ":";
        for( size_t i = 1; i < cols.size(); i++ ) {
            table += ( i == 1 ? " " : ", " ) + cols[i];
        }
        if( row + 1 < rows.size() && !rows[row + 1].empty() ) {
            table += '\n';
        }
    }

    return table;
}

std::string format_item_info( const std::vector<iteminfo> &vItemDisplay,
                              const std::vector<iteminfo> &vItemCompare )
{
    std::string buffer;
    bool bIsNewLine = true;

    for( const iteminfo &i : vItemDisplay ) {
        if( i.isTable ) {
            buffer += format_table( i.sName );
        } else if( i.sType == "DESCRIPTION" ) {
            // Always start a new line for sType == "DESCRIPTION"
            if( !bIsNewLine ) {
                buffer += "\n";
            }
            if( i.bDrawName ) {
                buffer += i.sName;
            }
        } else {
            if( i.bDrawName ) {
                buffer += i.sName;
            }

            std::string sFmt = i.sFmt;
            std::string sPost;

            //A bit tricky, find %d and split the string
            size_t pos = sFmt.find( "<num>" );
            if( pos != std::string::npos ) {
                buffer += sFmt.substr( 0, pos );
                sPost = sFmt.substr( pos + 5 );
            } else {
                buffer += sFmt;
            }

            if( i.sValue != "-999" ) {
                nc_color thisColor = c_yellow;
                for( const iteminfo &k : vItemCompare ) {
                    if( k.sValue != "-999" ) {
                        if( i.sName == k.sName && i.sType == k.sType ) {
                            double iVal = i.dValue;
                            double kVal = k.dValue;
                            if( i.sFmt != k.sFmt ) {
                                // Different units, compare unit adjusted vals
                                iVal = i.dUnitAdjustedVal;
                                kVal = k.dUnitAdjustedVal;
                            }
                            if( iVal > kVal - .01 &&
                                iVal < kVal + .01 ) {
                                thisColor = c_light_gray;
                            } else if( iVal > kVal ) {
                                if( i.bLowerIsBetter ) {
                                    thisColor = c_light_red;
                                } else {
                                    thisColor = c_light_green;
                                }
                            } else if( iVal < kVal ) {
                                if( i.bLowerIsBetter ) {
                                    thisColor = c_light_green;
                                } else {
                                    thisColor = c_light_red;
                                }
                            }
                            break;
                        }
                    }
                }
                buffer += colorize( i.sValue, thisColor );
            }
            buffer += sPost;
        }

        // Set bIsNewLine in case the next line should always start in a new line
        if( ( bIsNewLine = i.bNewLine ) ) {
            buffer += "\n";
        }
    }

    return buffer;
}

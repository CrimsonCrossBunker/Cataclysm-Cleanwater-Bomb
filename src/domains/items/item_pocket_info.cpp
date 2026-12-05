#include "item_sub_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_display_ops.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::item_sub_split;

namespace
{

void pocket_capacity_and_dimensions_info( const item_pocket &pocket, const pocket_data &data,
        std::vector<iteminfo> &info, int pocket_number, const std::string &cont_type_str,
        const std::string &base_type_str )
{
    if( pocket.is_ablative() ) {
        info.emplace_back( "DESCRIPTION", _( "Holds a <info>single armored plate</info>." ) );
    } else if( data.ammo_restriction.empty() ) {
        info.push_back( vol_to_info( cont_type_str, _( "Volume: " ),
                                     pocket.volume_capacity(), 2, false ) );
        info.push_back( weight_to_info( cont_type_str, _( "  Weight: " ),
                                        pocket.weight_capacity(), 2, false ) );
        info.back().bNewLine = true;
    } else {
        std::vector<std::pair<std::string, int>> fmts;
        for( const ammotype &at : pocket.ammo_types() ) {
            const int capacity = pocket.ammo_capacity( at );
            fmts.emplace_back( string_format( n_gettext( "<num> round of %s",
                                              "<num> rounds of %s", capacity ), at->name() ), capacity );
        }
        std::sort( fmts.begin(), fmts.end(), localized_compare );
        for( const std::pair<std::string, int> &fmt : fmts ) {
            // NOLINTNEXTLINE(cata-translate-string-literal)
            info.emplace_back( string_format( "{%d}MAGAZINE", pocket_number ), _( "Holds: " ), fmt.first,
                               iteminfo::no_flags, fmt.second );
        }
    }

    if( data.max_item_length != 0_mm && !pocket.is_ablative() ) {
        info.back().bNewLine = true;
        if( data.min_item_length == 0_mm ) {
            info.emplace_back( base_type_str, _( "Item length: " ),
                               string_format( "<num> %s", length_units( data.max_item_length ) ),
                               iteminfo::no_newline, 0 );
        } else {
            info.emplace_back( base_type_str, _( "Item length: " ),
                               string_format( "<num> %s", length_units( data.min_item_length ) ),
                               iteminfo::no_newline,
                               convert_length( data.min_item_length ), data.min_item_length.value() );
        }
        info.emplace_back( base_type_str, _( " to " ),
                           string_format( "<num> %s", length_units( data.max_item_length ) ),
                           iteminfo::no_flags,
                           convert_length( data.max_item_length ), data.max_item_length.value() );
    } else if( data.min_item_length > 0_mm && !pocket.is_ablative() ) {
        info.back().bNewLine = true;
        info.emplace_back( base_type_str, _( "Minimum item length: " ),
                           string_format( "<num> %s", length_units( data.min_item_length ) ),
                           iteminfo::no_flags,
                           convert_length( data.min_item_length ), data.min_item_length.value() );
    }

    if( data.min_item_volume > 0_ml ) {
        std::string fmt = string_format( "<num> %s", volume_units_abbr() );
        info.emplace_back( base_type_str, _( "Minimum item volume: " ), fmt,
                           iteminfo::lower_is_better | iteminfo::is_three_decimal,
                           convert_volume( data.min_item_volume.value(), nullptr ), data.min_item_volume.value() );
    }
    if( data.max_item_volume ) {
        std::string fmt = string_format( "<num> %s", volume_units_abbr() );
        info.emplace_back( base_type_str, _( "Maximum item volume: " ), fmt,
                           iteminfo::is_three_decimal, convert_volume( data.max_item_volume.value().value(), nullptr ),
                           data.max_item_volume.value().value() );
    }
    info.emplace_back( base_type_str, _( "Base moves to remove item: " ),
                       "<num>", iteminfo::lower_is_better, data.moves );
}

void pocket_traits_and_multipliers_info( const item_pocket &pocket, const pocket_data &data,
        std::vector<iteminfo> &info )
{
    if( !data.material_restriction.empty() ) {
        std::string materials;
        bool first = true;
        for( material_id mat : data.material_restriction ) {
            if( first ) {
                materials += mat.obj().name();
                first = false;
            } else {
                materials += ", " + mat.obj().name();
            }
        }
        info.emplace_back( "DESCRIPTION", string_format( _( "Allowed materials: %s" ), materials ) );
    }
    if( data.rigid ) {
        info.emplace_back( "DESCRIPTION", _( "This pocket is <info>rigid</info>." ) );
    }
    if( data.holster ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This is a <info>holster</info>, it only holds <info>one item at a time</info>." ) );
    }
    if( data.extra_encumbrance > 0 ) {
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "Causes %d <bad>additional encumbrance</bad> while in use." ),
                                          data.extra_encumbrance ) );
    }
    if( data.ripoff > 0 ) {
        info.emplace_back( "DESCRIPTION", _( "Items may <bad>fall out</bad> if grabbed." ) );
    }
    if( data.activity_noise.chance > 0 ) {
        info.emplace_back( "DESCRIPTION", _( "Items will <bad>make noise</bad> when you move." ) );
    }
    if( data.watertight ) {
        info.emplace_back( "DESCRIPTION", _( "This pocket can <info>contain a liquid</info>." ) );
    }
    if( data.airtight ) {
        info.emplace_back( "DESCRIPTION", _( "This pocket can <info>contain a gas</info>." ) );
    }
    if( pocket.will_spill() ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This pocket will <bad>spill</bad> if placed into another item or worn." ) );
    }
    if( data.fire_protection ) {
        info.emplace_back( "DESCRIPTION",
                           _( "This pocket <info>protects its contents from fire</info>." ) );
    }
    if( pocket.spoil_multiplier() != 1.0f ) {
        if( pocket.spoil_multiplier() != 0.0f ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "Contained items spoil at <neutral>%.0f%%</neutral> their original rate." ),
                                              pocket.spoil_multiplier() * 100 ) );
        } else {
            info.emplace_back( "DESCRIPTION", _( "Contained items <info>won't spoil</info>." ) );
        }
    }
    if( data.weight_multiplier != 1.0f ) {
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "Items in this pocket weigh <neutral>%.0f%%</neutral> their original weight." ),
                                          data.weight_multiplier * 100 ) );
    }
    if( data.volume_multiplier != 1.0f ) {
        info.emplace_back( "DESCRIPTION",
                           string_format(
                               _( "This pocket expands at <neutral>%.0f%%</neutral> of the rate of volume of items inside." ),
                               data.volume_multiplier * 100 ) );
    }
}

void pocket_restrictions_info( const pocket_data &data, const std::set<sub_bodypart_id> &no_rigid,
                               std::vector<iteminfo> &info, const Character *viewer )
{
    if( !data.get_flag_restrictions().empty() ) {
        info.emplace_back( "DESCRIPTION", _( "<bold>Restrictions</bold>:" ) );
        bool first = true;
        for( const flag_id &e : data.get_flag_restrictions() ) {
            const json_flag &f = *e;
            if( !f.restriction().empty() ) {
                if( first ) {
                    info.emplace_back( "DESCRIPTION", string_format( "* %s", f.restriction() ) );
                    first = false;
                } else {
                    info.emplace_back( "DESCRIPTION", string_format( _( "* <bold>or</bold> %s" ), f.restriction() ) );
                }
            }
        }
    }
    if( !no_rigid.empty() && viewer != nullptr ) {
        std::vector<sub_bodypart_id> no_rigid_vec( no_rigid.begin(), no_rigid.end() );
        body_part_set viewer_parts;
        viewer_parts.fill( viewer->get_all_body_parts() );
        erase_if( no_rigid_vec, [&viewer_parts]( const sub_bodypart_id & sbp ) {
            return !viewer_parts.test( sbp->parent );
        } );
        if( !no_rigid_vec.empty() ) {
            std::set<translation, localized_comparator> to_print = body_part_type::consolidate(
                    no_rigid_vec );
            std::string bps = enumerate_as_string( to_print.begin(),
            to_print.end(), []( const translation & t ) {
                return t.translated();
            } );
            info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Can't put hard armor on: %s</bold>." ),
                               bps ) );
        }
    }
}

} // namespace

void item_pocket::general_info( std::vector<iteminfo> &info, int pocket_number,
                                bool disp_pocket_number ) const
{
    const Character *const viewer = ( g != nullptr && g->runtime().primary_avatar() != nullptr )
                                    ? &g->runtime().player() : nullptr; // STEP3-LEGACY-WRAPPER (LF-ONLY)
    general_info( info, pocket_number, disp_pocket_number, viewer );
}

void item_pocket::general_info( std::vector<iteminfo> &info, int pocket_number,
                                bool disp_pocket_number, const Character *viewer ) const
{
    if( disp_pocket_number ) {
        const std::string pocket_num = string_format( _( "Pocket %d:" ), pocket_number );
        info.emplace_back( "DESCRIPTION", pocket_num );
    }

    if( !get_description().empty() ) {
        info.emplace_back( "DESCRIPTION", string_format( "<info>%s</info>",
                           get_description().translated() ) );
    } else if( name_as_description ) {
        // fallback to the original items name as a description
        info.emplace_back( "DESCRIPTION", string_format( "<info>%s</info>",
                           get_name().translated() ) );
    }

    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string cont_type_str = string_format( "{%d}CONTAINER", pocket_number );
    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string base_type_str = string_format( "{%d}BASE", pocket_number );

    pocket_capacity_and_dimensions_info( *this, *data, info, pocket_number, cont_type_str,
                                         base_type_str );
    pocket_traits_and_multipliers_info( *this, *data, info );
    pocket_restrictions_info( *data, no_rigid, info, viewer );
}

void item_pocket::contents_info( std::vector<iteminfo> &info, int pocket_number,
                                 bool disp_pocket_number ) const
{
    const Character *const viewer = ( g != nullptr && g->runtime().primary_avatar() != nullptr )
                                    ? &g->runtime().player() : nullptr; // STEP3-LEGACY-WRAPPER (LF-ONLY)
    contents_info( info, pocket_number, disp_pocket_number, viewer );
}

void item_pocket::contents_info( std::vector<iteminfo> &info, int pocket_number,
                                 bool disp_pocket_number, const Character *viewer ) const
{
    if( is_forbidden() ) {
        return;
    }
    const std::string space = "  ";

    insert_separation_line( info );
    if( disp_pocket_number ) {
        if( sealable() ) {
            info.emplace_back( "DESCRIPTION", string_format( _( "<bold>%s pocket %d</bold>" ),
                    translated_sealed_prefix(),
                    pocket_number ) );
        } else if( is_ablative() && !contents.empty() ) {
            info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Pocket %d</bold>: %s" ),
                    pocket_number, contents.front().display_name() ) );
        } else {
            info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Pocket %d</bold>" ),
                    pocket_number ) );
        }
    }
    if( contents.empty() ) {
        info.emplace_back( "DESCRIPTION", _( "This pocket is empty." ) );
        return;
    }
    if( sealed() ) {
        info.emplace_back( "DESCRIPTION", _( "This pocket is <info>sealed</info>." ) );
    }

    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string cont_type_str = string_format( "{%d}CONTAINER", pocket_number );
    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string arm_type_str = string_format( "{%d}ARMOR", pocket_number );

    if( is_ablative() ) {
        // if we have contents for an ablative pocket display the armor data
        if( !contents.empty() ) {
            const item &ablative_armor = contents.front();
            info.emplace_back( arm_type_str, string_format( "%s%s", _( "Coverage:" ), space ), "",
                               iteminfo::no_newline,
                               viewer != nullptr
                               ? ccb::domains::items::get_avg_coverage( ablative_armor, *viewer )
                               : ccb::domains::items::get_avg_coverage( ablative_armor,
                                       ablative_armor.runtime_state().world ) );
            //~ (M)elee coverage
            info.emplace_back( arm_type_str, string_format( "%s%s%s", space, _( "(M):" ), space ), "",
                               iteminfo::no_newline,
                               viewer != nullptr
                               ? ccb::domains::items::get_avg_coverage( ablative_armor, *viewer,
                                       item::cover_type::COVER_MELEE )
                               : ccb::domains::items::get_avg_coverage( ablative_armor,
                                       ablative_armor.runtime_state().world,
                                       item::cover_type::COVER_MELEE ) );
            //~ (R)anged coverage
            info.emplace_back( arm_type_str, string_format( "%s%s%s", space, _( "(R):" ), space ), "",
                               iteminfo::no_newline,
                               viewer != nullptr
                               ? ccb::domains::items::get_avg_coverage( ablative_armor, *viewer,
                                       item::cover_type::COVER_RANGED )
                               : ccb::domains::items::get_avg_coverage( ablative_armor,
                                       ablative_armor.runtime_state().world,
                                       item::cover_type::COVER_RANGED ) );
            //~ (V)itals coverage
            info.emplace_back( arm_type_str, string_format( "%s%s%s", space, _( "(V):" ), space ), "",
                               iteminfo::no_flags,
                               viewer != nullptr
                               ? ccb::domains::items::get_avg_coverage( ablative_armor, *viewer,
                                       item::cover_type::COVER_VITALS )
                               : ccb::domains::items::get_avg_coverage( ablative_armor,
                                       ablative_armor.runtime_state().world,
                                       item::cover_type::COVER_VITALS ) );

            info.back().bNewLine = true;

            size_t idx = 0;
            const std::vector<damage_info_order> &all_ablate = damage_info_order::get_all(
                    damage_info_order::info_type::ABLATE );
            for( const damage_info_order &dio : all_ablate ) {
                std::string label = string_format( idx == 0 ? _( "<bold>Protection</bold>: %s: " ) :
                                                   pgettext( "protection info", " %s: " ),
                                                   uppercase_first_letter( dio.dmg_type->name.translated() ) );
                iteminfo::flags flgs = idx == all_ablate.size() - 1 ?
                                       iteminfo::is_decimal : iteminfo::no_newline | iteminfo::is_decimal;
                info.emplace_back( arm_type_str, label, "", flgs, ccb::domains::items::resist( ablative_armor,  dio.dmg_type ) );
                idx++;
            }
        }
    } else if( data->ammo_restriction.empty() ) {
        // With no ammo_restriction defined, show current volume/weight, and total capacity
        info.emplace_back( vol_to_info( cont_type_str, _( "Volume: " ),
                                        contents_volume() ) );
        info.emplace_back( vol_to_info( cont_type_str, _( " of " ),
                                        volume_capacity() ) );
        info.back().bNewLine = true;
        info.emplace_back( weight_to_info( cont_type_str, _( "Weight: " ),
                                           contains_weight() ) );
        info.emplace_back( weight_to_info( cont_type_str, _( " of " ),
                                           weight_capacity() ) );
        info.back().bNewLine = true;
    } else {
        // With ammo_restriction, total capacity does not matter, but show current volume/weight
        info.emplace_back( vol_to_info( cont_type_str, _( "Volume: " ),
                                        contents_volume() ) );
        info.back().bNewLine = true;
        info.emplace_back( weight_to_info( cont_type_str, _( "Weight: " ),
                                           contains_weight() ) );
    }

    if( remaining_volume() < 0_ml || remaining_weight() < 0_gram ) {
        info.emplace_back( "DESCRIPTION",
                           colorize( _( "This pocket is over capacity and will spill if moved!" ), c_red ) );
    }

    // ablative pockets have their contents displayed earlier in the UI
    if( !is_ablative() ) {
        std::vector<std::pair<const item *, int>> counted_contents = get_item_duplicate_counts(
                all_items_top() );
        bool contents_header = false;

        for( std::pair<item const *, int> content : counted_contents ) {
            const item *contents_item = content.first;
            const int count = content.second;

            if( !contents_header ) {
                info.emplace_back( "DESCRIPTION", _( "<bold>Contents of this pocket</bold>:" ) );
                contents_header = true;
            }

            const translation &desc = contents_item->type->description;

            if( contents_item->made_of_from_type( phase_id::LIQUID ) ) {
                info.emplace_back( "DESCRIPTION",
                                   colorize( space + contents_item->display_name(),
                                             ccb::domains::items::color_in_inventory( *( contents_item ), viewer ) ) );
                info.emplace_back( vol_to_info( cont_type_str, desc + space, contents_item->volume() ) );
            } else {
                if( count > 1 ) {
                    info.emplace_back( "DESCRIPTION",
                                       space + std::to_string( count ) + " " + colorize( contents_item->display_name(
                                                   count ), ccb::domains::items::color_in_inventory( *( contents_item ), viewer ) ) );
                } else {
                    info.emplace_back( "DESCRIPTION",
                                       space + colorize( contents_item->display_name(),
                                                         ccb::domains::items::color_in_inventory( *( contents_item ), viewer ) ) );
                }
            }
        }
    }
}

void item_pocket::favorite_info( std::vector<iteminfo> &info ) const
{
    const ccb::sim::WorldRuntime *const world = g != nullptr ? &g->runtime() : nullptr; // STEP3-LEGACY-WRAPPER (LF-ONLY)
    favorite_info( info, world );
}

void item_pocket::favorite_info( std::vector<iteminfo> &info, const ccb::sim::WorldRuntime *world ) const
{
    settings.info( info, world );
}

// for soft containers check all content items to see if they all would fit

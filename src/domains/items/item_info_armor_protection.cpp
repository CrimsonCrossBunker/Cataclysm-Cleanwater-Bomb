#include "item_sub_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"

using namespace ccb::internal::item_sub_split;

static const damage_type_id damage_acid( "acid" );
static const damage_type_id damage_heat( "heat" );

static int get_base_env_resist( const item &it )
{
    const islot_armor *t = ccb::domains::items::find_armor_data( it );
    if( t == nullptr ) {
        if( ccb::domains::items::is_pet_armor( it ) ) {
            return it.type->pet_armor->env_resist * ccb::domains::items::get_relative_health( it );
        } else {
            return 0;
        }
    }

    return t->avg_env_resist() * ccb::domains::items::get_relative_health( it );
}

bool ccb::domains::items::armor_full_protection_info( const item &item_self,
        std::vector<iteminfo> &info,
        const iteminfo_query *parts,
        const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return false;
    }
    bool divider_needed = false;
    const std::string space = "  ";

    bool ret = false;
    if( const islot_armor *t = ccb::domains::items::find_armor_data( item_self ) ) {
        if( t->data.empty() ) {
            return ret;
        }

        const Character &viewer = world->player();
        body_part_set viewer_parts;
        viewer_parts.fill( viewer.get_all_body_parts() );

        for( const armor_portion_data &p : t->sub_data ) {
            if( divider_needed ) {
                insert_separation_line( info );
            }

            std::vector<sub_bodypart_id> covered( p.sub_coverage.size() );
            std::transform( p.sub_coverage.begin(), p.sub_coverage.end(),
            covered.begin(), []( sub_bodypart_str_id a ) {
                return a.id();
            } );
            erase_if( covered, [&viewer_parts]( const sub_bodypart_id & sbp ) {
                return !viewer_parts.test( sbp->parent );
            } );
            if( covered.empty() ) {
                continue;
            }
            // pick representative before consolidate() which mutates the vector
            sub_bodypart_id representative = covered.front();
            std::set<translation, localized_comparator> to_print = body_part_type::consolidate( covered );
            std::string coverage = _( "<bold>Protection for</bold>:" );
            for( const translation &entry : to_print ) {
                coverage += string_format( _( " The <info>%s</info>." ), entry );
            }
            info.emplace_back( "DESCRIPTION", coverage );
            ccb::domains::items::armor_material_info( item_self,  info, parts, 0, false, representative );
            ccb::domains::items::armor_attribute_info( item_self,  info, parts, 0, false, representative );
            ccb::domains::items::armor_protection_info( item_self,  info, parts, 0, false, representative );
            ret = true;
            divider_needed = true;
        }
    } else if( item_self.is_gun() && item_self.has_flag( flag_IS_ARMOR ) ) {
        if( divider_needed ) {
            insert_separation_line( info );
        }
        //right now all eligible gunmods (shoulder_strap, belt_clip) have the is_armor flag and use the torso
        info.emplace_back( "ARMOR", _( "Torso:" ) + space, "",
                           iteminfo::no_flags | iteminfo::lower_is_better, ccb::domains::items::get_avg_encumber( item_self,
                                   world->u() ) );

        //~ Limb-specific coverage (for guns strapped to torso)
        info.emplace_back( "DESCRIPTION", _( "<bold>Torso coverage</bold>:" ) );
        //~ Regular/Default coverage
        info.emplace_back( "ARMOR", space + _( "Default:" ) + space, "",
                           iteminfo::no_flags, ccb::domains::items::get_coverage( item_self,  body_part_torso.id() ) );
        //~ Melee coverage
        info.emplace_back( "ARMOR", space + _( "Melee:" ) + space, "",
                           iteminfo::no_flags, ccb::domains::items::get_coverage( item_self,  body_part_torso.id(),
                                   item::cover_type::COVER_MELEE ) );
        //~ Ranged coverage
        info.emplace_back( "ARMOR", space + _( "Ranged:" ) + space, "",
                           iteminfo::no_flags, ccb::domains::items::get_coverage( item_self,  body_part_torso.id(),
                                   item::cover_type::COVER_RANGED ) );
        //~ Vitals coverage
        info.emplace_back( "ARMOR", space + _( "Vitals:" ) + space, "",
                           iteminfo::no_flags, ccb::domains::items::get_coverage( item_self,  body_part_torso.id(),
                                   item::cover_type::COVER_VITALS ) );
    }

    return ret;
}

std::string ccb::domains::items::layer_to_string( layer_level data )
{
    switch( data ) {
        case layer_level::PERSONAL:
            return _( "Personal aura" );
        case layer_level::SKINTIGHT:
            return _( "Close to skin" );
        case layer_level::NORMAL:
            return _( "Normal" );
        case layer_level::WAIST:
            return _( "Waist" );
        case layer_level::OUTER:
            return _( "Outer" );
        case layer_level::BELTED:
            return _( "Strapped" );
        case layer_level::AURA:
            return _( "Outer aura" );
        default:
            return _( "Should never see this" );
    }
}

void ccb::domains::items::armor_protection_info( const item &item_self,
        std::vector<iteminfo> &info, const iteminfo_query *parts,
        int /*batch*/, bool /*debug*/, const sub_bodypart_id &sbp )
{
    if( !item_self.is_armor() && !ccb::domains::items::is_pet_armor( item_self ) ) {
        return;
    }

    if( parts->test( iteminfo_parts::ARMOR_PROTECTION ) ) {
        const std::string space = "  ";
        // NOLINTNEXTLINE(cata-translate-string-literal)
        std::string bp_cat = string_format( "ARMOR" );
        std::string layering;

        // get the layers this bit of the armor covers if its unique compared to the rest of the armor
        for( const layer_level &ll : ccb::domains::items::get_layer( item_self,  sbp ) ) {
            layering += string_format( "<stat>%s</stat>. ", ccb::domains::items::layer_to_string( ll ) );
        }
        // remove extra space from the end
        if( !layering.empty() ) {
            layering.pop_back();
        }

        std::string coverage_table;
        //~ Limb-specific coverage (%s = name of limb)
        coverage_table += string_format( _( "<bold>Coverage</bold>;%s\n" ), layering );
        //~ Regular/Default coverage
        coverage_table += string_format( "%s;<color_c_yellow>%d</color>\n", _( "Default" ),
                                         ccb::domains::items::get_coverage( item_self,  sbp ) );
        if( ccb::domains::items::get_coverage( item_self,
                                               sbp ) != ccb::domains::items::get_coverage( item_self,  sbp, item::cover_type::COVER_MELEE ) ) {
            //~ Melee coverage
            coverage_table += string_format( "%s;<color_c_yellow>%d</color>\n", _( "Melee" ),
                                             ccb::domains::items::get_coverage( item_self,  sbp,
                                                     item::cover_type::COVER_MELEE ) );
        }
        if( ccb::domains::items::get_coverage( item_self,
                                               sbp ) != ccb::domains::items::get_coverage( item_self,  sbp, item::cover_type::COVER_RANGED ) ) {
            //~ Ranged coverage
            coverage_table += string_format( "%s;<color_c_yellow>%d</color>\n", _( "Ranged" ),
                                             ccb::domains::items::get_coverage( item_self,  sbp,
                                                     item::cover_type::COVER_RANGED ) );
        }
        if( ccb::domains::items::get_coverage( item_self,  sbp, item::cover_type::COVER_VITALS ) > 0 ) {
            //~ Vitals coverage
            coverage_table += string_format( "%s;<color_c_yellow>%d</color>\n", _( "Vitals" ),
                                             ccb::domains::items::get_coverage( item_self,  sbp,
                                                     item::cover_type::COVER_VITALS ) );
        }

        info.emplace_back( bp_cat, coverage_table, iteminfo::is_table );

        bool printed_any = false;

        // gather all the protection data
        // the rolls are basically a perfect hit for protection and a
        // worst possible
        resistances worst_res = resistances( item_self, false, 99, sbp );
        resistances best_res = resistances( item_self, false, 0, sbp );
        resistances median_res = resistances( item_self, false, 50, sbp );

        int percent_best = 100;
        int percent_worst = 0;
        const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self,  sbp );
        // if there isn't a portion this is probably pet armor
        if( portion ) {
            percent_best = portion->best_protection_chance;
            percent_worst = portion->worst_protection_chance;
        }

        bool display_median = percent_best < 50 && percent_worst < 50;

        std::string protection_table;
        const std::string worst_chance_string = string_format( _( "<bad>%d%%</bad> chance" ),
                                                percent_worst );
        const std::string median_chance = _( "<color_c_yellow>Median</color> chance" );
        const std::string best_chance_string = string_format( _( "<good>%d%%</good> chance" ),
                                               percent_best );
        if( display_median ) {
            protection_table +=
                string_format( "<bold>%s</bold>;%s;%s;%s\n",
                               _( "Protection" ), worst_chance_string, median_chance, best_chance_string );
        } else if( percent_worst > 0 ) {
            protection_table +=
                string_format( "<bold>%s</bold>;%s;%s\n",
                               _( "Protection" ), worst_chance_string, best_chance_string );
        } else {
            protection_table += string_format( "<bold>%s</bold>\n", _( "Protection" ) );
        }

        for( const damage_info_order &dio : damage_info_order::get_all(
                 damage_info_order::info_type::PROT ) ) {
            if( best_res.resist_vals.count( dio.dmg_type ) <= 0 ||
                best_res.type_resist( dio.dmg_type ) < 1.0f ) {
                continue;
            }
            bool skipped_detailed = false;
            if( dio.info_display == damage_info_order::info_disp::DETAILED ) {
                if( display_median ) {
                    protection_table +=
                        string_format( "%s;<bad>%.2f</bad>;<color_c_yellow>%.2f</color>;<good>%.2f</good>\n",
                                       uppercase_first_letter( dio.dmg_type->name.translated() ), worst_res.type_resist( dio.dmg_type ),
                                       median_res.type_resist( dio.dmg_type ), best_res.type_resist( dio.dmg_type ) );
                    printed_any = true;
                } else if( percent_worst > 0 ) {
                    protection_table += string_format( "%s;<bad>%.2f</bad>;<good>%.2f</good>\n",
                                                       uppercase_first_letter( dio.dmg_type->name.translated() ), worst_res.type_resist( dio.dmg_type ),
                                                       best_res.type_resist( dio.dmg_type ) );
                    printed_any = true;
                } else {
                    skipped_detailed = true;
                }
            }
            if( skipped_detailed || dio.info_display == damage_info_order::info_disp::BASIC ) {
                protection_table += string_format( "%s;<color_c_yellow>%.2f</color>\n",
                                                   uppercase_first_letter( dio.dmg_type->name.translated() ),
                                                   best_res.type_resist( dio.dmg_type ) );
                printed_any = true;
            }
        }
        if( get_base_env_resist( item_self ) >= 1 ) {
            protection_table += string_format( "%s;<color_c_yellow>%d</color>\n", _( "Environmental" ),
                                               get_base_env_resist( item_self ) );
            printed_any = true;
        }

        iteminfo::flags info_flags = iteminfo::is_table;
        if( !printed_any ) {
            info_flags = info_flags | iteminfo::no_newline;
        }
        info.emplace_back( bp_cat, protection_table, info_flags );

        // if we haven't printed any armor data acknowledge that
        if( !printed_any ) {
            info.emplace_back( bp_cat, string_format( "%s%s", space, _( "Negligible Protection" ) ) );
        }
        if( item_self.type->can_use( "GASMASK" ) || item_self.type->can_use( "PAPR_MASK_ACTIVATE" ) ) {
            info.emplace_back( "ARMOR", string_format( "<bold>%s</bold>:",
                               _( "Protection when active" ) ) );
            info.emplace_back( bp_cat, space + _( "Acid: " ), "",
                               iteminfo::no_newline | iteminfo::is_decimal,
                               ccb::domains::items::resist( item_self,  damage_acid, false, sbp,
                                       ccb::domains::items::get_base_env_resist_w_filter( item_self ) ) );
            info.emplace_back( bp_cat, space + _( "Fire: " ), "",
                               iteminfo::no_newline | iteminfo::is_decimal,
                               ccb::domains::items::resist( item_self,  damage_heat, false, sbp,
                                       ccb::domains::items::get_base_env_resist_w_filter( item_self ) ) );
            info.emplace_back( bp_cat, space + _( "Environmental: " ),
                               ccb::domains::items::get_env_resist( item_self,
                                       ccb::domains::items::get_base_env_resist_w_filter( item_self ) ) );
        }

        if( sbp == sub_bodypart_id() && item_self.damage() > 0 ) {
            armor_protect_dmg_info( item_self.damage(), info );
        }
    }
}
void ccb::domains::items::armor_material_info( const item &item_self,  std::vector<iteminfo> &info,
        const iteminfo_query *parts,
        int /*batch*/, bool /*debug*/, const sub_bodypart_id &sbp )
{
    if( !item_self.is_armor() && !ccb::domains::items::is_pet_armor( item_self ) ) {
        return;
    }

    if( parts->test( iteminfo_parts::ARMOR_MATERIALS ) ) {
        const std::string space = "  ";
        // NOLINTNEXTLINE(cata-translate-string-literal)
        std::string bp_cat = string_format( "DESCRIPTION" );
        std::string materials_list;
        std::string units_info = pgettext( "length unit: milimeter", "mm" );
        for( const part_material *mat : ccb::domains::items::armor_made_of( item_self,  sbp ) ) {

            materials_list.append( string_format( "  %s %.2f%s (%d%%).", mat->id->name(), mat->thickness,
                                                  units_info, mat->cover ) );
        }

        info.emplace_back( bp_cat, string_format( "%s%s", _( "<bold>Materials</bold>:" ),
                           materials_list ), "", iteminfo::no_flags );
    }
}

void ccb::domains::items::armor_attribute_info( const item &item_self,  std::vector<iteminfo> &info,
        const iteminfo_query *parts,
        int /*batch*/, bool /*debug*/, const sub_bodypart_id &sbp )
{
    if( !item_self.is_armor() && !ccb::domains::items::is_pet_armor( item_self ) ) {
        return;
    }

    if( parts->test( iteminfo_parts::ARMOR_ADDITIONAL_INFO ) ) {
        const std::string space = "  ";
        // NOLINTNEXTLINE(cata-translate-string-literal)
        std::string bp_cat = string_format( "ARMOR" );

        if( const armor_portion_data *portion_data = ccb::domains::items::portion_for_bodypart( item_self,
                sbp ) ) {
            if( portion_data->rigid_layer_only ) {
                info.emplace_back( bp_cat, _( "<info>Rigid items only conflict on shared layers</info>" ),
                                   "", iteminfo::no_flags );
            }
        }
    }
}

void ccb::domains::items::pet_armor_protection_info( const item &item_self,
        std::vector<iteminfo> &info,
        const iteminfo_query *parts )
{
    if( !ccb::domains::items::is_pet_armor( item_self ) ) {
        return;
    }

    if( parts->test( iteminfo_parts::ARMOR_PROTECTION ) ) {
        const std::string space = "  ";

        info.emplace_back( "ARMOR", _( "<bold>Protection</bold>:" ), "" );

        for( const damage_info_order &dio : damage_info_order::get_all(
                 damage_info_order::info_type::PET ) ) {
            info.emplace_back( "ARMOR", string_format( "%s%s: ", space,
                               uppercase_first_letter( dio.dmg_type->name.translated() ) ), "",
                               iteminfo::is_decimal, ccb::domains::items::resist( item_self,  dio.dmg_type ) );
        }

        info.emplace_back( "ARMOR", space + _( "Environmental: " ),
                           get_base_env_resist( item_self ) );

        if( item_self.damage() > 0 ) {
            info.emplace_back( "ARMOR",
                               _( "Protection values are <bad>reduced by damage</bad> and "
                                  "you may be able to <info>improve them by repairing this "
                                  "item</info>." ) );
        }
    }
}


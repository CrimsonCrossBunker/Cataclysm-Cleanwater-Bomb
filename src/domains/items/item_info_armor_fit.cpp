#include "item_sub_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

#include "options.h"
#include "game.h"
using namespace ccb::internal::item_sub_split;

static const bodygraph_id bodygraph_full_body_iteminfo( "full_body_iteminfo" );
static const itype_id itype_rad_badge( "rad_badge" );
static const itype_id itype_rm13_armor( "rm13_armor" );

static bool armor_encumb_header_info( const item &it, std::vector<iteminfo> &info,
                                      Character &player_character )
{
    std::string format;
    const bool sizing_matters = ccb::domains::items::get_sizing( it,  player_character ) != item::sizing::ignore;

    if( it.has_flag( flag_FIT ) ) {
        format = _( " <info>(fits)</info>" );
    } else if( it.has_flag( flag_VARSIZE ) && sizing_matters ) {
        format = _( " <bad>(poor fit)</bad>" );
    }
    if( sizing_matters ) {
        const item::sizing sizing_level = ccb::domains::items::get_sizing( it,  player_character );
        //If we have the wrong size, we do not fit so alert the player
        if( sizing_level == item::sizing::human_sized_small_char ) {
            format = _( " <bad>(too big)</bad>" );
        } else if( sizing_level == item::sizing::big_sized_small_char ) {
            format = _( " <bad>(huge!)</bad>" );
        } else if( sizing_level == item::sizing::small_sized_human_char ||
                   sizing_level == item::sizing::human_sized_big_char ) {
            format = _( " <bad>(too small)</bad>" );
        } else if( sizing_level == item::sizing::small_sized_big_char ) {
            format = _( " <bad>(tiny!)</bad>" );
        }
    }
    if( format.empty() ) {
        return false;
    }

    //~ The size or fit of an article of clothing (fits / poor fit)
    info.emplace_back( "ARMOR", _( "<bold>Size/Fit</bold>:" ) + format );
    return true;
}


namespace
{
// simple struct used for organizing encumbrance in an ordered set
struct armor_encumb_data {
    int encumb;
    int encumb_max;
    int encumb_min;

    bool operator==( const armor_encumb_data &a ) const {
        return encumb == a.encumb &&
               encumb_min == a.encumb_min &&
               encumb_max == a.encumb_max;
    }

    armor_encumb_data( int in_encumb_min, int in_encumb, int in_encumb_max ) {
        encumb = in_encumb;
        encumb_min = in_encumb_min;
        encumb_max = in_encumb_max;
    }
};

bool operator<( const armor_encumb_data &lhs, const armor_encumb_data &rhs )
{
    return lhs.encumb < rhs.encumb;
}

std::string format_part_list( const std::set<translation, localized_comparator> &to_print )
{
    std::string out;
    for( const translation &entry : to_print ) {
        out += string_format( _( " The <info>%s</info>." ), entry );
    }
    return out;
}

void armor_bodyparts_info( const item &item_self, std::vector<iteminfo> &info,
                           const body_part_set &viewer_parts, bool covers_anything )
{
    insert_separation_line( info );
    std::vector<sub_bodypart_id> covered = ccb::domains::items::get_covered_sub_body_parts( item_self );
    erase_if( covered, [&viewer_parts]( const sub_bodypart_id & sbp ) {
        return !viewer_parts.test( sbp->parent );
    } );
    std::string coverage = _( "<bold>Covers</bold>:" );

    if( covered.empty() && covers_anything ) {
        // Viewer has none of the covered parts -- show unfiltered with annotation
        covered = ccb::domains::items::get_covered_sub_body_parts( item_self );
        coverage += format_part_list( body_part_type::consolidate( covered ) );
        coverage += _( " <color_c_light_gray>(not for your anatomy)</color>" );
    } else if( !covered.empty() ) {
        coverage += format_part_list( body_part_type::consolidate( covered ) );
    }

    if( !covers_anything ) {
        coverage += _( " <info>Nothing</info>." );
    }

    info.emplace_back( "ARMOR", coverage );
}

void armor_rigidity_info( const item &item_self, std::vector<iteminfo> &info,
                          const body_part_set &viewer_parts )
{
    const islot_armor *armor = ccb::domains::items::find_armor_data( item_self );
    if( armor == nullptr ) {
        return;
    }

    if( ccb::domains::items::is_rigid( item_self ) || ccb::domains::items::is_ablative( item_self ) ) {
        if( armor->rigid ) {
            info.emplace_back( "ARMOR", _( "<bold>This armor is rigid</bold>." ) );
        } else {
            // only some parts are rigid
            std::set<sub_bodypart_id> covered;
            if( armor->ablative ) {
                // if item has ablative armor we should check those too.
                for( const item_pocket *pocket : ccb::domains::items::get_container_pockets( item_self ) ) {
                    if( pocket->get_pocket_data()->ablative && !pocket->empty() ) {
                        const item &ablative_armor = pocket->front();
                        for( const armor_portion_data &entry :
                             ccb::domains::items::find_armor_data( ablative_armor )->sub_data ) {
                            if( entry.rigid ) {
                                for( const sub_bodypart_str_id &sbp : entry.sub_coverage ) {
                                    covered.emplace( sbp );
                                }
                            }
                        }
                    }
                }
            }
            for( const armor_portion_data &entry : armor->sub_data ) {
                if( entry.rigid ) {
                    for( const sub_bodypart_str_id &sbp : entry.sub_coverage ) {
                        covered.emplace( sbp );
                    }
                }
            }
            if( !covered.empty() ) {
                std::vector<sub_bodypart_id> covered_vec( covered.begin(), covered.end() );
                erase_if( covered_vec, [&viewer_parts]( const sub_bodypart_id & sbp ) {
                    return !viewer_parts.test( sbp->parent );
                } );
                if( !covered_vec.empty() ) {
                    std::string coverage = _( "<bold>Rigid Locations</bold>:" ) +
                                           format_part_list( body_part_type::consolidate( covered_vec ) );
                    info.emplace_back( "ARMOR", coverage );
                }
            }
        }
    }

    if( ccb::domains::items::is_comfortable( item_self ) ) {
        if( armor->comfortable ) {
            info.emplace_back( "ARMOR", _( "<bold>This armor is comfortable</bold>." ) );
        } else {
            // only some parts are comfortable
            std::vector<sub_bodypart_id> covered;
            for( const armor_portion_data &entry : armor->sub_data ) {
                if( entry.comfortable ) {
                    for( const sub_bodypart_str_id &sbp : entry.sub_coverage ) {
                        covered.emplace_back( sbp );
                    }
                }
            }
            erase_if( covered, [&viewer_parts]( const sub_bodypart_id & sbp ) {
                return !viewer_parts.test( sbp->parent );
            } );
            if( !covered.empty() ) {
                std::string coverage = _( "<bold>Comfortable Locations</bold>:" ) +
                                       format_part_list( body_part_type::consolidate( covered ) );
                info.emplace_back( "ARMOR", coverage );
            }
        }
    }
}

void armor_scalar_limb_info( std::vector<iteminfo> &info,
                             std::map<int, std::vector<bodypart_id>> &limb_groups,
                             const std::string &header_single, const std::string &header_multi,
                             bool as_percent )
{
    // keep on one line if only 1 entry
    if( limb_groups.size() == 1 ) {
        info.emplace_back( "ARMOR", header_single, iteminfo::no_newline );
    } else {
        info.emplace_back( "ARMOR", header_multi );
    }
    for( auto &entry : limb_groups ) {
        const std::string coverage = format_part_list( body_part_type::consolidate( entry.second ) );
        const std::string formatted = as_percent ? string_format( _( "  <num>%%:%s" ), coverage ) :
                                      string_format( _( "  <num>:%s" ), coverage );
        info.emplace_back( "ARMOR", "", formatted, iteminfo::no_flags, entry.first );
    }
}

void armor_encumbrance_info( const item &item_self, std::vector<iteminfo> &info,
                             const Character &viewer, const body_part_set &display_parts )
{
    const std::string space = "  ";
    std::map<armor_encumb_data, std::vector<bodypart_id>> limb_groups;

    armor_encumb_header_info( item_self, info, const_cast<Character &>( viewer ) );
    for( const bodypart_str_id &bp : display_parts ) {
        armor_encumb_data encumbrance(
            ccb::domains::items::get_encumber( item_self, viewer, bp, item::encumber_flags::assume_empty ),
            ccb::domains::items::get_encumber( item_self, viewer, bp ),
            ccb::domains::items::get_encumber( item_self, viewer, bp, item::encumber_flags::assume_full ) );
        limb_groups[encumbrance].emplace_back( bp );
    }
    // keep on one line if only 1 entry
    if( limb_groups.size() == 1 ) {
        info.emplace_back( "ARMOR", _( "<bold>Encumbrance</bold>" ), iteminfo::no_newline );
    } else {
        info.emplace_back( "ARMOR", _( "<bold>Encumbrance</bold>:" ) );
    }
    for( auto &entry : limb_groups ) {
        const std::string coverage = format_part_list( body_part_type::consolidate( entry.second ) );
        // NOLINTNEXTLINE(cata-translate-string-literal)
        info.emplace_back( "ARMOR", space, "", iteminfo::no_newline | iteminfo::lower_is_better,
                           entry.first.encumb );

        // if it has a max value
        if( entry.first.encumb != entry.first.encumb_max ) {
            std::string when_full_message = _( ", When full" ) + space;
            info.emplace_back( "ARMOR", when_full_message, "", iteminfo::no_newline | iteminfo::lower_is_better,
                               entry.first.encumb_max );
        }

        // if it has a min value
        if( entry.first.encumb != entry.first.encumb_min ) {
            std::string when_empty_message = _( ", When empty" ) + space;
            info.emplace_back( "ARMOR", when_empty_message, "",
                               iteminfo::no_newline | iteminfo::lower_is_better, entry.first.encumb_min );
        }
        info.emplace_back( "ARMOR", string_format( _( ":%s" ), coverage ) );
    }
}

void emit_armor_protection( const item &target, std::vector<iteminfo> &info,
                            const iteminfo_query *parts, int batch, bool debug,
                            const ccb::sim::WorldRuntime *world )
{
    bool print_prot = true;
    if( parts->test( iteminfo_parts::ARMOR_PROTECTION ) ) {
        print_prot = !ccb::domains::items::armor_full_protection_info( target, info, parts, world );
    }
    if( print_prot ) {
        ccb::domains::items::armor_protection_info( target, info, parts, batch, debug );
    }
    armor_protect_dmg_info( target.damage(), info );
}

void armor_bodygraph_info( const item &item_self, std::vector<iteminfo> &info,
                           const Character &viewer )
{
    insert_separation_line( info );

    auto bg_cb = [&item_self]( const bodygraph_part * bgp, const std::string & sym ) {
        if( !bgp ) {
            return sym;  // it's " "
        }
        std::set<sub_bodypart_id> grp{ bgp->sub_bodyparts.begin(), bgp->sub_bodyparts.end() };
        for( const bodypart_id &bid : bgp->bodyparts ) {
            grp.insert( bid->sub_parts.begin(), bid->sub_parts.end() );
        }
        nc_color clr = c_dark_gray;
        int cov_val = 0;
        for( const sub_bodypart_id &sid : grp ) {
            int tmp = ccb::domains::items::get_coverage( item_self, sid );
            cov_val = tmp > cov_val ? tmp : cov_val;
        }
        if( cov_val <= 5 ) {
            clr = c_dark_gray;
        } else if( cov_val <= 10 ) {
            clr = c_light_gray;
        } else if( cov_val <= 25 ) {
            clr = c_light_red;
        } else if( cov_val <= 60 ) {
            clr = c_yellow;
        } else if( cov_val <= 80 ) {
            clr = c_green;
        } else {
            clr = c_light_green;
        }
        return colorize( sym, clr );
    };
    std::vector<std::string> bg_lines = get_bodygraph_lines( viewer, bg_cb,
                                        bodygraph_full_body_iteminfo );
    for( const std::string &line : bg_lines ) {
        info.emplace_back( "ARMOR", rtrim( line ), iteminfo::is_art );
    }
    insert_separation_line( info );
}
} // namespace

void ccb::domains::items::armor_info( const item &item_self, std::vector<iteminfo> &info,
                                      const iteminfo_query *parts, int batch, bool debug )
{
    ccb::domains::items::armor_info( item_self, info, parts, batch, debug,
                                     g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::armor_info( const item &item_self, std::vector<iteminfo> &info,
                                      const iteminfo_query *parts, int batch, bool debug,
                                      const ccb::sim::WorldRuntime *world )
{
    if( !item_self.is_armor() || world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }

    body_part_set covered_parts = ccb::domains::items::get_covered_body_parts( item_self );
    bool covers_anything = covered_parts.any();
    const bool show_bodygraph = options_manager::get_option<bool>( world->options(), "ITEM_BODYGRAPH" ) &&
                                parts->test( iteminfo_parts::ARMOR_BODYGRAPH );

    // Filter displayed body parts to the viewing character's actual anatomy.
    // A human sees "arms", a feathered-arm mutant sees "feathered arms", etc.
    const Character &viewer = world->player();
    body_part_set viewer_parts;
    viewer_parts.fill( viewer.get_all_body_parts() );
    body_part_set display_parts = covered_parts.make_intersection( viewer_parts );
    bool has_display_parts = display_parts.any();

    if( parts->test( iteminfo_parts::ARMOR_BODYPARTS ) ) {
        armor_bodyparts_info( item_self, info, viewer_parts, covers_anything );
    }

    if( parts->test( iteminfo_parts::ARMOR_RIGIDITY ) ) {
        armor_rigidity_info( item_self, info, viewer_parts );
    }

    if( parts->test( iteminfo_parts::ARMOR_COVERAGE ) && has_display_parts ) {
        std::map<int, std::vector<bodypart_id>> limb_groups;
        for( const bodypart_str_id &bp : display_parts ) {
            const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self, bp );
            if( portion ) {
                limb_groups[portion->coverage].emplace_back( bp );
            }
        }
        armor_scalar_limb_info( info, limb_groups, _( "<bold>Total Coverage</bold>" ),
                                _( "<bold>Total Coverage</bold>:" ), true );
    }

    if( parts->test( iteminfo_parts::ARMOR_ENCUMBRANCE ) && has_display_parts ) {
        armor_encumbrance_info( item_self, info, viewer, display_parts );
    }

    if( parts->test( iteminfo_parts::ARMOR_WARMTH ) && has_display_parts ) {
        std::map<int, std::vector<bodypart_id>> limb_groups;
        for( const bodypart_str_id &bp : display_parts ) {
            limb_groups[ccb::domains::items::get_warmth( item_self, bp )].emplace_back( bp );
        }
        armor_scalar_limb_info( info, limb_groups, _( "<bold>Warmth</bold>" ),
                                _( "<bold>Warmth</bold>:" ), false );
    }

    if( parts->test( iteminfo_parts::ARMOR_BREATHABILITY ) && has_display_parts ) {
        std::map<int, std::vector<bodypart_id>> limb_groups;
        for( const bodypart_str_id &bp : display_parts ) {
            const armor_portion_data *portion = ccb::domains::items::portion_for_bodypart( item_self, bp );
            if( portion ) {
                limb_groups[portion->breathability].emplace_back( bp );
            }
        }
        armor_scalar_limb_info( info, limb_groups, _( "<bold>Breathability</bold>" ),
                                _( "<bold>Breathability</bold>:" ), true );
    }

    insert_separation_line( info );

    if( covers_anything ) {
        if( ccb::domains::items::is_power_armor( item_self ) || item_self.type->get_id() == itype_rm13_armor ) {
            item tmp = item_self;
            //no need to clutter the ui with inactive versions when the armor is already active
            if( !( item_self.active || ( item_self.type->tool && item_self.type->tool->power_draw > 0_W ) ) ) {
                emit_armor_protection( tmp, info, parts, batch, debug, world );
                insert_separation_line( info );
                info.emplace_back( "ARMOR", _( "<bold>When active</bold>:" ) );
                tmp = tmp.convert( itype_id( tmp.typeId().str() + "_on" ) );
            }
            emit_armor_protection( tmp, info, parts, batch, debug, world );
        } else {
            emit_armor_protection( item_self, info, parts, batch, debug, world );
        }
    }

    // Whatever the last entry was, we want a newline at this point
    info.back().bNewLine = true;

    if( show_bodygraph ) {
        armor_bodygraph_info( item_self, info, viewer );
    }
}

void ccb::domains::items::animal_armor_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts,
                              int /*batch*/, bool /*debug*/ )
{
    if( !ccb::domains::items::is_pet_armor( item_self ) ) {
        return;
    }
    ccb::domains::items::pet_armor_protection_info( item_self,  info, parts );
}

namespace
{

void armor_fit_sizing_info( const item &item_self, std::vector<iteminfo> &info,
                            item::sizing sizing_level )
{
    switch( sizing_level ) {
        case item::sizing::human_sized_human_char:
            if( item_self.has_flag( flag_FIT ) ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "* This clothing <info>fits</info> you perfectly." ) );
            }
            break;
        case item::sizing::big_sized_big_char:
            if( item_self.has_flag( flag_FIT ) ) {
                info.emplace_back( "DESCRIPTION", _( "* This clothing <info>fits</info> "
                                   "your large frame perfectly." ) );
            }
            break;
        case item::sizing::small_sized_small_char:
            if( item_self.has_flag( flag_FIT ) ) {
                info.emplace_back( "DESCRIPTION", _( "* This clothing <info>fits</info> "
                                   "your small frame perfectly." ) );
            }
            break;
        case item::sizing::big_sized_human_char:
            info.emplace_back( "DESCRIPTION", _( "* This clothing is <bad>oversized</bad> "
                               "and does <bad>not fit</bad> you." ) );
            break;
        case item::sizing::big_sized_small_char:
            info.emplace_back( "DESCRIPTION",
                               _( "* This clothing is hilariously <bad>oversized</bad> "
                                  "and does <bad>not fit</bad> your <info>abnormally "
                                  "small mutated anatomy</info>." ) );
            break;
        case item::sizing::human_sized_big_char:
            info.emplace_back( "DESCRIPTION",
                               _( "* This clothing is <bad>normal sized</bad> and does "
                                  "<bad>not fit</info> your <info>abnormally large "
                                  "mutated anatomy</info>." ) );
            break;
        case item::sizing::human_sized_small_char:
            info.emplace_back( "DESCRIPTION",
                               _( "* This clothing is <bad>normal sized</bad> and does "
                                  "<bad>not fit</bad> your <info>abnormally small "
                                  "mutated anatomy</info>." ) );
            break;
        case item::sizing::small_sized_big_char:
            info.emplace_back( "DESCRIPTION",
                               _( "* This clothing is hilariously <bad>undersized</bad> "
                                  "and does <bad>not fit</bad> your <info>abnormally "
                                  "large mutated anatomy</info>." ) );
            break;
        case item::sizing::small_sized_human_char:
            info.emplace_back( "DESCRIPTION", _( "* This clothing is <bad>undersized</bad> "
                               "and does <bad>not fit</bad> you." ) );
            break;
        default:
            break;
    }
}

void armor_fit_varsize_info( const item &item_self, std::vector<iteminfo> &info,
                             item::sizing sizing_level )
{
    if( !item_self.has_flag( flag_VARSIZE ) ) {
        info.emplace_back( "DESCRIPTION", _( "* This clothing <bad>can not be refitted, "
                           "upsized, or downsized</bad>." ) );
        return;
    }
    std::string resize_str;
    if( item_self.has_flag( flag_FIT ) ) {
        switch( sizing_level ) {
            case item::sizing::small_sized_human_char:
                resize_str = _( "<info>can be upsized</info>" );
                break;
            case item::sizing::human_sized_small_char:
                resize_str = _( "<info>can be downsized</info>" );
                break;
            case item::sizing::big_sized_human_char:
            case item::sizing::big_sized_small_char:
                resize_str = _( "<bad>can not be downsized</bad>" );
                break;
            case item::sizing::small_sized_big_char:
            case item::sizing::human_sized_big_char:
                resize_str = _( "<bad>can not be upsized</bad>" );
                break;
            default:
                break;
        }
        if( !resize_str.empty() ) {
            info.emplace_back( "DESCRIPTION", string_format( _( "* This clothing %s." ), resize_str ) );
        }
    } else {
        switch( sizing_level ) {
            case item::sizing::small_sized_human_char:
                resize_str = _( " and <info>upsized</info>" );
                break;
            case item::sizing::human_sized_small_char:
                resize_str = _( " and <info>downsized</info>" );
                break;
            case item::sizing::big_sized_human_char:
            case item::sizing::big_sized_small_char:
                resize_str = _( " but <bad>not downsized</bad>" );
                break;
            case item::sizing::small_sized_big_char:
            case item::sizing::human_sized_big_char:
                resize_str = _( " but <bad>not upsized</bad>" );
                break;
            default:
                break;
        }
        info.emplace_back( "DESCRIPTION", string_format( _( "* This clothing <info>can be "
                           "refitted</info>%s." ), resize_str ) );
    }
}

} // namespace

void ccb::domains::items::armor_fit_info( const item &item_self, std::vector<iteminfo> &info,
        const iteminfo_query *parts, int batch, bool debug )
{
    ccb::domains::items::armor_fit_info( item_self, info, parts, batch, debug,
                                         g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::armor_fit_info( const item &item_self, std::vector<iteminfo> &info,
        const iteminfo_query *parts, int /*batch*/, bool /*debug*/,
        const ccb::sim::WorldRuntime *world )
{
    if( !item_self.is_armor() || world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }

    Character &player_character = world->player();
    const item::sizing sizing_level = ccb::domains::items::get_sizing( item_self, player_character );

    if( parts->test( iteminfo_parts::DESCRIPTION_FLAGS_FITS ) ) {
        armor_fit_sizing_info( item_self, info, sizing_level );
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_FLAGS_VARSIZE ) ) {
        armor_fit_varsize_info( item_self, info, sizing_level );
    }

    if( ccb::domains::items::is_sided( item_self ) && parts->test( iteminfo_parts::DESCRIPTION_FLAGS_SIDED ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This item can be worn on <info>either side</info> of "
                              "the body." ) );
    }
    if( ccb::domains::items::is_power_armor( item_self ) && parts->test( iteminfo_parts::DESCRIPTION_FLAGS_POWERARMOR ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This gear is a part of power armor." ) );
        if( parts->test( iteminfo_parts::DESCRIPTION_FLAGS_POWERARMOR_RADIATIONHINT ) ) {
            if( ccb::domains::items::covers( item_self, bodypart_id( "head" ) ) ) {
                info.emplace_back( "DESCRIPTION",
                                   _( "* When worn with a power armor suit, it will "
                                      "<good>fully protect</good> you from "
                                      "<info>radiation</info>." ) );
            } else {
                info.emplace_back( "DESCRIPTION",
                                   _( "* When worn with a power armor helmet, it will "
                                      "<good>fully protect</good> you from "
                                      "<info>radiation</info>." ) );
            }
        }
    }

    if( item_self.typeId() == itype_rad_badge && parts->test( iteminfo_parts::DESCRIPTION_IRRADIATION ) ) {
        info.emplace_back( "DESCRIPTION",
                           string_format( _( "* The film strip on the badge is %s." ),
                                          rad_badge_color( item_self.irradiation ).first ) );
    }
}


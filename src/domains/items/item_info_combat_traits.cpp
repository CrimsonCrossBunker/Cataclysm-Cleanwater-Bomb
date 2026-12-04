#include "item_sub_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

#include "options.h"
#include "game.h"
using namespace ccb::internal::item_sub_split;

static const itype_id itype_disassembly( "disassembly" );
static const quality_id qual_JACK( "JACK" );
static const quality_id qual_LIFT( "LIFT" );
static const skill_id skill_melee( "melee" );

static void enchantment_info_helper( const item &it,
                                     enchantment::has type,
                                     std::vector<std::string> &always,
                                     std::vector<std::string> &active,
                                     std::vector<std::string> &inactive )
{
    for( const enchantment &ench : ccb::domains::items::get_defined_enchantments( it ) ) {
        // only check conditions matching the given type
        if( ench.active_conditions.first == type ) {
            // if a description is provided use that
            if( !ench.description.empty() ) {
                std::string info;
                if( !ench.name.empty() ) {
                    info = string_format( "<info>%s</info>: %s", ench.name.translated(),
                                          ench.description.translated() );
                } else {
                    info = string_format( _( "<info>Description</info>: %s" ), ench.description.translated() );
                }
                switch( ench.active_conditions.second ) {
                    case enchantment::condition::ALWAYS:
                        always.push_back( info );
                        break;
                    case enchantment::condition::ACTIVE:
                        active.push_back( info );
                        break;
                    case enchantment::condition::INACTIVE:
                        inactive.push_back( info );
                        break;
                    case enchantment::condition::DIALOG_CONDITION:
                    case enchantment::condition::NUM_CONDITION:
                        // skip for dialog conditions
                        break;
                }
            }
        }
    }
    for( const enchant_cache &ench : ccb::domains::items::get_proc_enchantments( it ) ) {
        // only check conditions matching the given type
        if( ench.active_conditions.first == type ) {
            // if a description is provided use that
            if( !ench.description.empty() ) {
                std::string info;
                if( !ench.name.empty() ) {
                    info = string_format( "<info>%s</info>: %s", ench.name.translated(),
                                          ench.description.translated() );
                } else {
                    info = string_format( _( "<info>Description</info>: %s" ), ench.description.translated() );
                }
                switch( ench.active_conditions.second ) {
                    case enchantment::condition::ALWAYS:
                        always.push_back( info );
                        break;
                    case enchantment::condition::ACTIVE:
                        active.push_back( info );
                        break;
                    case enchantment::condition::INACTIVE:
                        inactive.push_back( info );
                        break;
                    case enchantment::condition::DIALOG_CONDITION:
                    case enchantment::condition::NUM_CONDITION:
                        // skip for dialog conditions
                        break;
                }
            }
        }
    }
}

static void enchantment_info_printer( std::vector<iteminfo> &info,
                                      std::vector<std::string> &always,
                                      std::vector<std::string> &active,
                                      std::vector<std::string> &inactive )
{
    if( !always.empty() ) {
        info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Always</bold>:" ) ) );
        for( const std::string &entry : always ) {
            info.emplace_back( "DESCRIPTION", string_format( "* %s", entry ) );
        }
    }
    if( !active.empty() ) {
        info.emplace_back( "DESCRIPTION", string_format( _( "<bold>When Active</bold>:" ) ) );
        for( const std::string &entry : active ) {
            info.emplace_back( "DESCRIPTION", string_format( "* %s", entry ) );
        }
    }
    if( !inactive.empty() ) {
        info.emplace_back( "DESCRIPTION", string_format( _( "<bold>When Inactive</bold>:" ) ) );
        for( const std::string &entry : inactive ) {
            info.emplace_back( "DESCRIPTION", string_format( "* %s", entry ) );
        }
    }
}

void ccb::domains::items::enchantment_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts,
                             int /*batch*/, bool /*debug*/ )
{
    if( !parts->test( iteminfo_parts::DESCRIPTION_ENCHANTMENTS ) ) {
        return;
    }
    insert_separation_line( info );
    // if the item has relic data and the item is mundane show some details
    if( item_self.type->relic_data ) {
        // check WIELD
        std::vector<std::string> always;
        std::vector<std::string> active;
        std::vector<std::string> inactive;
        enchantment_info_helper( item_self, enchantment::has::WIELD, always, active, inactive );
        if( !always.empty() || !active.empty() || !inactive.empty() ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "When <bold>wielded</bold> this item provides:" ) ) );
            enchantment_info_printer( info, always, active, inactive );
        }
        always.clear();
        active.clear();
        inactive.clear();
        enchantment_info_helper( item_self, enchantment::has::WORN, always, active, inactive );
        if( !always.empty() || !active.empty() || !inactive.empty() ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "When <bold>worn</bold> this item provides:" ) ) );
            enchantment_info_printer( info, always, active, inactive );
        }
        always.clear();
        active.clear();
        inactive.clear();
        enchantment_info_helper( item_self, enchantment::has::HELD, always, active, inactive );
        if( !always.empty() || !active.empty() || !inactive.empty() ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "When <bold>carried</bold> this item provides:" ) ) );
            enchantment_info_printer( info, always, active, inactive );
        }
    }
}

void ccb::domains::items::repair_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts,
                        int /*batch*/, bool /*debug*/ )
{
    if( !parts->test( iteminfo_parts::DESCRIPTION_REPAIREDWITH ) ) {
        return;
    }
    insert_separation_line( info );
    const std::vector<itype_id> rep = sorted_lex( ccb::domains::items::repaired_with( item_self ) );
    if( !rep.empty() ) {
        info.emplace_back( "DESCRIPTION", string_format( _( "<bold>Repair</bold> using %s." ),
                enumerate_as_string( rep,
        []( const itype_id & e ) {
            return item::nname( e );
        }, enumeration_conjunction::or_ ) ) );

        const std::string repairs_with = enumerate_as_string( item_self.type->repairs_with,
        []( const material_id & e ) {
            return string_format( "<info>%s</info>", e->repair_display_name() );
        } );
        if( !repairs_with.empty() ) {
            info.emplace_back( "DESCRIPTION", string_format( _( "<bold>With</bold> %s." ), repairs_with ) );
        }
        if( item_self.degradation() > 0 && item_self.damage() == item_self.degradation() ) {
            info.emplace_back( "DESCRIPTION",
                               string_format(
                                   _( "<color_c_red>Degraded and cannot be repaired beyond the current level.</color>" ) ) );
        }
    } else {
        info.emplace_back( "DESCRIPTION", _( "* This item is <bad>not repairable</bad>." ) );
    }
}

void ccb::domains::items::disassembly_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts,
                                 int batch, bool debug )
{
    ccb::domains::items::disassembly_info( item_self, info, parts, batch, debug,
                                           g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::disassembly_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts,
                                 int /*batch*/, bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    if( !item_self.components.empty() && parts->test( iteminfo_parts::DESCRIPTION_COMPONENTS_MADEFROM ) ) {
        return;
    }
    if( !parts->test( iteminfo_parts::DESCRIPTION_COMPONENTS_DISASSEMBLE ) ) {
        return;
    }

    const recipe &dis = ( item_self.typeId() == itype_disassembly ) ? ccb::domains::items::get_making( item_self ) :
                        recipe_dictionary::get_uncraft( item_self.typeId() );
    const requirement_data &req = dis.disassembly_requirements();
    if( !req.is_empty() && world != nullptr && world->primary_avatar() != nullptr ) {
        const std::string approx_time = to_string_approx( dis.time_to_craft( world->player(),
            {}, recipe_time_flag::ignore_proficiencies ) );

        const requirement_data::alter_item_comp_vector &comps_list = req.get_components();
        const std::string comps_str = enumerate_as_string( comps_list,
        []( const std::vector<item_comp> &comp_opts ) {
            return comp_opts.front().to_string();
        } );

        std::vector<std::string> reqs_list;
        const requirement_data::alter_tool_comp_vector &tools_list = req.get_tools();
        for( const std::vector<tool_comp> &it : tools_list ) {
            if( !it.empty() ) {
                reqs_list.push_back( it.front().to_string() );
            }
        }
        const requirement_data::alter_quali_req_vector &quals_list = req.get_qualities();
        for( const std::vector<quality_requirement> &it : quals_list ) {
            if( !it.empty() ) {
                reqs_list.push_back( it.front().to_colored_string() );
            }
        }

        std::string descr;
        if( reqs_list.empty() ) {
            //~ 1 is approx. time (e.g. 'about 5 minutes'), 2 is a list of items
            descr = string_format( _( "<bold>Disassembly</bold> takes %1$s and might yield: %2$s." ),
                                   approx_time, comps_str );
        } else {
            descr = string_format(
                        //~ 1 is approx. time, 2 is a list of items and tools with qualities, 3 is a list of items.
                        //~ Bold text in the middle makes it easier to see where the second list starts.
                        _( "<bold>Disassembly</bold> takes %1$s, requires %2$s and <bold>might yield</bold>: %3$s." ),
                        approx_time, enumerate_as_string( reqs_list ), comps_str );
        }

        insert_separation_line( info );
        info.emplace_back( "DESCRIPTION", descr );
    }
}

void ccb::domains::items::qualities_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                           bool debug )
{
    ccb::domains::items::qualities_info( item_self, info, parts, batch, debug,
                                         g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::qualities_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /*batch*/,
                           bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    // Inline function to emplace a given quality (and its level) onto the info vector
    auto name_quality = [&info]( const std::pair<quality_id, int> &q ) {
        std::string str;
        if( q.first == qual_JACK || q.first == qual_LIFT ) {
            //~ %1$d is the numeric quality level, and %2$s is the name of the quality.
            //~ %3$d is the amount of weight the jack can lift, and %4$s is the units of that weight.
            str = string_format( _( "Level <info>%1$d %2$s</info> quality, "
                                    "rated at <info>%3$d</info> %4$s" ),
                                 q.second, q.first.obj().name,
                                 static_cast<int>( convert_weight( lifting_quality_to_mass( q.second ) ) ),
                                 weight_units() );
        } else {
            //~ %1$d is the numeric quality level, and %2$s is the name of the quality
            str = string_format( _( "Level <info>%1$d %2$s</info> quality" ),
                                 q.second, q.first.obj().name );
        }
        info.emplace_back( "QUALITIES", "", str );
    };

    // List all qualities of this item granted by its item type
    const bool has_any_qualities = !item_self.type->qualities.empty() || !item_self.type->charged_qualities.empty();
    if( parts->test( iteminfo_parts::QUALITIES ) && has_any_qualities ) {
        insert_separation_line( info );
        // List all inherent (unconditional) qualities
        // Helper to extract level-only pairs for display from item_quality maps
        const auto to_level_pairs = []( const std::map<quality_id, itype::item_quality> &qmap ) {
            std::map<quality_id, int> result;
            for( const auto &e : qmap ) {
                result[e.first] = e.second.level;
            }
            return result;
        };

        if( !item_self.type->qualities.empty() ) {
            info.emplace_back( "QUALITIES", "", _( "<bold>Has qualities</bold>:" ) );
            for( const std::pair<quality_id, int> &q : sorted_lex( to_level_pairs( item_self.type->qualities ) ) ) {
                name_quality( q );
            }
        }
        // Tools with "charged_qualities" defined may have additional qualities when charged.
        // List them, and show whether there is enough charge to use those qualities.
        if( !item_self.type->charged_qualities.empty() && ccb::domains::items::needs_charges_to_use( item_self ) ) {
            // Use ammo_sufficient() with player character to include bionic/UPS power
            const Character *const viewer = ( world != nullptr && world->primary_avatar() != nullptr )
                                            ? &world->player() : nullptr;
            if( ccb::domains::items::ammo_sufficient( item_self, viewer ) ) {
                info.emplace_back( "QUALITIES", "", _( "<good>Has enough charges</good> for qualities:" ) );
            } else if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
                info.emplace_back( "QUALITIES", "",
                                   string_format( _( "<bad>Needs to be charged with: %s</bad> for qualities:" ),
                                                  ccb::domains::items::format_consumption_requirements( item_self ) ) );
            } else {
                info.emplace_back( "QUALITIES", "",
                                   string_format( _( "<bad>Needs %d or more charges</bad> for qualities:" ),
                                                  item_self.type->charges_to_use() ) );
            }
            for( const std::pair<quality_id, int> &q : sorted_lex(
                     to_level_pairs( item_self.type->charged_qualities ) ) ) {
                name_quality( q );
            }
        }
    }

    // Accumulate and list all qualities of items contained within this item
    if( parts->test( iteminfo_parts::QUALITIES_CONTAINED ) &&
    item_self.get_contents().has_any_with( []( const item & e ) {
    return !e.type->qualities.empty();
    }, pocket_type::CONTAINER ) ) {

        info.emplace_back( "QUALITIES", "", _( "Contains items with qualities:" ) );
        std::map<quality_id, int, quality_id::LexCmp> most_quality;
        for( const item *e : item_self.get_contents().all_items_top() ) {
            for( const auto &q : e->type->qualities ) {
                auto emplace_result = most_quality.emplace( q.first, q.second.level );
                if( !emplace_result.second &&
                    most_quality.at( emplace_result.first->first ) < q.second.level ) {
                    most_quality[ q.first ] = q.second.level;
                }
            }
        }
        for( const std::pair<const quality_id, int> &q : most_quality ) {
            name_quality( q );
        }
    }
}

void ccb::domains::items::bionic_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int batch,
                        bool debug )
{
    ccb::domains::items::bionic_info( item_self, info, parts, batch, debug,
                                      g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::bionic_info( const item &item_self,  std::vector<iteminfo> &info, const iteminfo_query *parts, int /*batch*/,
                        bool /*debug*/, const ccb::sim::WorldRuntime *world )
{
    if( !ccb::domains::items::is_bionic( item_self ) ) {
        return;
    }

    insert_separation_line( info );

    // TODO: Unhide when enforcing limits
    if( options_manager::get_option<bool>( ( world != nullptr ? world->options() : nullptr ),
                                           "CBM_SLOTS_ENABLED" )
        && parts->test( iteminfo_parts::DESCRIPTION_CBM_SLOTS ) ) {
        info.emplace_back( "DESCRIPTION", list_occupied_bps( item_self.type->bionic->id,
                _( "This bionic is installed in the following body "
                   "part(s):" ) ) );
    }

    if( ccb::domains::items::is_bionic( item_self ) && item_self.has_flag( flag_NO_STERILE ) ) {
        info.emplace_back( "DESCRIPTION",
                           _( "* This bionic is <bad>not sterile</bad>, use an <info>autoclave</info> and an <info>autoclave pouch</info> to sterilize it. " ) );
    }
    insert_separation_line( info );

    const bionic_id bid = item_self.type->bionic->id;
    const std::vector<material_id> &fuels = bid->fuel_opts;
    if( !fuels.empty() ) {
        const std::string fuels_str = enumerate_as_string( fuels,
        []( const material_id & id ) {
            return "<info>" + id->name() + "</info>";
        } );

        info.emplace_back( "DESCRIPTION",
                           n_gettext( "* This bionic can produce power from the following fuel: ",
                                      "* This bionic can produce power from the following fuels: ", fuels.size() )
                           + fuels_str );
    }

    insert_separation_line( info );

    if( bid->capacity > 0_mJ ) {
        info.emplace_back( "CBM", _( "<bold>Power Capacity</bold>:" ), _( " <num> mJ" ),
                           iteminfo::no_newline,
                           static_cast<double>( units::to_millijoule( bid->capacity ) ) );
    }

    insert_separation_line( info );

    if( bid->required_bionic ) {
        info.emplace_back( "CBM", string_format(
                               _( "* This CBM requires another CBM to also be installed: %s" ),
                               bid->required_bionic->name ) );
    }
    insert_separation_line( info );

    // TODO refactor these almost identical blocks
    if( !bid->encumbrance.empty() ) {
        info.emplace_back( "DESCRIPTION", _( "<bold>Encumbrance</bold>:" ),
                           iteminfo::no_newline );
        for( const std::pair<bodypart_str_id, int> &element : sorted_lex( bid->encumbrance ) ) {
            info.emplace_back( "CBM", " " + body_part_name_as_heading( element.first.id(), 1 ),
                               " <num>", iteminfo::no_newline, element.second );
        }
    }

    if( !bid->env_protec.empty() ) {
        info.emplace_back( "DESCRIPTION",
                           _( "<bold>Environmental Protection</bold>:" ),
                           iteminfo::no_newline );
        for( const std::pair< bodypart_str_id, size_t > &element : sorted_lex( bid->env_protec ) ) {
            info.emplace_back( "CBM", " " + body_part_name_as_heading( element.first, 1 ),
                               " <num>", iteminfo::no_newline, static_cast<double>( element.second ) );
        }
    }

    for( const damage_info_order &dio : damage_info_order::get_all(
             damage_info_order::info_type::BIO ) ) {
        std::map<bodypart_str_id, float> dt_protec;
        for( const std::pair<const bodypart_str_id, resistances> &prot : bid->protec ) {
            float res = prot.second.type_resist( dio.dmg_type );
            if( res >= 0.f ) {
                dt_protec.emplace( prot.first, res );
            }
        }
        if( !dt_protec.empty() ) {
            //~ Type of protection (ex: "Bash Protection")
            std::string label = string_format( _( "<bold>%s Protection</bold>:" ),
                                               uppercase_first_letter( dio.dmg_type->name.translated() ) );
            info.emplace_back( "DESCRIPTION", label, iteminfo::no_newline );
            for( const std::pair<bodypart_str_id, float> &element : sorted_lex( dt_protec ) ) {
                info.emplace_back( "CBM", " " + body_part_name_as_heading( element.first, 1 ),
                                   " <num>", iteminfo::no_newline, element.second );
            }
        }
    }

}

namespace
{

void melee_base_stats_info( const item &item_self, Character &player_character,
                            std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    const std::string space = "  ";
    int stam = 0;
    float stam_pct = 0.0f;
    std::map<std::string, double> dps_data;

    const bool base_tohit = parts->test( iteminfo_parts::BASE_TOHIT );
    const bool base_moves = parts->test( iteminfo_parts::BASE_MOVES );
    const bool base_dps = parts->test( iteminfo_parts::BASE_DPS );
    const bool base_stamina = parts->test( iteminfo_parts::BASE_STAMINA );
    const bool base_dpstam = parts->test( iteminfo_parts::BASE_DPSTAM );

    if( base_stamina || base_dpstam ) {
        stam = ccb::domains::character::get_total_melee_stamina_cost( player_character, &item_self ) * -1;
        stam_pct = std::truncf( stam * 1000.0 / player_character.get_stamina_max() ) / 10;
    }

    if( base_dps || base_dpstam ) {
        dps_data = ccb::domains::items::dps( item_self, true, false, player_character );
    }

    if( base_tohit ) {
        info.emplace_back( "BASE", space + _( "To-hit bonus: " ), "",
                           iteminfo::show_plus, ccb::domains::items::get_to_hit( item_self ) );
    }

    if( base_moves ) {
        info.emplace_back( "BASE", _( "Base moves per attack: " ), "",
                           iteminfo::lower_is_better, ccb::domains::items::attack_time( item_self, player_character ) );
    }

    if( base_dps ) {
        info.emplace_back( "BASE", _( "Typical damage per second:" ), "" );
        std::string sep;
        for( const std::pair<const std::string, double> &dps_entry : dps_data ) {
            info.emplace_back( "BASE", sep + dps_entry.first + ": ", "",
                               iteminfo::no_newline | iteminfo::is_decimal, dps_entry.second );
            sep = space;
        }
        info.emplace_back( "BASE", "" );
    }

    if( base_stamina ) {
        info.emplace_back( "BASE", _( "<bold>Stamina use</bold>: Costs " ), "", iteminfo::no_newline );
        info.emplace_back( "BASE", ( stam_pct ? _( "about " ) : _( "less than " ) ), "",
                           iteminfo::no_newline | iteminfo::is_decimal | iteminfo::lower_is_better,
                           ( stam_pct > 0.1 ? stam_pct : 0.1 ) );
        // xgettext:no-c-format
        info.emplace_back( "BASE", _( "% stamina to swing." ), "" );
    }

    if( base_dpstam ) {
        info.emplace_back( "BASE", _( "Typical damage per stamina:" ), "" );
        std::string sep;
        for( const std::pair<const std::string, double> &dps_entry : dps_data ) {
            info.emplace_back( "BASE", sep + dps_entry.first + ": ", "",
                               iteminfo::no_newline | iteminfo::is_decimal,
                               100 * dps_entry.second / stam );
            sep = space;
        }
        info.emplace_back( "BASE", "" );
    }
}

void melee_average_damage_info( const item &item_self, Character &player_character,
                                const std::map<damage_type_id, int> &dmg_types,
                                std::vector<iteminfo> &info, const iteminfo_query *parts )
{
    const std::string space = "  ";
    ///\EFFECT_MELEE >2 allows seeing melee damage stats on weapons
    if( ( player_character.get_skill_level( skill_melee ) >= 3 &&
          ( !dmg_types.empty() || ccb::domains::items::get_to_hit( item_self ) > 0 ) ) || debug_mode ) {
        bodypart_id bp = bodypart_id( "torso" );
        damage_instance non_crit;
        ccb::domains::character::roll_all_damage( player_character, false, non_crit, true, item_self,
                attack_vector_id::NULL_ID(), sub_bodypart_str_id::NULL_ID(), nullptr, bp );
        damage_instance crit;
        ccb::domains::character::roll_all_damage( player_character, true, crit, true, item_self,
                attack_vector_id::NULL_ID(), sub_bodypart_str_id::NULL_ID(), nullptr, bp );
        const int attack_cost = player_character.attack_speed( item_self );
        insert_separation_line( info );
        if( parts->test( iteminfo_parts::DESCRIPTION_MELEEDMG ) ) {
            info.emplace_back( "DESCRIPTION", _( "<bold>Average melee damage</bold>:" ) );
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_MELEEDMG_CRIT ) ) {
            info.emplace_back( "DESCRIPTION",
                               string_format( _( "Critical hit chance <neutral>%d%% - %d%%</neutral>" ),
                                              static_cast<int>( ccb::domains::character::crit_chance( player_character, 0, 100, item_self ) *
                                                      100 ),
                                              static_cast<int>( ccb::domains::character::crit_chance( player_character, 100, 0, item_self ) *
                                                      100 ) ) );
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_MELEEDMG_TYPES ) ) {
            for( const damage_info_order &dio : damage_info_order::get_all(
                     damage_info_order::info_type::MELEE ) ) {
                if( non_crit.type_damage( dio.dmg_type ) > 0 || crit.type_damage( dio.dmg_type ) > 0 ) {
                    info.emplace_back( "BASE", string_format( _( "%s: " ),
                                       uppercase_first_letter( dio.dmg_type->name.translated() ) ),
                                       "<num>", iteminfo::no_newline, non_crit.type_damage( dio.dmg_type ) );
                    //~ Label used in the melee damage section in the item info screen (ex: "  Critical bash: ")
                    //~ %1$s = a prepended space, %2$s = the name of the damage type (bash, cut, pierce, etc.)
                    info.emplace_back( "BASE", string_format( _( "%1$sCritical %2$s: " ), space,
                                       dio.dmg_type->name.translated() ),
                                       "<num>", iteminfo::no_flags, crit.type_damage( dio.dmg_type ) );
                }
            }
        }
        if( parts->test( iteminfo_parts::DESCRIPTION_MELEEDMG_MOVES ) ) {
            info.emplace_back( "BASE", _( "Adjusted moves per attack: " ), "<num>",
                               iteminfo::lower_is_better, attack_cost );
        }
        insert_separation_line( info );
    } else if( player_character.get_skill_level( skill_melee ) < 3 &&
               ( !dmg_types.empty() || ccb::domains::items::get_to_hit( item_self ) > 0 ) ) {
        insert_separation_line( info );
        if( parts->test( iteminfo_parts::DESCRIPTION_MELEEDMG ) ) {
            info.emplace_back( "DESCRIPTION", _( "<bold>Average melee damage</bold>:" ) );
            info.emplace_back( "BASE",
                               _( "You don't know enough about fighting to know how effectively you could use this." ) );
        }
    }
}

} // namespace

void ccb::domains::items::melee_combat_info( const item &item_self, std::vector<iteminfo> &info,
        const iteminfo_query *parts, int batch, bool debug )
{
    ccb::domains::items::melee_combat_info( item_self, info, parts, batch, debug,
                                            g != nullptr ? &g->runtime() : nullptr ); // WAVE2-CROSS-SHARD
}

void ccb::domains::items::melee_combat_info( const item &item_self, std::vector<iteminfo> &info,
        const iteminfo_query *parts, int /*batch*/, bool /*debug*/,
        const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr || world->primary_avatar() == nullptr ) {
        return;
    }
    const std::string space = "  ";

    std::map<damage_type_id, int> dmg_types;
    for( const damage_type &dt : damage_type::get_all() ) {
        int val = ccb::domains::items::damage_melee( item_self, dt.id );
        if( val ) {
            dmg_types.emplace( dt.id, val );
        }
    }

    Character &player_character = world->player();
    if( parts->test( iteminfo_parts::BASE_DAMAGE ) ) {
        insert_separation_line( info );
        std::string sep;
        if( !dmg_types.empty() ) {
            info.emplace_back( "BASE", _( "<bold>Melee damage</bold>: " ), "", iteminfo::no_newline );
        }
        for( const auto &dmg_type : dmg_types ) {
            info.emplace_back( "BASE", sep + uppercase_first_letter( dmg_type.first->name.translated() ) + ": ",
                               "", iteminfo::no_newline, dmg_type.second );
            sep = space;
        }
    }

    if( !dmg_types.empty() ) {
        melee_base_stats_info( item_self, player_character, info, parts );
    }

    if( parts->test( iteminfo_parts::DESCRIPTION_TECHNIQUES ) ) {
        std::set<matec_id> all_techniques = item_self.type->techniques;
        all_techniques.insert( item_self.tags_state().techniques.begin(),
                               item_self.tags_state().techniques.end() );

        if( !all_techniques.empty() ) {
            const std::vector<matec_id> all_tec_sorted = sorted_lex( all_techniques );
            insert_separation_line( info );
            info.emplace_back( "DESCRIPTION", _( "<bold>Techniques when wielded</bold>: " ) +
            enumerate_as_string( all_tec_sorted, []( const matec_id & tid ) {
                return string_format( "<stat>%s</stat>: <info>%s</info> <info>%s</info>", tid.obj().name,
                                      tid.obj().description, _( tid.obj().condition_desc ) );
            } ) );
        }
    }

    // display which martial arts styles character can use with this weapon
    if( parts->test( iteminfo_parts::DESCRIPTION_APPLICABLEMARTIALARTS ) ) {
        const std::string valid_styles =
            player_character.progression().martial_arts_data->enumerate_known_styles( item_self.typeId() );
        if( !valid_styles.empty() ) {
            insert_separation_line( info );
            info.emplace_back( "DESCRIPTION",
                               _( "You know how to use this with these martial arts "
                                  "styles: " ) + valid_styles );
        }
    }

    if( !item_self.is_gunmod() && item_self.has_flag( flag_REACH_ATTACK ) &&
        parts->test( iteminfo_parts::DESCRIPTION_GUNMOD_ADDREACHATTACK ) ) {
        insert_separation_line( info );
        if( item_self.has_flag( flag_REACH3 ) ) {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item can be used to make <stat>long reach "
                                  "attacks</stat>." ) );
        } else {
            info.emplace_back( "DESCRIPTION",
                               _( "* This item can be used to make <stat>reach "
                                  "attacks</stat>." ) );
        }
    }

    melee_average_damage_info( item_self, player_character, dmg_types, info, parts );
}


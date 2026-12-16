#include <algorithm>
#include <cstddef>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/effect.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/game/worldfactory.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/overmap.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"

namespace
{

const efftype_id effect_pet( "pet" );
const mongroup_id GROUP_ZOMBIE( "GROUP_ZOMBIE" );

float lines_for_msg( std::string_view msg )
{
    if( msg.empty() ) {
        return 0.0f;
    }
    return 1.0f + static_cast<float>( std::count( msg.begin(), msg.end(), '\n' ) );
}

std::string format_wish_effect_description( const effect &eff )
{
    const effect_type &efft = *eff.get_effect_type();
    std::ostringstream descstr;

    if( eff.get_effect_type()->use_name_ints() ) {
        descstr << eff.disp_name() << '\n';
    }

    descstr << _( "Current intensity: " ) << eff.get_intensity();
    descstr << _( " Max intensity: " ) << eff.get_max_intensity() << '\n';

    descstr << _( "Intensity threshold: " );
    descstr << colorize( std::to_string( to_seconds<int>( efft.intensity_duration() ) ), c_yellow );
    descstr << "s | ";

    descstr << _( "Max: " );
    int max_duration = to_seconds<int>( eff.get_max_duration() );
    descstr << colorize( std::to_string( max_duration ), c_yellow ) << "s\n";

    if( eff.get_effect_type()->use_desc_ints( false ) ) {
        descstr << eff.disp_desc( false, calendar::turn ) << '\n';
    }
    const std::string origin = eff.disp_mod_source_info(
                                   g != nullptr && g->runtime().worlds() != nullptr ?
                                   &g->runtime().worlds()->get_mod_manager() : nullptr );
    if( !origin.empty() ) {
        descstr << origin << '\n';
    }

    return descstr.str();
}

void rebuild_wisheffect_menu( Creature &p, const bodypart_str_id &bp,
                              std::vector<effect> &effects, uilist &efmenu,
                              bool &only_active, int offset )
{
    effects.clear();
    efmenu.entries.clear();
    efmenu.title = string_format( _( "Debug Effects Menu: %s" ), bp->id.str() );
    efmenu.addentry( 0, true, 'a', _( "Show only active" ) );
    efmenu.addentry( 1, true, 'b', _( "Change body part" ) );
    only_active = false;

    for( const std::pair<const efftype_id, effect_type> &eff : get_effect_types() ) {
        const effect &plyeff = p.get_effect( eff.first, bp );
        if( plyeff.is_null() ) {
            effects.emplace_back( &*eff.first );
        } else {
            effects.emplace_back( plyeff );
        }
    }

    std::sort( effects.begin(), effects.end(), []( const effect & effA, const effect & effB ) {
        return localized_compare( effA.get_id().str(), effB.get_id().str() );
    } );

    const size_t effect_size = effects.size();
    for( size_t i = 0; i < effect_size; ++i ) {
        const effect &eff = effects[i];
        uilist_entry entry{ static_cast<int>( i + offset ), true, -2, eff.get_id().str() };

        int duration = to_seconds<int>( eff.get_duration() );
        if( duration ) {
            entry.ctxt = colorize( std::to_string( duration ), c_white );
            if( eff.is_permanent() ) {
                entry.ctxt += colorize( " PERMANENT", c_white );
            }
        }

        entry.desc = format_wish_effect_description( eff );
        efmenu.entries.emplace_back( entry );
    }
}

void toggle_active_wisheffects( const std::vector<effect> &effects, uilist &efmenu,
                                bool &only_active, int offset )
{
    only_active = !only_active;
    for( uilist_entry &entry : efmenu.entries ) {
        if( !only_active ) {
            entry.enabled = true;
            continue;
        }
        if( entry.retval >= offset ) {
            const int duration = to_seconds<int>( effects[entry.retval - offset].get_duration() );
            entry.enabled = duration > 0 || entry.retval < offset;
        }
    }
}

void choose_wisheffect_bodypart( const Creature &p, bodypart_str_id &effectbp )
{
    uilist bpmenu;
    bpmenu.title = _( "Choose bodypart" );
    bpmenu.addentry( 0, true, 'a', bodypart_str_id::NULL_ID()->id.str() );

    const std::vector<bodypart_id> &bodyparts = p.get_all_body_parts();
    const size_t bodyparts_size = bodyparts.size();
    for( int i = 0; i < static_cast<int>( bodyparts_size ); ++i ) {
        bpmenu.addentry( i + 1, true, -1, bodyparts[i]->id.str() );
    }

    bpmenu.query();
    if( bpmenu.ret == 0 ) {
        effectbp = bodypart_str_id::NULL_ID();
    } else if( bpmenu.ret > 0 ) {
        effectbp = bodyparts[bpmenu.ret - 1]->id;
    }
}

void edit_wisheffect_entry( Creature &p, const bodypart_str_id &effectbp, bool only_active,
                            uilist_entry &entry, effect &eff )
{
    int duration = to_seconds<int>( eff.get_duration() );
    query_int( duration, true, _( "Set duration to?  (seconds)" ) );
    if( duration < 0 ) {
        return;
    }

    bool permanent = false;
    if( duration ) {
        permanent = query_yn( _( "Permanent?" ) );
    }

    p.remove_effect( eff.get_id(), effectbp );
    bool invalid_effect = false;
    if( duration > 0 ) {
        p.add_effect( eff.get_id(), time_duration::from_seconds( duration ), effectbp, permanent );
        // Some effects like bandages on a limb like foot_l
        // cause a segmentation fault, check if it was applied first
        const effect &new_effect = p.get_effect( eff.get_id(), effectbp );
        if( !new_effect.is_null() ) {
            eff = new_effect;
        } else {
            invalid_effect = true;
        }
    } else {
        eff.set_duration( 0_seconds );
        if( only_active ) {
            entry.enabled = false;
        }
    }

    entry.ctxt.clear();
    entry.desc.clear();

    if( invalid_effect ) {
        entry.ctxt += colorize( _( "INVALID ON THIS LIMB" ), c_red );
        entry.desc += colorize( _( "This effect can not be applied on this limb" ), c_red );
        entry.desc += '\n';
    } else {
        int cur_duration = to_seconds<int>( p.get_effect_dur( eff.get_id(), effectbp ) );
        if( cur_duration ) {
            entry.ctxt = colorize( std::to_string( cur_duration ), c_yellow );
            if( eff.is_permanent() ) {
                entry.ctxt += colorize( _( " PERMANENT" ), c_yellow );
            }
        }
    }

    entry.desc += format_wish_effect_description( eff );
}

class wish_monster_callback: public uilist_callback
{
    public:
        cataimgui::scroll desc_scroll = cataimgui::scroll::none;
        // last menu entry
        int lastent;
        // feedback message
        std::string msg;
        // spawn friendly critter?
        bool friendly;
        bool hallucination;
        // Number of monsters to spawn.
        int group;
        // scrap critter for monster::print_info
        monster tmp;
        const std::vector<const mtype *> &mtypes;

        explicit wish_monster_callback( const std::vector<const mtype *> &mtypes )
            : mtypes( mtypes ) {
            friendly = false;
            hallucination = false;
            group = 0;
            lastent = -2;
        }

        bool key( const input_context &ctxt, const input_event &event, int /*entnum*/,
                  uilist * /*menu*/ ) override {
            const std::string &action = ctxt.input_to_action( event );
            if( action == "SCROLL_DESC_UP" ) {
                desc_scroll = cataimgui::scroll::page_up;
                return true;
            }
            if( action == "SCROLL_DESC_DOWN" ) {
                desc_scroll = cataimgui::scroll::page_down;
                return true;
            }
            if( event.get_first_input() == 'f' ) {
                friendly = !friendly;
                // Force tmp monster regen
                lastent = -2;
                // Tell menu we handled keypress
                return true;
            }
            if( event.get_first_input() == 'i' ) {
                group++;
                return true;
            }
            if( event.get_first_input() == 'h' ) {
                hallucination = !hallucination;
                return true;
            }
            if( event.get_first_input() == 'd' && group != 0 ) {
                group--;
                return true;
            }
            return false;
        }

        float desired_extra_space_right() override {
            return std::min( ImGui::GetMainViewport()->Size.x / 2.0f,
                             std::max( TERMX / 2, TERMX - 50 ) * ImGui::CalcTextSize( "X" ).x );
        }

        void refresh( uilist *menu ) override {
            const int entnum = menu->previewing;
            const bool valid_entnum = entnum >= 0 && static_cast<size_t>( entnum ) < mtypes.size();
            if( entnum != lastent ) {
                lastent = entnum;
                if( valid_entnum ) {
                    tmp = monster( mtypes[ entnum ]->id );
                    if( friendly ) {
                        tmp.friendly = -1;
                    }
                } else {
                    tmp = monster();
                }
            }

            ImGui::TableSetColumnIndex( 2 );
            ImVec2 info_size = ImGui::GetContentRegionAvail();
            // 1 line for ctxt + 0 to 2 lines for msg
            info_size.y -= ( 1.0f + lines_for_msg( msg ) ) * ImGui::GetTextLineHeightWithSpacing();
            if( ImGui::BeginChild( "monster info", info_size ) && valid_entnum ) {
                cataimgui::set_scroll( desc_scroll );
                std::string header = string_format( "#%d: %s (%d)%s", entnum, tmp.type->id.c_str(), group,
                                                    hallucination ? _( " (hallucination)" ) : "" );
                ImGui::SetCursorPosX( ( ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(
                                            header.c_str() ).x ) * 0.5f );
                ImGui::TextColored( c_cyan, "%s", header.c_str() );

                // show debug info
                restore_on_out_of_scope<bool> restore_debugmode( debug_mode );
                debug_mode = true;
                tmp.print_info_imgui();
            }
            ImGui::EndChild();
            if( !msg.empty() ) {
                ImGui::TextColored( c_green, "%s", msg.c_str() );
            }
            input_context ctxt( menu->input_category, keyboard_mode::keycode );

            cataimgui::TextKeybinding( ctxt, "UILIST.FILTER", _( "Find" ),
                                       menu->filtering && ( !menu->filter.empty() ) );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "f", _( "Friendly" ), friendly );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "h", _( "Hallucination" ), hallucination );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "i", _( "Increase Group" ), false );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "d", _( "Decrease Group" ), false );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "UILIST.QUIT", _( "Quit" ), false );
        }

        ~wish_monster_callback() override = default;
};

void setup_wishmonster( uilist &pick_a_monster, std::vector<const mtype *> &mtypes )
{
    pick_a_monster.desired_bounds = { -1.0, -1.0, 1.0, 1.0 };
    pick_a_monster.selected = uistate.wishmonster_selected;
    int i = 0;
    for( const mtype &montype : MonsterGenerator::generator().get_all_mtypes() ) {
        pick_a_monster.addentry( i, true, 0, montype.nname() );
        pick_a_monster.entries[i].extratxt.txt = montype.sym;
        pick_a_monster.entries[i].extratxt.color = montype.color;
        pick_a_monster.entries[i].extratxt.left = 1;
        ++i;
        mtypes.push_back( &montype );
    }
}

int spawn_wish_monsters( const mtype_id &mon_type, const tripoint_bub_ms &spawn,
                         const wish_monster_callback &cb )
{
    int num_spawned = 0;
    for( const tripoint_bub_ms &destination : closest_points_first( spawn, cb.group ) ) {
        monster *const mon = g->place_critter_at( mon_type, destination );
        if( !mon ) {
            continue;
        }
        if( cb.friendly ) {
            mon->friendly = -1;
            mon->add_effect( effect_pet, 1_turns, true );
        }
        if( cb.hallucination ) {
            mon->hallucination = true;
        }
        ++num_spawned;
    }
    return num_spawned;
}

} // namespace

void debug_menu::wisheffect( Creature &p )
{
    static bodypart_str_id effectbp = bodypart_str_id::NULL_ID();
    std::vector<effect> effects;
    uilist efmenu;
    efmenu.desc_enabled = true;
    const int offset = 2;
    bool only_active = false;

    effects.reserve( get_effect_types().size() );
    rebuild_wisheffect_menu( p, effectbp, effects, efmenu, only_active, offset );

    do {
        efmenu.query();
        if( efmenu.ret == 0 ) {
            toggle_active_wisheffects( effects, efmenu, only_active, offset );
        } else if( efmenu.ret == 1 ) {
            choose_wisheffect_bodypart( p, effectbp );
            rebuild_wisheffect_menu( p, effectbp, effects, efmenu, only_active, offset );
        } else if( efmenu.ret > offset - 1 ) {
            edit_wisheffect_entry( p, effectbp, only_active, efmenu.entries[efmenu.ret],
                                   effects[efmenu.ret - offset] );
        }
    } while( efmenu.ret != UILIST_CANCEL );
}

void debug_menu::wishmonstergroup( tripoint_abs_omt &loc )
{
    bool population_group = query_yn(
                                _( "Is this a population-based horde, based on an existing monster group?  Select \"No\" to manually assign monsters." ) );
    mongroup new_group;
    // Just in case, we manually set some values
    new_group.abs_pos = project_to<coords::sm>( loc );
    new_group.target = new_group.abs_pos.xy();
    new_group.population = 1; // overwritten if population_group
    new_group.horde = true;
    new_group.type = GROUP_ZOMBIE; // overwritten if population_group
    if( population_group ) {
        uilist type_selection;
        std::vector<mongroup_id> possible_groups;
        int i = 0;
        for( auto &group_pair : MonsterGroupManager::Get_all_Groups() ) {
            possible_groups.emplace_back( group_pair.first );
            type_selection.addentry( i, true, -1, group_pair.first.c_str() );
            i++;
        }
        type_selection.query();
        int &selected = type_selection.ret;
        if( selected < 0 || static_cast<size_t>( selected ) >= possible_groups.size() ) {
            return;
        }
        const mongroup_id selected_group( possible_groups[selected] );
        new_group.type = selected_group;
        int new_value = new_group.population; // default value if query declined
        query_int( new_value, true, _( "Set population to what value?" ) );
        new_group.population = new_value;
        overmap &there = overmap_buffer.get( project_to<coords::om>( loc ).xy() );
        there.debug_force_add_group( new_group );
        return; // Don't go to adding individual monsters, they'll override the values we just set
    }

    wishmonstergroup_mon_selection( new_group );
    overmap &there = overmap_buffer.get( project_to<coords::om>( loc ).xy() );
    there.debug_force_add_group( new_group );
}

void debug_menu::wishmonstergroup_mon_selection( mongroup &group )
{
    std::vector<const mtype *> mtypes;
    uilist new_mon_selection;
    setup_wishmonster( new_mon_selection, mtypes );
    wish_monster_callback cb( mtypes );
    new_mon_selection.callback = &cb;
    new_mon_selection.query();
    int &selected = new_mon_selection.ret;
    if( selected < 0 || static_cast<size_t>( selected ) >= mtypes.size() ) {
        return;
    }
    const mtype_id &mon_type = mtypes[ selected ]->id;
    for( int i = 0; i < cb.group; i++ ) {
        monster new_mon( mon_type );
        if( cb.friendly ) {
            new_mon.friendly = -1;
            new_mon.add_effect( effect_pet, 1_turns, true );
        }
        if( cb.hallucination ) {
            new_mon.hallucination = true;
        }
        group.monsters.emplace_back( new_mon );
    }
}

void debug_menu::wishmonster( const std::optional<tripoint_bub_ms> &p )
{
    std::vector<const mtype *> mtypes;

    uilist wmenu;
    wmenu.input_category = "WISH_ITEM";
    wmenu.additional_actions = {
        { "SCROLL_DESC_UP", translation() },
        { "SCROLL_DESC_DOWN", translation() },
    };
    setup_wishmonster( wmenu, mtypes );
    wish_monster_callback cb( mtypes );
    wmenu.callback = &cb;

    do {
        wmenu.query();
        if( wmenu.ret < 0 ) {
            continue;
        }
        const mtype_id &mon_type = mtypes[ wmenu.ret ]->id;
        if( std::optional<tripoint_bub_ms> spawn = p.has_value() ? p : g->look_around() ) {
            const int num_spawned = spawn_wish_monsters( mon_type, *spawn, cb );
            input_context ctxt( wmenu.input_category, keyboard_mode::keycode );
            cb.msg = string_format( _( "Spawned %d monsters, choose another or [%s] to quit." ),
                                    num_spawned, ctxt.get_desc( "UILIST.QUIT" ) );
            if( num_spawned == 0 ) {
                cb.msg += _( "\nTarget location is not suitable for placing this kind of monster.  Choose a different target or [i]ncrease the groups size." );
            }
            uistate.wishmonster_selected = wmenu.selected;
        }
    } while( wmenu.ret >= 0 );
}

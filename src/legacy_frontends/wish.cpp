#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/mutation.h"
#include "domains/character/pimpl.h"
#include "domains/character/proficiency.h"
#include "domains/character/skill.h"
#include "domains/items/item_factory.h"
#include "domains/items/itype.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "imgui/imgui.h"
#include "item.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/uistate.h"

namespace
{

float lines_for_msg( std::string_view msg )
{
    if( msg.empty() ) {
        return 0.0f;
    }
    return 1.0f + static_cast<float>( std::count( msg.begin(), msg.end(), '\n' ) );
}

class wish_mutate_callback: public uilist_callback
{
    public:
        cataimgui::scroll desc_scroll = cataimgui::scroll::none;
        // Last menu entry
        int lastlen = 0;
        // Feedback message
        std::string msg;
        bool started = false;
        bool only_active = false;
        std::vector<trait_id> vTraits;
        std::map<trait_id, bool> pTraits;
        Character *you = nullptr;

        nc_color mcolor( const trait_id &m ) {
            if( pTraits[ m ] ) {
                return c_green;
            }
            return c_white;
        }

        template<typename T>
        void ValueRow( const char *key, const std::vector<T> &list ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( key );
            ImGui::TableNextColumn();
            for( const auto &value : list ) {
                auto color = mcolor( value );
                ImGui::TextColored( color, "%s", value->name() );
            }
            ImGui::NewLine();
        }

        void ValueRow( const char *key, const std::vector<string_id<mutation_branch>> &list ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( key );
            ImGui::TableNextColumn();
            for( const auto &value : list ) {
                nc_color color = mcolor( value );
                ImGui::TextColored( color, "%s", value->name().c_str() );
            }
            ImGui::NewLine();
        }

        void ValueRow( const char *key, const std::vector<mutation_category_id> &list ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( key );
            ImGui::TableNextColumn();
            for( const auto &value : list ) {
                ImGui::TextColored( c_light_gray, "%s", value.c_str() );
            }
            ImGui::NewLine();
        }

        void ValueRow( const char *key, const std::set<std::string> &list ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( key );
            ImGui::TableNextColumn();
            for( const auto &value : list ) {
                ImGui::TextColored( c_light_gray, "%s", value.c_str() );
            }
            ImGui::NewLine();
        }

        void ValueRow( const char *key, const char *value ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted( key );
            ImGui::TableNextColumn();
            ImGui::TextColored( c_light_gray, "%s", value );
        }

        wish_mutate_callback() = default;

        bool key( const input_context &ctxt, const input_event &event, int entnum,
                  uilist *menu ) override {
            const std::string &action = ctxt.input_to_action( event );
            if( action == "SCROLL_DESC_UP" ) {
                desc_scroll = cataimgui::scroll::page_up;
                return true;
            }
            if( action == "SCROLL_DESC_DOWN" ) {
                desc_scroll = cataimgui::scroll::page_down;
                return true;
            }
            if( event.get_first_input() == 't' && you->has_trait( vTraits[ entnum ] ) ) {
                if( !you->has_base_trait( vTraits[ entnum ] ) ) {
                    you->unset_mutation( vTraits[ entnum ] );
                }
                you->toggle_trait( vTraits[ entnum ] );
                you->set_mutation( vTraits[ entnum ] );

                menu->entries[ entnum ].text_color = you->has_trait( vTraits[ entnum ] ) ? c_green :
                                                     menu->text_color;
                menu->entries[ entnum ].extratxt.txt = you->has_base_trait( vTraits[ entnum ] ) ? "T" : "";
                return true;
            }
            if( event.get_first_input() == 'a' ) {
                only_active = !only_active;
                for( size_t i = 0; i < vTraits.size(); i++ ) {
                    if( !you->has_trait( vTraits[ i ] ) ) {
                        menu->entries[ i ].enabled = !only_active;
                    }
                }
                return true;
            }
            return false;
        }

        float desired_extra_space_right() override {
            return std::min( ImGui::GetMainViewport()->Size.x / 2.0f,
                             std::max( TERMX / 2, TERMX - 50 ) * ImGui::CalcTextSize( "X" ).x );
        }

        void refresh( uilist *menu ) override {
            if( !started ) {
                started = true;
                for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
                    vTraits.push_back( traits_iter.id );
                    pTraits[traits_iter.id] = you->has_trait( traits_iter.id );
                }
            }

            ImGui::TableSetColumnIndex( 2 );

            ImVec2 info_size = ImGui::GetContentRegionAvail();
            // 1 line for ctxt + 0 to 1 line for msg
            info_size.y -= ( 1.0f + lines_for_msg( msg ) ) * ImGui::GetTextLineHeightWithSpacing();
            if( ImGui::BeginChild( "mutation info", info_size )
                && menu->previewing >= 0 && static_cast<size_t>( menu->previewing ) < vTraits.size()
              ) {
                cataimgui::set_scroll( desc_scroll );
                const mutation_branch &mdata = vTraits[menu->previewing].obj();

                ImGui::TextUnformatted( mdata.valid ? _( "Valid" ) : _( "Nonvalid" ) );
                ImGui::NewLine();

                if( ImGui::BeginTable( "props", 2 ) ) {
                    ImGui::TableSetupColumn( "key" );
                    ImGui::TableSetupColumn( "value" );
                    ValueRow( _( "Id:" ), mdata.id.c_str() );
                    ValueRow( _( "Prereqs:" ), mdata.prereqs );
                    if( !mdata.prereqs2.empty() ) {
                        ValueRow( _( "Prereqs, 2d:" ), mdata.prereqs2 );
                    }
                    if( !mdata.threshreq.empty() ) {
                        ValueRow( _( "Thresholds required:" ), mdata.threshreq );
                    }
                    if( !mdata.cancels.empty() ) {
                        ValueRow( _( "Cancels:" ), mdata.cancels );
                    }
                    if( !mdata.replacements.empty() ) {
                        ValueRow( _( "Becomes:" ), mdata.replacements );
                    }
                    if( !mdata.additions.empty() ) {
                        ValueRow( _( "Add-ons:" ), mdata.additions );
                    }
                    if( !mdata.types.empty() ) {
                        ValueRow( _( "Type:" ), mdata.types );
                    }
                    if( !mdata.category.empty() ) {
                        ValueRow( _( "Category:" ), mdata.category );
                    }
                    ImGui::EndTable();
                }
                ImGui::NewLine();

                //~ pts: points, vis: visibility, ugly: ugliness
                ImGui::Text( _( "pts: %d vis: %d ugly: %d" ),
                             mdata.points,
                             mdata.visibility,
                             mdata.ugliness );
                ImGui::NewLine();
                ImGui::TextWrapped( "%s", you->mutation_desc( mdata.id ).c_str() );
            }
            ImGui::EndChild();
            if( !msg.empty() ) {
                ImGui::TextColored( c_green, "%s", msg.c_str() );
            }
            input_context ctxt( menu->input_category, keyboard_mode::keycode );

            cataimgui::TextKeybinding( ctxt, "UILIST.FILTER", _( "Find" ),
                                       menu->filtering && ( !menu->filter.empty() ) );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "t", _( "Toggle base trait" ), false );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "a", _( "Show active traits" ), only_active );
            cataimgui::TextListSeparator();
            cataimgui::TextKeybinding( ctxt, "UILIST.QUIT", _( "Quit" ), false );
        }

        ~wish_mutate_callback() override = default;
};

int apply_wish_mutation( Character *you, const trait_id &mstr )
{
    int rc = 0;
    const mutation_branch &mdata = mstr.obj();
    if( mdata.threshold || mdata.profession ) {
        if( ccb::domains::character::has_permanent_trait( *you,  mstr ) ) {
            do {
                ccb::domains::character::remove_mutation( *you, mstr );
                rc++;
            } while( ccb::domains::character::has_permanent_trait( *you,  mstr ) && rc < 10 );
            return rc;
        }
        do {
            you->set_mutation( mstr );
            rc++;
        } while( !ccb::domains::character::has_permanent_trait( *you,  mstr ) && rc < 10 );
        return rc;
    }
    if( ccb::domains::character::has_permanent_trait( *you,  mstr ) ) {
        do {
            ccb::domains::character::remove_mutation( *you, mstr );
            rc++;
        } while( ccb::domains::character::has_permanent_trait( *you,  mstr ) && rc < 10 );
        return rc;
    }
    do {
        you->mutate_towards( mstr );
        rc++;
    } while( !ccb::domains::character::has_permanent_trait( *you,  mstr ) && rc < 10 );
    return rc;
}

void refresh_wishmutate_entries( Character *you, uilist &wmenu, wish_mutate_callback &cb )
{
    for( size_t i = 0; i < cb.vTraits.size(); i++ ) {
        uilist_entry &entry = wmenu.entries[ i ];
        const trait_id &trait = cb.vTraits[ i ];
        entry.extratxt.txt.clear();
        if( you->has_trait( trait ) ) {
            entry.txt = string_format( _( "%s (active)" ), trait->name() );
            entry.enabled = true;
            entry.text_color = c_green;
            cb.pTraits[ trait ] = true;
            if( you->has_base_trait( trait ) ) {
                entry.extratxt.txt = "T";
            }
        } else {
            entry.txt = trait->name();
            entry.enabled = entry.enabled ? true : !cb.only_active;
            entry.text_color = wmenu.text_color;
            cb.pTraits[ trait ] = false;
        }
    }
}

void install_wish_bionic( Character *you, const std::vector<const itype *> &cbm_items )
{
    uilist scbms;
    for( size_t i = 0; i < cbm_items.size(); i++ ) {
        bool enabled = !you->has_bionic( cbm_items[i]->bionic->id );
        scbms.addentry( i, enabled, MENU_AUTOASSIGN, "%s", cbm_items[i]->nname( 1 ) );
    }
    scbms.query();
    if( scbms.ret < 0 ) {
        return;
    }
    const itype &cbm = *cbm_items[scbms.ret];
    const bionic_id &bio = cbm.bionic->id;
    constexpr int difficulty = 0;
    constexpr int success = 1;
    constexpr int level = 99;

    bionic_uid upbio_uid = 0;
    if( std::optional<bionic *> upbio = you->find_bionic_by_type( bio->upgraded_bionic ) ) {
        upbio_uid = ( *upbio )->get_uid();
    }

    ccb::domains::character::perform_install( *you,  bio, upbio_uid, difficulty, success, level, "NOT_MED",
                          bio->canceled_mutations,
                          you->pos_bub(), std::nullopt );
}

bool uninstall_wish_bionic( Character *you )
{
    const bionic_collection &installed_bionics = *you->body_state().my_bionics;
    std::vector<std::string> bionic_names;
    std::vector<const bionic *> bionics;
    for( const bionic &bio : installed_bionics ) {
        if( item::type_is_defined( bio.info().itype() ) ) {
            bionic_names.emplace_back( bio.info().name.translated() );
            bionics.push_back( &bio );
        }
    }
    int bionic_index = uilist( _( "Choose bionic to uninstall" ), bionic_names );
    if( bionic_index < 0 ) {
        return false;
    }

    you->remove_bionic( *bionics[bionic_index] );
    return true;
}

int get_wish_skill_level( const Character *you, const Skill &skill, bool change_theory )
{
    return change_theory ?
           you->get_knowledge_level( skill.ident() ) : you->get_skill_level( skill.ident() );
}

void set_wish_skill_level( Character *you, const Skill &skill, int level, bool change_theory )
{
    if( change_theory ) {
        you->set_knowledge_level( skill.ident(), level );
    } else {
        you->set_skill_level( skill.ident(), level );
    }
}

void alter_all_wish_skills( Character *you, bool change_theory,
                            const std::vector<const Skill *> &sorted_skills,
                            const std::vector<int> &origskills, uilist &skmenu, int skoffset )
{
    const int ret = uilist( _( "Alter all skill values" ), {
        _( "Add 3" ), _( "Add 1" ),
        _( "Subtract 1" ), _( "Subtract 3" ), _( "Set to 0" ),
        _( "Set to 5" ), _( "Set to 10" ), _( "(Reset changes)" )
    } );
    if( ret < 0 ) {
        return;
    }
    int skmod = 0;
    int skset = -1;
    if( ret < 4 ) {
        skmod = 3 - ret * 2;
    } else if( ret < 7 ) {
        skset = ( ret - 4 ) * 5;
    }
    for( size_t skill_id = 0; skill_id < sorted_skills.size(); skill_id++ ) {
        const Skill &skill = *sorted_skills[skill_id];
        int changeto = skmod != 0 ? get_wish_skill_level( you, skill, change_theory ) + skmod :
                       skset != -1 ? skset : origskills[skill_id];

        set_wish_skill_level( you, skill, std::max( 0, changeto ), change_theory );
        const int updated_level = get_wish_skill_level( you, skill, change_theory );
        skmenu.entries[skill_id + skoffset].txt = string_format( _( "@ %d: %s  " ),
                updated_level, skill.name() );
        you->get_skill_level_object( skill.ident() ).practice( calendar::turn );
        skmenu.entries[skill_id + skoffset].text_color =
            updated_level == origskills[skill_id] ? skmenu.text_color : c_yellow;
    }
}

void toggle_all_wish_proficiencies( Character *you,
                                    std::vector<std::pair<proficiency_id, bool>> &sorted_profs,
                                    uilist &prmenu, int proffset, bool &know_all )
{
    if( know_all ) {
        for( size_t i = 0; i < sorted_profs.size(); ++i ) {
            std::pair<proficiency_id, bool> &cur = sorted_profs[i];
            cur.second = false;
            prmenu.entries[i + proffset].txt = string_format( "%s", cur.first->name() );
            prmenu.entries[i + proffset].text_color = prmenu.text_color;
            ccb::domains::character::lose_proficiency( *you,  cur.first, true );
        }
        know_all = false;
        return;
    }
    for( size_t i = 0; i < sorted_profs.size(); ++i ) {
        std::pair<proficiency_id, bool> &cur = sorted_profs[i];
        if( !cur.second ) {
            cur.second = true;
            prmenu.entries[i + proffset].txt = string_format( _( "(known) %s" ), cur.first->name() );
            prmenu.entries[i + proffset].text_color = c_yellow;
            you->add_proficiency( cur.first, true );
        }
    }
    know_all = true;
}

} // namespace

void debug_menu::wishmutate( Character *you )
{
    uilist wmenu;
    wmenu.input_category = "WISH_ITEM";
    wmenu.additional_actions = {
        { "SCROLL_DESC_UP", translation() },
        { "SCROLL_DESC_DOWN", translation() },
    };
    int c = 0;

    for( const mutation_branch &traits_iter : mutation_branch::get_all() ) {
        wmenu.addentry( -1, true, -2, traits_iter.name() );
        wmenu.entries[ c ].extratxt.left = 1;
        wmenu.entries[ c ].extratxt.txt.clear();
        wmenu.entries[ c ].extratxt.color = c_light_green;
        if( you->has_trait( traits_iter.id ) ) {
            wmenu.entries[ c ].txt = string_format( _( "%s (active)" ), traits_iter.name() );
            wmenu.entries[ c ].text_color = c_green;
            if( you->has_base_trait( traits_iter.id ) ) {
                wmenu.entries[ c ].extratxt.txt = "T";
            }
        } else {
            wmenu.entries[ c ].txt = traits_iter.name();
        }
        c++;
    }
    wmenu.desired_bounds = { -1.0, -1.0, 1.0, 1.0 };
    wmenu.selected = uistate.wishmutate_selected;
    wish_mutate_callback cb;
    cb.you = you;
    wmenu.callback = &cb;
    do {
        wmenu.query();
        if( wmenu.ret >= 0 ) {
            const trait_id mstr = cb.vTraits[ wmenu.ret ];
            const int rc = apply_wish_mutation( you, mstr );
            cb.msg = string_format( _( "%s Mutation changes: %d" ), mstr.c_str(), rc );
            uistate.wishmutate_selected = wmenu.selected;
            if( rc != 0 ) {
                refresh_wishmutate_entries( you, wmenu, cb );
            }
            wmenu.filterlist();
        }
    } while( wmenu.ret >= 0 );
}

void debug_menu::wishbionics( Character *you )
{
    std::vector<const itype *> cbm_items = Item_factory::find( []( const itype & itm ) -> bool {
        return itm.can_use( "install_bionic" );
    } );
    std::sort( cbm_items.begin(), cbm_items.end(), []( const itype * a, const itype * b ) {
        return localized_compare( a->nname( 1 ), b->nname( 1 ) );
    } );

    while( true ) {
        units::energy power_level = you->get_power_level();
        units::energy power_max = you->get_max_power_level();
        size_t num_installed = ccb::domains::character::get_bionics( *you ).size();

        bool can_uninstall = num_installed > 0;
        bool can_uninstall_all = can_uninstall || power_max > 0_J;

        uilist smenu;
        smenu.text += string_format(
                          _( "Current power level: %s\nMax power: %s\nBionics installed: %d" ),
                          units::display( power_level ),
                          units::display( power_max ),
                          num_installed
                      );
        smenu.addentry( 0, true, 'i', _( "Install from CBM…" ) );
        smenu.addentry( 1, can_uninstall, 'u', _( "Uninstall…" ) );
        smenu.addentry( 2, can_uninstall_all, 'U', _( "Uninstall all" ) );
        smenu.addentry( 3, true, 'c', _( "Edit power capacity (kJ)" ) );
        smenu.addentry( 4, true, 'C', _( "Edit power capacity (J)" ) );
        smenu.addentry( 5, true, 'p', _( "Edit power level (kJ)" ) );
        smenu.addentry( 6, true, 'P', _( "Edit power level (J)" ) );
        smenu.query();
        switch( smenu.ret ) {
            case 0:
                install_wish_bionic( you, cbm_items );
                break;
            case 1:
                if( !uninstall_wish_bionic( you ) ) {
                    return;
                }
                break;
            case 2:
                ccb::domains::character::clear_bionics( *you );
                you->set_power_level( units::from_kilojoule( 0 ) );
                ccb::domains::character::set_max_power_level( *you, units::from_kilojoule( 0 ) );
                break;
            case 3: {
                int new_value = units::to_kilojoule( power_max );
                if( query_int( new_value, true, _( "Set the value to (in kJ)?" ) ) ) {
                    ccb::domains::character::set_max_power_level( *you,
                            units::from_kilojoule( static_cast<std::int64_t>( new_value ) ) );
                    you->set_power_level( you->get_power_level() );
                }
                break;
            }
            case 4: {
                int new_value = units::to_joule( power_max );
                if( query_int( new_value, true, _( "Set the value to (in J)?" ) ) ) {
                    ccb::domains::character::set_max_power_level( *you,
                            units::from_joule( static_cast<std::int64_t>( new_value ) ) );
                    you->set_power_level( you->get_power_level() );
                }
                break;
            }
            case 5: {
                int new_value = units::to_kilojoule( power_level );
                if( query_int( new_value, true, _( "Set the value to (in kJ)?" ) ) ) {
                    you->set_power_level( units::from_kilojoule( static_cast<std::int64_t>( new_value ) ) );
                }
                break;
            }
            case 6: {
                int new_value = units::to_joule( power_level );
                if( query_int( new_value, true, _( "Set the value to (in J)?" ) ) ) {
                    you->set_power_level( units::from_joule( static_cast<std::int64_t>( new_value ) ) );
                }
                break;
            }
            default:
                return;
        }
    }
}

void debug_menu::wishskill( Character *you, bool change_theory )
{
    const int skoffset = 1;
    uilist skmenu;
    skmenu.title = change_theory ?
                   _( "Select a skill to modify its theory level" ) : _( "Select a skill to modify" );
    skmenu.allow_anykey = true;
    skmenu.additional_actions = {
        { "LEFT", to_translation( "Decrease skill" ) },
        { "RIGHT", to_translation( "Increase skill" ) }
    };
    skmenu.addentry( 0, true, '1', _( "Modify all skills…" ) );

    auto sorted_skills = Skill::get_skills_sorted_by( []( const Skill & a, const Skill & b ) {
        return localized_compare( a.name(), b.name() );
    } );

    std::vector<int> origskills;
    origskills.reserve( sorted_skills.size() );

    for( const Skill *s : sorted_skills ) {
        const int level = get_wish_skill_level( you, *s, change_theory );
        skmenu.addentry( origskills.size() + skoffset, true, -2, _( "@ %d: %s  " ), level,
                         s->name() );
        origskills.push_back( level );
    }

    shared_ptr_fast<uilist_impl> skmenu_ui = skmenu.create_or_get_ui();

    do {
        skmenu.query();
        int skill_id = -1;
        int skset = -1;
        const int sksel = skmenu.selected - skoffset;
        if( skmenu.ret == UILIST_UNBOUND && ( skmenu.ret_act == "LEFT" ||
                                              skmenu.ret_act == "RIGHT" ) ) {
            if( sksel >= 0 && sksel < static_cast<int>( sorted_skills.size() ) ) {
                skill_id = sksel;
                skset = get_wish_skill_level( you, *sorted_skills[skill_id], change_theory ) +
                        ( skmenu.ret_act == "LEFT" ? -1 : 1 );
            }
        } else if( skmenu.ret >= 0 && sksel >= 0 &&
                   sksel < static_cast<int>( sorted_skills.size() ) ) {
            skill_id = sksel;
            const Skill &skill = *sorted_skills[skill_id];
            uilist sksetmenu;
            sksetmenu.settext( string_format( _( "Set '%s' to…" ), skill.name() ) );
            const int skcur = get_wish_skill_level( you, skill, change_theory );
            sksetmenu.selected = skcur;
            for( int i = 0; i <= MAX_SKILL; i++ ) {
                sksetmenu.addentry( i, true, i + 48, "%d%s", i, skcur == i ? _( " (current)" ) : "" );
            }
            sksetmenu.query();
            skset = sksetmenu.ret;
        }

        if( skill_id >= 0 && skset >= 0 ) {
            const Skill &skill = *sorted_skills[skill_id];
            set_wish_skill_level( you, skill, skset, change_theory );
            const int updated_level = get_wish_skill_level( you, skill, change_theory );
            skmenu.text = string_format( _( "%s set to %d" ), skill.name(), updated_level );
            skmenu.entries[skill_id + skoffset].txt = string_format( _( "@ %d: %s  " ),
                    updated_level, skill.name() );
            skmenu.entries[skill_id + skoffset].text_color =
                updated_level == origskills[skill_id] ? skmenu.text_color : c_yellow;
        } else if( skmenu.ret == 0 && sksel == -1 ) {
            alter_all_wish_skills( you, change_theory, sorted_skills, origskills, skmenu, skoffset );
        }
    } while( skmenu.ret != UILIST_CANCEL );
}

void debug_menu::wishproficiency( Character *you )
{
    bool know_all = true;
    const int proffset = 1;

    uilist prmenu;
    prmenu.text = _( "Select proficiency to toggle" );
    prmenu.addentry( 0, true, '1', _( "Toggle all proficiencies" ) );

    const std::vector<proficiency_id> &known_profs = ccb::domains::character::known_proficiencies( *you );
    std::vector<std::pair<proficiency_id, bool>> sorted_profs;

    for( const proficiency &cur : proficiency::get_all() ) {
        const auto iterator = std::find_if( known_profs.begin(), known_profs.end(),
        [&cur]( proficiency_id prof_id ) {
            return cur.prof_id() == prof_id;
        } );
        const bool player_know = iterator != known_profs.end();
        if( know_all ) {
            know_all = player_know;
        }
        sorted_profs.emplace_back( cur.prof_id(), player_know );
    }

    std::sort( sorted_profs.begin(), sorted_profs.end(), [](
    const std::pair<proficiency_id, bool> &profA, const std::pair<proficiency_id, bool> &profB ) {
        return localized_compare( profA.first->name(), profB.first->name() );
    } );

    for( size_t i = 0; i < sorted_profs.size(); ++i ) {
        if( sorted_profs[i].second ) {
            prmenu.addentry( i + proffset, true, -2, _( "(known) %s" ),
                             sorted_profs[i].first->name() );
            prmenu.entries[i + proffset].text_color = c_yellow;
        } else {
            prmenu.addentry( i + proffset, true, -2, _( "%s" ),
                             sorted_profs[i].first->name() );
            prmenu.entries[i + proffset].text_color = prmenu.text_color;
        }
    }

    // Keep the same ImGui window (and its scroll position) across toggles.
    shared_ptr_fast<uilist_impl> prmenu_ui = prmenu.create_or_get_ui();
    do {
        prmenu.query();
        const int prsel = prmenu.ret;
        if( prsel == 0 ) {
            toggle_all_wish_proficiencies( you, sorted_profs, prmenu, proffset, know_all );
        } else if( prsel > 0 ) {
            std::pair<proficiency_id, bool> &cur = sorted_profs[prsel - proffset];
            bool know_prof = !cur.second;
            proficiency_id &prof = cur.first;
            cur.second = know_prof;

            if( know_prof ) {
                prmenu.entries[prmenu.selected].txt = string_format( _( "(known) %s" ), cur.first->name() );
                prmenu.entries[prmenu.selected].text_color = c_yellow;
                you->add_msg_if_player( m_good, _( "You are now proficient in %s!" ), prof->name() );
                you->add_proficiency( prof, true );
                continue;
            }

            know_all = false;
            prmenu.entries[prmenu.selected].txt = string_format( "%s", cur.first->name() );
            prmenu.entries[prmenu.selected].text_color = prmenu.text_color;
            you->add_msg_if_player( m_bad, _( "You are no longer proficient in %s." ), prof->name() );
            ccb::domains::character::lose_proficiency( *you,  prof, true );
        }
    } while( prmenu.ret != UILIST_CANCEL );
}

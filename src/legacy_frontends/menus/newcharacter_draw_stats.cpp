#include "legacy_frontends/menus/newcharacter_internal.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"

using namespace ccb::legacy_frontends::menus::newcharacter_detail;

namespace char_creation
{
void draw_action_button( const std::string &button_text, const std::string &button_action )
{
    if( ImGui::Button( button_text.c_str() ) ) {
        cc_uistate.top_bar_button_action = button_action;
    }
}

// @param draw_effective_stats - if true, draws effective (current) stat; base stat is always drawn
void draw_character_stats( const Character &who, bool draw_effective_stats,
                           const std::function<void()> &draw_description )
{

    auto display_stat_value = [&draw_effective_stats]( int effective_stat, int base_stat ) {
        if( draw_effective_stats ) {
            nc_color effective_stat_color = c_white;
            if( effective_stat > base_stat ) {
                effective_stat_color = c_light_green;
            } else if( effective_stat < base_stat ) {
                effective_stat_color = c_light_red;
            }
            cataimgui::draw_colored_text( colorize( string_format( "%s (%s)",
                                                    effective_stat, base_stat ), effective_stat_color ), c_light_gray );
        } else {
            cataimgui::draw_colored_text( string_format( "%d", base_stat ), c_light_gray );
        }
    };

    cataimgui::draw_colored_text( _( "Stats:" ), COL_HEADER );
    if( ImGui::BeginTable( "STAT_TABLE", 2,
                           ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX ) ) {
        ImGui::TableNextColumn();
        const int stat_count = static_cast<int>( character_stat::DUMMY_STAT );
        for( int i = 0; i < stat_count; i++ ) {
            cataimgui::draw_colored_text( string_format( "%s:",
                                          get_character_stat_name( i ) ), c_light_gray );
        }
        ImGui::NewLine();
        ImGui::TableNextColumn();
        display_stat_value( who.get_str(), who.get_str_base() );
        display_stat_value( who.get_dex(), who.get_dex_base() );
        display_stat_value( who.get_int(), who.get_int_base() );
        display_stat_value( who.get_per(), who.get_per_base() );

        ImGui::EndTable();
    }

    if( draw_description ) {
        draw_description();
    } else {
        char_creation::draw_age( who );
        char_creation::draw_height( who );
        char_creation::draw_blood( who );
    }
}

static int compute_starting_skill_level( const Character &who, const skill_id &checked_skill )
{
    int skill_level = who.get_skill_level( checked_skill );
    for( const auto &prof_skill : who.identity().prof->skills() ) {
        if( prof_skill.first == checked_skill ) {
            skill_level += prof_skill.second;
            break;
        }
    }
    for( const profession *hobby : who.identity().hobbies ) {
        for( const auto &hobby_skill : hobby->skills() ) {
            if( hobby_skill.first == checked_skill ) {
                skill_level = std::max( skill_level, hobby_skill.second );
                break;
            }
        }
    }
    return std::clamp( skill_level, MIN_SKILL, MAX_SKILL );
}

void draw_character_skills( const Character &who )
{
    cataimgui::draw_colored_text( _( "Skills:" ), COL_HEADER );
    if( !ImGui::BeginTable( "SKILL_TABLE", 2,
                            ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX ) ) {
        return;
    }
    std::vector<const Skill *> skillslist = Skill::get_skills_sorted_by( [&]( const Skill & a,
    const Skill & b ) {
        const int level_a = who.get_skill_level_object( a.ident() ).exercised_level();
        const int level_b = who.get_skill_level_object( b.ident() ).exercised_level();
        return localized_compare( std::make_pair( -level_a, a.name() ),
                                  std::make_pair( -level_b, b.name() ) );
    } );

    for( const Skill *skill : skillslist ) {
        const int skill_level = compute_starting_skill_level( who, skill->ident() );
        if( skill_level > 0 ) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            cataimgui::draw_colored_text( string_format( "%s:", skill->name() ), c_light_gray );
            ImGui::TableNextColumn();
            cataimgui::draw_colored_text( string_format( "%d", skill_level ), c_light_gray );
        }
    }
    ImGui::EndTable();
}

void draw_starting_vehicle( const Character &who )
{
    const vproto_id scen_veh = get_scenario()->vehicle();
    const vproto_id prof_veh = who.identity().prof->vehicle();

    std::string vehicle_header = _( "Starting vehicle: " );
    std::string vehicle_details = _( "None!" );
    if( scen_veh ) {
        vehicle_header = _( "Starting vehicle (scenario):" );
        vehicle_details = scen_veh->name.translated();
    } else if( prof_veh ) {
        vehicle_header = _( "Starting vehicle (profession): " );
        vehicle_details = prof_veh->name.translated();
    }
    cataimgui::draw_colored_text( vehicle_header, COL_HEADER );
    cataimgui::draw_colored_text( vehicle_details, COL_NOTE_MINOR );
}

void draw_character_proficiencies( const Character &who )
{
    // Load in proficiencies from profession and hobbies
    std::vector<proficiency_id> prof_proficiencies = who.identity().prof->proficiencies();
    const std::vector<proficiency_id> &known_proficiencies =
        who.progression()._proficiencies->known_profs();
    prof_proficiencies.insert( prof_proficiencies.end(), known_proficiencies.begin(),
                               known_proficiencies.end() );
    for( const profession *profession : who.identity().hobbies ) {
        for( const proficiency_id &proficiency : profession->proficiencies() ) {
            // Do not add duplicate proficiencies
            if( std::find( prof_proficiencies.begin(), prof_proficiencies.end(),
                           proficiency ) == prof_proficiencies.end() ) {
                prof_proficiencies.push_back( proficiency );
            }
        }
    }

    cataimgui::draw_colored_text( _( "Proficiencies:" ), COL_HEADER );
    if( prof_proficiencies.empty() ) {
        cataimgui::draw_colored_text( _( "None!" ), c_light_red );
    } else {

        for( const proficiency_id &prof : prof_proficiencies ) {
            cataimgui::draw_colored_text( prof->name(), c_light_gray );
        }
    }
}

void draw_character_traits( const Character &who )
{
    cataimgui::draw_colored_text( _( "Traits:" ), COL_HEADER );
    trait_group::Trait_list traits_list = ccb::domains::character::get_mutations_variants( who,
                                          false );
    std::sort( traits_list.begin(), traits_list.end(), trait_var_display_sort );
    for( const trait_and_var &character_trait : traits_list ) {
        const nc_color trait_color = character_trait.trait->get_display_color();
        cataimgui::draw_colored_text( character_trait.name(), trait_color );
    }
}

static std::string stat_str_details( avatar &u )
{
    ccb::domains::character::recalc_hp( u );
    u.set_stored_kcal( u.get_healthy_kcal() );
    return string_format( _( "Base HP: %d" ), u.get_part_hp_max( bodypart_id( "head" ) ) )
           + string_format( _( "\nCarry weight: %.1f %s" ), convert_weight( u.weight_capacity() ),
                            weight_units() )
           + string_format( _( "\nResistance to knock down effect when hit: %.1f" ), u.stability_roll() )
           + string_format( _( "\nIntimidation skill: %i" ), ccb::domains::character::intimidation( u ) )
           + string_format( _( "\nMaximum oxygen: %i" ), ccb::domains::character::get_oxygen_max( u ) )
           + string_format( _( "\nShout volume: %i" ), ccb::domains::character::get_shout_volume( u ) )
           + string_format( _( "\nLifting strength: %i" ), ccb::domains::character::get_lift_str( u ) )
           + string_format( _( "\nMove cost while swimming: %i" ), ccb::domains::character::swim_speed( u ) )
           + colorize(
               string_format( _( "\nBash damage bonus: %.1f" ), ccb::domains::character::bonus_damage( u,
                              false ) ),
               COL_STAT_BONUS )
           + _( "\n\nAffects:" )
           + colorize(
               _( "\n- Throwing range, accuracy, and damage"
                  "\n- Reload speed for weapons using muscle power to reload"
                  "\n- Pull strength of some mutations"
                  "\n- Resistance for being pulled or grabbed by some monsters"
                  "\n- Speed of corpses pulping"
                  "\n- Speed and effectiveness of prying things open, chopping wood, and mining"
                  "\n- Chance of escaping grabs and traps"
                  "\n- Power produced by muscle-powered vehicles"
                  "\n- Most aspects of melee combat"
                  "\n- Effectiveness of smashing furniture or terrain"
                  "\n- Resistance to many diseases and poisons"
                  "\n- Ability to drag heavy objects and grants bonus to speed when dragging them"
                  "\n- Ability to wield heavy weapons with one hand"
                  "\n- Ability to manage gun recoil"
                  "\n- Duration of action of various drugs and alcohol" ),
               c_green );
}

static std::string stat_dex_details( const avatar &u )
{
    std::string description_str =
        colorize(
            string_format( _( "Melee to-hit bonus: %+.2f" ), ccb::domains::character::get_melee_hit_base( u ) ),
            ccb::domains::character::get_melee_hit_base( u ) >= 0 ? COL_STAT_BONUS : COL_STAT_PENALTY )
        + colorize(
            string_format( _( "\nThrowing penalty per target's dodge: +%d" ),
                           ccb::domains::character::throw_dispersion_per_dodge( u, false ) ), COL_STAT_PENALTY );
    if( ccb::domains::character::ranged_dex_mod( u ) != 0 ) {
        description_str += colorize( string_format( _( "\nRanged penalty: -%d" ),
                                     std::abs( ccb::domains::character::ranged_dex_mod( u ) ) ), COL_STAT_PENALTY );
    } else {
        description_str += "\n";
    }
    description_str +=
        string_format( _( "\nDodge skill: %.f" ), u.get_dodge() )
        + string_format( _( "\nMove cost while swimming: %i" ), ccb::domains::character::swim_speed( u ) )
        + _( "\n\nAffects:" )
        + colorize(
            _( "\n- Effectiveness of lockpicking"
               "\n- Resistance for being grabbed by some monsters"
               "\n- Chance of escaping grabs and traps"
               "\n- Effectiveness of disarming traps"
               "\n- Chance of success when manipulating with gun modifications"
               "\n- Effectiveness of repairing and modifying clothes and armor"
               "\n- Attack speed and chance of critical hits in melee combat"
               "\n- Effectiveness of stealing"
               "\n- Throwing speed"
               "\n- Aiming speed"
               "\n- Speed and effectiveness of chopping wood with powered tools"
               "\n- Chance to avoid traps"
               "\n- Chance to get better results when butchering corpses or cutting items"
               "\n- Chance of avoiding cuts on sharp terrain"
               "\n- Chance of losing control of vehicle when driving"
               "\n- Chance of damaging melee weapon on attack"
               "\n- Damage from falling" ),
            c_green );
    return description_str;
}

static std::string stat_int_details( const avatar &u )
{
    const int read_spd = ccb::domains::character::read_speed( u );
    const nc_color read_col = read_spd == 100 ? COL_STAT_NEUTRAL :
                              ( read_spd < 100 ? COL_STAT_BONUS : COL_STAT_PENALTY );
    return colorize( string_format( _( "Read times: %d%%" ), read_spd ), read_col )
           + string_format( _( "\nPersuade/lie skill: %i" ), ccb::domains::character::persuade_skill( u ) )
           + colorize( string_format( _( "\nCrafting bonus: %2d%%" ), u.get_int() ), COL_STAT_BONUS )
           + _( "\n\nAffects:" )
           + colorize(
               _( "\n- Speed of 'catching up' practical experience to theoretical knowledge"
                  "\n- Detection and disarming traps"
                  "\n- Chance of success when installing bionics"
                  "\n- Chance of success when manipulating with gun modifications"
                  "\n- Chance to learn a recipe when crafting from a book"
                  "\n- Chance to learn martial arts techniques when using CQB bionic"
                  "\n- Chance of hacking computers and card readers"
                  "\n- Chance of successful robot reprogramming"
                  "\n- Chance of successful decrypting memory cards"
                  "\n- Chance of bypassing vehicle security system"
                  "\n- Chance to get better results when disassembling items"
                  "\n- Chance of being paralyzed by fear attack" ),
               c_green );
}

static std::string stat_per_details( const avatar &u )
{
    std::string description_str;
    if( ccb::domains::character::ranged_per_mod( u ) > 0 ) {
        description_str = colorize(
                              string_format( _( "Aiming penalty: -%d" ), ccb::domains::character::ranged_per_mod( u ) ),
                              COL_STAT_PENALTY );
    }
    description_str +=
        string_format( _( "\nPersuade/lie skill: %i" ), ccb::domains::character::persuade_skill( u ) )
        + _( "\n\nAffects:" )
        + colorize(
            _( "\n- Speed of 'catching up' practical experience to theoretical knowledge"
               "\n- Time needed for safe cracking"
               "\n- Sight distance on game map and overmap"
               "\n- Effectiveness of stealing"
               "\n- Throwing accuracy"
               "\n- Chance of losing control of vehicle when driving"
               "\n- Chance of spotting camouflaged creatures"
               "\n- Effectiveness of lockpicking"
               "\n- Effectiveness of foraging"
               "\n- Precision when examining wounds and using first aid skill"
               "\n- Detection and disarming traps"
               "\n- Morale bonus when playing a musical instrument"
               "\n- Effectiveness of repairing and modifying clothes and armor"
               "\n- Chance of critical hits in melee combat" ),
            c_green );
    return description_str;
}

void draw_stat_details( avatar &u )
{
    std::string description_str;
    const character_stat selected_stat = static_cast<character_stat>( cc_uistate.selected_stat_index );
    switch( selected_stat ) {
        case character_stat::STRENGTH:
            description_str = stat_str_details( u );
            break;
        case character_stat::DEXTERITY:
            description_str = stat_dex_details( u );
            break;
        case character_stat::INTELLIGENCE:
            description_str = stat_int_details( u );
            break;
        case character_stat::PERCEPTION:
            description_str = stat_per_details( u );
            break;
        default:
            break;
    }
    cataimgui::draw_colored_text( description_str, ImGui::GetContentRegionAvail().x );
}

std::string stat_level_description( int stat_value )
{
    // Breakpoint values are largely borrowed from GAME_BALANCE.md.
    std::string description;
    if( stat_value >= 20 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "inhuman" );
    } else if( stat_value > 14 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "extraordinary" );
    } else if( stat_value > 12 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "top 1%" );
    } else if( stat_value > 10 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "top 10%" );
    } else if( stat_value > 8 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "above average" );
    } else if( stat_value == 8 ) { // special handling
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "average human" );
    } else if( stat_value > 6 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "below average" );
    } else if( stat_value > 4 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "impaired" );
    } else if( stat_value >= 0 ) {
        //~Description of a character's main stats. Should not exceed 18 characters of width.
        description = _( "incapacitated" );
    }

    return description;
}


std::string get_character_stat_header( int selected_stat_index )
{
    const int stat_value = cc_uistate.stats[selected_stat_index];
    return string_format( _( "%s: %d (%s)" ), get_character_stat_name( selected_stat_index ),
                          stat_value,
                          stat_level_description( stat_value ) );
}

const mutation_variant *variant_trait_selection_menu( const trait_id &cur_trait )
{
    // Because the keys will change on each loop if I clear the entries, and
    // if I don't clear the entries, the menu bugs out
    static constexpr std::array<int, 60> keys = { '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
                                                  'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm',
                                                  'n', 'o', 'p',/*q */'r', 's', 't',/*u */'v', 'w', 'x', 'y', 'z',
                                                  'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
                                                  'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z'
                                                };
    uilist menu;
    const mutation_variant *ret = nullptr;
    avatar &pc = get_avatar();
    std::vector<const mutation_variant *> variants;
    variants.reserve( cur_trait->variants.size() );
    for( const std::pair<const std::string, mutation_variant> &pr : cur_trait->variants ) {
        if( ccb::domains::character::has_trait_variant( pc,  { cur_trait, pr.first } ) ) {
            ret = &pr.second;
        }
        variants.emplace_back( &pr.second );
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        std::vector<adaptive_imgui_dialog::entry> entries;
        entries.reserve( variants.size() + 1 );
        entries.push_back( { ret != nullptr ? _( "Unselect" ) : _( "Unselected" ),
                             _( "Remove this trait." ), true, false } );
        int initial_selection = 0;
        for( size_t index = 0; index < variants.size(); ++index ) {
            const mutation_variant *variant = variants[index];
            entries.push_back( { variant->alt_name.translated(),
                                 variant->alt_description.translated(), true, false } );
            if( ret == variant ) {
                initial_selection = static_cast<int>( index ) + 1;
            }
        }
        const std::optional<int> selected = adaptive_imgui_dialog::select(
                                                _( "Which trait?" ), entries, cur_trait->name(),
                                                initial_selection );
        if( !selected ) {
            return ret;
        }
        return *selected == 0 ? nullptr : variants[*selected - 1];
    }
#endif

    menu.title = _( "Which trait?" );
    menu.desc_enabled = true;
    menu.allow_cancel = false;
    class variant_preview_callback : public uilist_callback
    {
            trait_id cur_trait;
            const std::vector<const mutation_variant *> &variants;
        public:
            variant_preview_callback( const trait_id &t,
                                      const std::vector<const mutation_variant *> &vars )
                : cur_trait( t ), variants( vars ) {}
            void select( uilist *m ) override {
                if( m == nullptr || m->selected <= 0 ||
                    m->selected > static_cast<int>( variants.size() ) ) {
                    cc_uistate.preview_variant_override.reset();
                    return;
                }
                cc_uistate.preview_variant_override =
                    preview_trait_override{ cur_trait, variants[m->selected - 1]->id };
            }
    };
    variant_preview_callback preview_cb( cur_trait, variants );
    menu.callback = &preview_cb;
    on_out_of_scope clear_variant_preview( []() {
        cc_uistate.preview_variant_override.reset();
    } );
    int idx;
    do {
        menu.entries.clear();
        idx = 0;
        menu.addentry_desc( idx, true, 'u', ret != nullptr ? _( "Unselect" ) :
                            colorize( _( "Unselected" ), c_white ),
                            _( "Remove this trait." ) );
        ++idx;
        for( const mutation_variant *var : variants ) {
            std::string name = var->alt_name.translated();
            menu.addentry_desc( idx, true, keys[( idx - 1 ) % keys.size()],
                                ( ret && ret == var ) ? colorize( name, c_white ) : name,
                                var->alt_description.translated() );
            ++idx;
        }
        menu.addentry_desc( idx, true, 'q', _( "Done" ), _( "Exit menu." ) );
        menu.query();
        if( menu.ret == 0 ) {
            ret = nullptr;
        } else if( menu.ret < idx ) {
            ret = variants[menu.ret - 1];
        }
    } while( menu.ret != idx );
    return ret;
}

void draw_profession_header( const avatar &u )
{
    const std::vector<profession_id> &sorted_profs = cc_uistate.sorted_professions;
    const int selected_profession_index = cc_uistate.selected_profession_index;
    const profession &selected_profession = sorted_profs[selected_profession_index].obj();

    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman = world_generator != nullptr ? &world_generator->get_mod_manager() :
                                        nullptr;
        const std::string origin = get_origin( selected_profession.src, mman );
        if( !origin.empty() ) {
            draw_colored_text_wrap( origin, COL_NOTE_MINOR );
            draw_spacer();
        }
    }
    draw_colored_text_wrap( _( "Profession story:" ), COL_HEADER );
    if( !selected_profession.can_pick().success() ) {
        draw_colored_text_wrap( selected_profession.can_pick().str(), c_red );
    }
    draw_colored_text_wrap( selected_profession.description( u.get_gender() ), COL_NOTE_MINOR );
}

void draw_header( bool &drawn_anything, const std::string &title )
{
    if( !drawn_anything ) {
        drawn_anything = true;
    } else {
        draw_spacer();
    }
    draw_colored_text_wrap( title, COL_HEADER );
}

void draw_profession_addictions( bool &drawn_anything, const std::string &header,
                                 const profession &selected_profession )
{
    const auto prof_addictions = selected_profession.addictions();
    if( !prof_addictions.empty() ) {
        draw_header( drawn_anything, header );
        for( const addiction &a : prof_addictions ) {
            const char *format = pgettext( "set_profession_addictions", "%1$s (%2$d)" );
            draw_colored_text_wrap( string_format( format, a.type->get_name().translated(), a.intensity ),
                                    COL_NOTE_MINOR );
        }
    }
}

void draw_profession_traits( bool &drawn_anything, const std::string &header,
                             const profession &selected_profession )
{
    const std::vector<trait_and_var> &prof_traits = selected_profession.get_locked_traits();
    if( !prof_traits.empty() ) {
        draw_header( drawn_anything, header );
        for( const trait_and_var &t : prof_traits ) {
            draw_colored_text_wrap( t.name(), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_proficiencies( bool &drawn_anything, const std::string &header,
                                    const profession &selected_profession )
{
    std::vector<proficiency_id> prof_proficiencies = selected_profession.proficiencies();
    if( !prof_proficiencies.empty() ) {
        draw_header( drawn_anything, header );
        for( const proficiency_id &prof : prof_proficiencies ) {
            draw_colored_text_wrap( prof->name(), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_bionics( bool &drawn_anything, const std::string &header,
                              const profession &selected_profession )
{
    // active bionics shown first
    auto prof_CBMs = selected_profession.CBMs();
    if( !prof_CBMs.empty() ) {
        draw_header( drawn_anything, header );

        std::sort( std::begin( prof_CBMs ), std::end( prof_CBMs ), []( const bionic_id & a,
        const bionic_id & b ) {
            return a->activated && !b->activated;
        } );

        for( const auto &b : prof_CBMs ) {
            const bionic_data &cbm = b.obj();
            std::string format = "%s";
            if( cbm.activated && cbm.has_flag( json_flag_BIONIC_TOGGLED ) ) {
                format = _( "%s (toggled)" );
            } else if( cbm.activated ) {
                format = _( "%s (activated)" );
            }
            draw_colored_text_wrap( string_format( format, cbm.name.translated() ), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_spells( bool &drawn_anything, const std::string &header,
                             const profession &selected_profession )
{
    if( !selected_profession.spells().empty() ) {
        draw_header( drawn_anything, header );
        for( const std::pair<const spell_id, int> &spell_pair : selected_profession.spells() ) {
            draw_colored_text_wrap( string_format( _( "%s level %d" ), spell_pair.first->name,
                                                   spell_pair.second ), COL_NOTE_MINOR );
        }
    }
}

void draw_profession_missions( bool &drawn_anything, const std::string &header,
                               const profession &selected_profession )
{
    if( !selected_profession.missions().empty() ) {
        draw_header( drawn_anything, header );
        for( mission_type_id mission_id : selected_profession.missions() ) {
            draw_colored_text_wrap( mission_type::get( mission_id )->tname(), COL_NOTE_MINOR );
        }
    }
}
} // namespace char_creation

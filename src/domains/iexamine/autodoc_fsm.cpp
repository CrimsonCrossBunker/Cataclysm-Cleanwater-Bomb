#include "domains/iexamine/autodoc_fsm.h"

#include "color.h"
#include "string_formatter.h"
#include "translations.h"

namespace ccb::domains::iexamine
{
namespace
{

enum patient_menu_choice {
    INSTALL_CBM = 0,
    UNINSTALL_CBM,
    BONESETTING,
    TREAT_WOUNDS,
    RAD_AWAY,
    BLOOD_ANALYSIS,
};

enum cyborg_menu_choice {
    CYBORG_INSTALL = 1,
    CYBORG_UNINSTALL = 2,
};

autodoc_step_result make_notify( std::string source_id, std::string text,
                                 const bool log_busy = false )
{
    autodoc_step_result res;
    res.kind = autodoc_step_kind::notify_and_exit;
    res.source_id = std::move( source_id );
    res.text = std::move( text );
    res.log_busy = log_busy;
    return res;
}

autodoc_step_result make_cyborg_menu_vm()
{
    autodoc_step_result res;
    res.kind = autodoc_step_kind::choose_menu;
    res.source_id = "iexamine::autodoc_cyborg";
    res.text = _( "Autodoc Mk. XI.  Status: Online.  Please choose operation." );
    res.options = {
        { CYBORG_INSTALL, "install", _( "Choose Compact Bionic Module to install." ), true, 'i' },
        { CYBORG_UNINSTALL, "uninstall", _( "Choose installed bionic to uninstall." ), true, 'u' },
    };
    return res;
}

autodoc_step_result make_cyborg_uninstall_vm()
{
    autodoc_step_result res;
    res.kind = autodoc_step_kind::choose_label;
    res.source_id = "iexamine::autodoc_cyborg_uninstall";
    res.text = _( "Choose bionic to uninstall" );
    res.options.push_back( { 0, "personality_override", _( "Personality_Override" ), true, -1 } );
    for( int i = 0; i < 6; ++i ) {
        res.options.push_back( {
            i + 1,
            string_format( "corrupted_%d", i + 1 ),
            _( "C0RR#PTED?D#TA" ),
            true,
            -1
        } );
    }
    return res;
}

autodoc_step_result make_patient_menu_vm( const autodoc_context &ctx )
{
    std::string autodoc_header = _( "Autodoc Mk. XI.  Status: Online.  Please choose operation." );
    if( ctx.unsafe_usage ) {
        const std::string warning_sign = colorize( " /", c_yellow ) + colorize( "!",
            c_red ) + colorize( "\\", c_yellow );
        const std::string warning = warning_sign + colorize( _( " WARNING: Operator missing" ),
            c_red ) + warning_sign;
        autodoc_header = warning +
                         _( "\n Using the Autodoc without an operator can lead to <color_light_cyan>serious injuries</color> or <color_light_cyan>death</color>.\n By continuing with the operation you accept the risks and acknowledge that you will not take any legal actions against this facility in case of an accident. " );
    }
    autodoc_header += string_format(
                          _( "\n\n<color_white>Internal supplies:</color>\n Arm splints: %d\n Leg splints: %d" ),
                          ctx.arm_splint_count, ctx.leg_splint_count );

    autodoc_step_result res;
    res.kind = autodoc_step_kind::choose_menu;
    res.source_id = "iexamine::autodoc_menu";
    res.text = std::move( autodoc_header );
    res.options = {
        { INSTALL_CBM, "install_cbm", _( "Choose Compact Bionic Module to install" ), true, 'i' },
        { UNINSTALL_CBM, "uninstall_cbm", _( "Choose installed bionic to uninstall" ), true, 'u' },
        { BONESETTING, "bonesetting", _( "Splint broken limbs" ), true, 's' },
        { TREAT_WOUNDS, "treat_wounds", _( "Treat wounds" ), true, 'w' },
        { RAD_AWAY, "rad_away", _( "Check radiation level" ), true, 'r' },
        { BLOOD_ANALYSIS, "blood_analysis", _( "Conduct blood analysis" ), true, 'b' },
    };
    return res;
}

autodoc_step_result make_patient_uninstall_vm( const autodoc_context &ctx )
{
    autodoc_step_result res;
    res.kind = autodoc_step_kind::choose_label;
    res.source_id = "iexamine::autodoc_uninstall";
    res.text = _( "Choose bionic to uninstall" );
    res.options.reserve( ctx.patient_bionics.size() );
    for( size_t i = 0; i < ctx.patient_bionics.size(); ++i ) {
        res.options.push_back( {
            static_cast<int>( i ),
            ctx.patient_bionics[i].id,
            ctx.patient_bionics[i].label,
            true,
            -1
        } );
    }
    return res;
}

} // namespace

autodoc_step_result step_autodoc( autodoc_state &state, const autodoc_context &ctx,
                                  const std::optional<int> choice )
{
    switch( state.phase ) {
        case autodoc_phase::init: {
            if( !ctx.adjacent_couch ) {
                state.phase = autodoc_phase::done;
                return make_notify(
                           "iexamine::autodoc_no_couch",
                           _( "No connected couches found.  Operation impossible.  Exiting." ) );
            }
            if( !ctx.has_patient ) {
                if( ctx.has_cyborg ) {
                    if( ctx.cyborg_is_dead_corpse ) {
                        state.phase = autodoc_phase::done;
                        return make_notify(
                                   "iexamine::autodoc_corpse",
                                   _( "Patient is dead.  Please remove corpse to proceed.  Exiting." ) );
                    }
                    if( ctx.cyborg_is_full_cyborg ) {
                        state.phase = autodoc_phase::done;
                        return make_notify(
                                   "iexamine::autodoc_full_cyborg",
                                   _( "ERROR Bionic Level Assessment: FULL CYBORG.  Autodoc Mk. XI can't operate.  Please move patient to appropriate facility.  Exiting." ) );
                    }
                    state.phase = autodoc_phase::cyborg_menu;
                    return make_cyborg_menu_vm();
                }
                state.phase = autodoc_phase::done;
                return make_notify(
                           "iexamine::autodoc_no_patient",
                           _( "No patient found located on the connected couches.  Operation impossible.  Exiting." ) );
            }
            if( ctx.patient_busy ) {
                state.phase = autodoc_phase::done;
                return make_notify(
                           "iexamine::autodoc_busy",
                           string_format(
                               _( "Operation underway.  Please wait until the end of the current procedure.  Estimated time remaining: %s." ),
                               ctx.busy_remaining ),
                           true );
            }
            state.phase = autodoc_phase::patient_menu;
            return make_patient_menu_vm( ctx );
        }

        case autodoc_phase::cyborg_menu: {
            if( !choice.has_value() ) {
                return make_cyborg_menu_vm();
            }
            if( *choice == CYBORG_INSTALL ) {
                state.phase = autodoc_phase::done;
                return make_notify(
                           "iexamine::autodoc_cyborg_no_space",
                           _( "ERROR NO SPACE AVAILABLE.  Operation impossible.  Exiting." ) );
            }
            if( *choice == CYBORG_UNINSTALL ) {
                state.phase = autodoc_phase::cyborg_uninstall_menu;
                return make_cyborg_uninstall_vm();
            }
            state.phase = autodoc_phase::done;
            return {};
        }

        case autodoc_phase::cyborg_uninstall_menu: {
            if( !choice.has_value() ) {
                return make_cyborg_uninstall_vm();
            }
            state.phase = autodoc_phase::done;
            if( *choice == 0 ) {
                autodoc_step_result res;
                res.kind = autodoc_step_kind::execute_action;
                res.action = autodoc_action::save_cyborg;
                return res;
            }
            return make_notify(
                       "iexamine::autodoc_cyborg_unknown",
                       _( "UNKNOWN COMMAND.  Autodoc Mk. XI. Crashed." ) );
        }

        case autodoc_phase::patient_menu: {
            if( !choice.has_value() ) {
                return make_patient_menu_vm( ctx );
            }
            autodoc_step_result res;
            switch( *choice ) {
                case INSTALL_CBM:
                    state.phase = autodoc_phase::done;
                    res.kind = autodoc_step_kind::execute_action;
                    res.action = autodoc_action::install_cbm;
                    return res;
                case UNINSTALL_CBM:
                    if( ctx.patient_bionics.empty() ) {
                        state.phase = autodoc_phase::done;
                        return make_notify(
                                   "iexamine::autodoc_notice",
                                   ctx.patient_is_avatar
                                   ? _( "You don't have any bionics installed." )
                                   : string_format( _( "%s doesn't have any bionics installed." ),
                                                    ctx.patient_disp_name ) );
                    }
                    state.phase = autodoc_phase::patient_uninstall_menu;
                    return make_patient_uninstall_vm( ctx );
                case BONESETTING:
                    if( ctx.arm_splint_count == 0 && ctx.leg_splint_count == 0 ) {
                        state.phase = autodoc_phase::done;
                        return make_notify(
                                   "iexamine::autodoc_no_splints",
                                   _( "Internal supply of splints exhausted.  Operation impossible.  Exiting." ) );
                    }
                    state.phase = autodoc_phase::done;
                    res.kind = autodoc_step_kind::execute_action;
                    res.action = autodoc_action::bonesetting;
                    return res;
                case TREAT_WOUNDS:
                    state.phase = autodoc_phase::done;
                    res.kind = autodoc_step_kind::execute_action;
                    res.action = autodoc_action::treat_wounds;
                    return res;
                case RAD_AWAY:
                    state.phase = autodoc_phase::done;
                    res.kind = autodoc_step_kind::execute_action;
                    res.action = autodoc_action::rad_away;
                    return res;
                case BLOOD_ANALYSIS:
                    state.phase = autodoc_phase::done;
                    res.kind = autodoc_step_kind::execute_action;
                    res.action = autodoc_action::blood_analysis;
                    return res;
                default:
                    state.phase = autodoc_phase::done;
                    return res;
            }
        }

        case autodoc_phase::patient_uninstall_menu: {
            if( !choice.has_value() ) {
                return make_patient_uninstall_vm( ctx );
            }
            state.phase = autodoc_phase::done;
            if( *choice < 0 || static_cast<size_t>( *choice ) >= ctx.patient_bionics.size() ) {
                return {};
            }
            autodoc_step_result res;
            res.kind = autodoc_step_kind::execute_action;
            res.action = autodoc_action::uninstall_cbm;
            res.selected_index = *choice;
            return res;
        }

        case autodoc_phase::done:
        default:
            return {};
    }
}

} // namespace ccb::domains::iexamine

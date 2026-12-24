#include "domains/systems/distraction_manager.h"

#include <string>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/uistate.h"
#include "legacy_frontends/menus/uilist.h"

namespace distraction_manager
{

namespace
{
struct configurable_distraction {
    bool *state;
    std::string name;
    std::string description;
    bool is_toggle = false;
};
} // namespace

static const std::vector<configurable_distraction> &get_configurable_distractions()
{
    static const std::vector<configurable_distraction> configurable_distractions = {
        {&uistate.distraction_noise,           translate_marker( "Noise" ),                        translate_marker( "This distraction will interrupt your activity when you hear a noise." )},
        {&uistate.distraction_pain,            translate_marker( "Pain" ),                         translate_marker( "This distraction will interrupt your activity when you feel pain." )},
        {&uistate.distraction_attack,          translate_marker( "Attack" ),                       translate_marker( "This distraction will interrupt your activity when you're attacked." )},
        {&uistate.distraction_hostile_close,   translate_marker( "Hostile is dangerously close" ), translate_marker( "This distraction will interrupt your activity when a hostile comes within 5 tiles from you." )},
        {&uistate.distraction_hostile_spotted, translate_marker( "Hostile spotted" ),              translate_marker( "This distraction will interrupt your activity when you spot a hostile." )},
        {&uistate.distraction_conversation,    translate_marker( "Conversation" ),                 translate_marker( "This distraction will interrupt your activity when someone starts a conversation with you." )},
        {&uistate.distraction_asthma,          translate_marker( "Asthma" ),                       translate_marker( "This distraction will interrupt your activity when you suffer an asthma attack." )},
        {&uistate.distraction_dangerous_field, translate_marker( "Dangerous field" ),              translate_marker( "This distraction will interrupt your activity when you're standing in a dangerous field." )},
        {&uistate.distraction_weather_change,  translate_marker( "Weather change" ),               translate_marker( "This distraction will interrupt your activity when weather changes to dangerous." )},
        {&uistate.distraction_hunger,          translate_marker( "Hunger" ),                       translate_marker( "This distraction will interrupt your activity when you're at risk of starving." )},
        {&uistate.distraction_thirst,          translate_marker( "Thirst" ),                       translate_marker( "This distraction will interrupt your activity when you're dangerously dehydrated." )},
        {&uistate.distraction_temperature,     translate_marker( "Temperature" ),                  translate_marker( "This distraction will interrupt your activity when your temperature is very high or very low." )},
        {&uistate.distraction_mutation,        translate_marker( "Mutation" ),                     translate_marker( "This distraction will interrupt your activity when you gain or lose a mutation." )},
        {&uistate.distraction_oxygen,          translate_marker( "Asphyxiation" ),                 translate_marker( "This distraction will interrupt your activity when you can't breathe." )},
        {&uistate.distraction_withdrawal,      translate_marker( "Withdrawal" ),                  translate_marker( "This distraction will interrupt your activity when you have withdrawals." )},
        {&uistate.distraction_craft_step_complete, translate_marker( "Craft step complete" ),      translate_marker( "This distraction will interrupt your activity when an unattended crafting step completes." )},
        {&uistate.distraction_non_hostile_melee, translate_marker( "Non-hostile melee confirmation" ), translate_marker( "This prompt asks for confirmation when moving into a non-hostile monster would attack it." )},
        {&uistate.distraction_toxin_food, translate_marker( "Toxic food confirmation" ), translate_marker( "Warn before consuming food containing toxins. Disabling this warning does not remove the toxins or their effects." )},
        {&uistate.distraction_all,             translate_marker( "Toggle all" ),                   translate_marker( "Toggle all distractions" ), true }
    };
    return configurable_distractions;
}

void distraction_manager_gui::show()
{
    if( g != nullptr ) {
        sync_distractions_from_world_runtime( g->runtime() );
    }
    const auto &distractions = get_configurable_distractions();
    int selected = 0;
    while( true ) {
        uilist menu;
        menu.title = _( "Distractions manager" );
        menu.input_category = "DISTRACTION_MANAGER";
        menu.desc_enabled = true;
        menu.selected = selected;
        menu.allow_additional = true;
        menu.additional_actions = {
            { "LEFT", to_translation( "Toggle distraction" ) },
            { "RIGHT", to_translation( "Toggle distraction" ) }
        };
        for( size_t i = 0; i < distractions.size(); ++i ) {
            const configurable_distraction &entry = distractions[i];
            const std::string status = *entry.state ?
                                       colorize( _( "Enabled" ), c_light_green ) : colorize( _( "Disabled" ), c_red );
            menu.addentry_col( static_cast<int>( i ), true, MENU_AUTOASSIGN,
                               _( entry.name.c_str() ), status, _( entry.description.c_str() ) );
        }
        menu.query();
        if( menu.ret == UILIST_CANCEL ) {
            break;
        }
        if( menu.ret < 0 && menu.ret != UILIST_ADDITIONAL ) {
            continue;
        }
        selected = menu.selected;
        const configurable_distraction &entry = distractions[selected];
        *entry.state = !*entry.state;
        if( entry.is_toggle ) {
            for( const configurable_distraction &other : distractions ) {
                *other.state = *entry.state;
            }
        }
        if( g != nullptr ) {
            sync_distractions_to_world_runtime( g->runtime() );
        }
    }
    if( g != nullptr ) {
        sync_distractions_to_world_runtime( g->runtime() );
    }
}

} // namespace distraction_manager

distraction_manager::distraction_manager_gui &get_distraction_manager()
{
    static distraction_manager::distraction_manager_gui staticSettings;
    return staticSettings;
}

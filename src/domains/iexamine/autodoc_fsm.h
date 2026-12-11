#pragma once
#ifndef CATA_SRC_DOMAINS_IEXAMINE_AUTODOC_FSM_H
#define CATA_SRC_DOMAINS_IEXAMINE_AUTODOC_FSM_H

#include <optional>
#include <string>
#include <vector>

namespace ccb::domains::iexamine
{

enum class autodoc_phase {
    init = 0,
    cyborg_menu,
    cyborg_uninstall_menu,
    patient_menu,
    patient_uninstall_menu,
    done,
};

enum class autodoc_step_kind {
    choose_menu = 0,
    choose_label,
    notify_and_exit,
    execute_action,
    cancel,
};

enum class autodoc_action {
    none = 0,
    save_cyborg,
    install_cbm,
    uninstall_cbm,
    bonesetting,
    treat_wounds,
    rad_away,
    blood_analysis,
};

struct autodoc_bionic_entry {
    std::string id;
    std::string label;
};

struct autodoc_context {
    bool adjacent_couch = false;
    bool has_patient = false;
    bool patient_busy = false;
    std::string busy_remaining;
    bool has_cyborg = false;
    bool cyborg_is_dead_corpse = false;
    bool cyborg_is_full_cyborg = false;
    bool unsafe_usage = false;
    int arm_splint_count = 0;
    int leg_splint_count = 0;
    bool patient_is_avatar = true;
    std::string patient_disp_name;
    std::vector<autodoc_bionic_entry> patient_bionics;
};

struct autodoc_option_vm {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1;
};

struct autodoc_state {
    autodoc_phase phase = autodoc_phase::init;
};

struct autodoc_step_result {
    autodoc_step_kind kind = autodoc_step_kind::cancel;
    std::string source_id;
    std::string text;
    std::vector<autodoc_option_vm> options;
    autodoc_action action = autodoc_action::none;
    int selected_index = -1;
    bool log_busy = false;
};

autodoc_step_result step_autodoc( autodoc_state &state, const autodoc_context &ctx,
                                  std::optional<int> choice = std::nullopt );

} // namespace ccb::domains::iexamine

#endif // CATA_SRC_DOMAINS_IEXAMINE_AUTODOC_FSM_H

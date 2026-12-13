local transition = require("ccb_hooks_transition")

transition.migrate_task("hunvre", "eoc:EOC_INTERACT_AIRLOCK", "hunvre:elevator.interact_airlock")
transition.migrate_task("hunvre", "eoc:EOC_elevator_call_down_start", "hunvre:elevator.call_down_start")
transition.migrate_task("hunvre", "eoc:EOC_elevator_controls", "hunvre:elevator.controls")
transition.migrate_task("hunvre", "eoc:EOC_elevator_controls_call", "hunvre:elevator.controls_call")
transition.migrate_task("hunvre", "eoc:EOC_elevator_decontamination", "hunvre:elevator.decontamination")
transition.migrate_task("hunvre", "eoc:EOC_elevator_state_check", "hunvre:elevator.state_check")

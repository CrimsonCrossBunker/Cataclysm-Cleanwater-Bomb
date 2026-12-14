local task_migrations = require("std.task_migrations")

task_migrations.migrate_task("hunvre", "eoc:EOC_INTERACT_AIRLOCK", "hunvre:elevator.interact_airlock")
task_migrations.migrate_task("hunvre", "eoc:EOC_elevator_call_down_start", "hunvre:elevator.call_down_start")
task_migrations.migrate_task("hunvre", "eoc:EOC_elevator_controls", "hunvre:elevator.controls")
task_migrations.migrate_task("hunvre", "eoc:EOC_elevator_controls_call", "hunvre:elevator.controls_call")
task_migrations.migrate_task("hunvre", "eoc:EOC_elevator_decontamination", "hunvre:elevator.decontamination")
task_migrations.migrate_task("hunvre", "eoc:EOC_elevator_state_check", "hunvre:elevator.state_check")

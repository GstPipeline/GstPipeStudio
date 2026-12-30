gps_program(programs.gps-doctor gps-doctor SOURCES main.cc
            DEPS programs.refusal doc.environment doc.support engine.supervisor forge.store gst.base json model.catalog os.cli os.files os.machine os.packages os.places os.toolchain ship.preflight)
add_dependencies(gps-doctor gps-engine-worker)

gps_script_test(programs.gps-doctor cli_doctor_test ARGS $<TARGET_FILE:gps-doctor> $<TARGET_FILE:gpstestsound>)

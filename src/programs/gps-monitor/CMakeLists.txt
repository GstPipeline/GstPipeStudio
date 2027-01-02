gps_program(programs.gps-monitor gps-monitor SOURCES main.cc
            DEPS programs.refusal programs.start doc.answer doc.peek doc.planning doc.trend model.plan engine.api engine.comparison engine.explain engine.glimpse engine.local engine.policy engine.supervisor forge.store gst.base model.catalog model.everyday os.cli os.clock os.files os.places programs.target wire)

gps_script_test(programs.gps-monitor cli_monitor_test ARGS ${GPS_BIN} ${GPS_FIXTURES})
gps_script_test(programs.gps-monitor cli_monitor_extra_test ARGS $<TARGET_FILE:gps-monitor>)

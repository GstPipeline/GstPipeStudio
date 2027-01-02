gps_module(ui.debugger SOURCES debugger.cc pictures.cc
           DEPS base64 engine.api engine.comparison engine.glimpse engine.policy model.plan qtui.background qtui.theme qtui.words
           LIBS Qt6::Widgets)
gps_test(ui.debugger debugger_test tests/debugger_test.cc DEPS engine.supervisor doc.planning
         LIBS Qt6::Test ENV QT_QPA_PLATFORM=offscreen)
add_dependencies(debugger_test gps-engine-worker)

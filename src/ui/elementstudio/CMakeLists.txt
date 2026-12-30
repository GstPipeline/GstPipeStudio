gps_module(ui.elementstudio SOURCES partsview.cc elementstudio.cc MOC partsview.h elementstudio.h
           DEPS qtui.words ui.dock ui.codeview ui.definitionform ui.panes ui.trialview qtui.background qtui.prompt qtui.splitter doc.panechoice doc.standing forge.draft forge.parts forge.script forge.spec forge.store
                forge.trial forge.workshop wire
           LIBS Qt6::Widgets)
gps_test(ui.elementstudio elementstudio_test tests/elementstudio_test.cc DEPS qtui.theme engine.api os.files LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SDK=${CMAKE_BINARY_DIR}/sdk)
add_dependencies(elementstudio_test gps_element_sdk_plugin)

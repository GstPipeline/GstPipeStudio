gps_module(ui.help SOURCES help.cc install_row.cc MOC help.h
           DEPS addresses qtui.words commands doc.environment doc.examples doc.support os.files LIBS Qt6::Widgets)
gps_test(ui.help help_test tests/help_test.cc DEPS qtui.theme os.packages LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen GPS_SHOTS=${CMAKE_BINARY_DIR}/shots)
target_compile_definitions(help_test PRIVATE GPS_REPO_ROOT="${GPS_REPO_ROOT}")

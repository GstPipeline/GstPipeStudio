gps_module(ui.dock SOURCES dock.cc MOC dock.h DEPS qtui.splitter qtui.theme ui.look doc.panechoice doc.standing LIBS Qt6::Widgets)
gps_test(ui.dock dock_test tests/dock_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)

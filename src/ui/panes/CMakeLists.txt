gps_module(ui.panes SOURCES problemspane.cc logpane.cc livepane.cc codepane.cc MOC problemspane.h logpane.h livepane.h codepane.h
           DEPS qtui.splitter qtui.theme ui.chart ui.codeview ui.look doc.problems doc.remedy doc.standing doc.trend engine.api engine.explain LIBS Qt6::Widgets)
gps_test(ui.panes panes_test tests/panes_test.cc LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)

gps_module(ui.peek SOURCES peekcard.cc DEPS qtui.words ui.canvas doc.peek doc.trend qtui.theme LIBS Qt6::Widgets)
gps_test(ui.peek peekcard_test tests/peekcard_test.cc DEPS model.graph model.padkey LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)

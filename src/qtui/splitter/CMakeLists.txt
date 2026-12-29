gps_module(qtui.splitter SOURCES splitter.cc DEPS qtui.theme LIBS Qt6::Widgets)
gps_test(qtui.splitter splitter_test tests/splitter_test.cc ENV QT_QPA_PLATFORM=offscreen)

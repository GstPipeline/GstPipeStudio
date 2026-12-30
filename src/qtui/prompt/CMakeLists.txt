gps_module(qtui.prompt SOURCES prompt.cc DEPS qtui.words qtui.theme LIBS Qt6::Widgets)
gps_test(qtui.prompt interface_test tests/interface_test.cc ENV QT_QPA_PLATFORM=offscreen)

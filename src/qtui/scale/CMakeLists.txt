gps_module(qtui.scale SOURCES scale.cc LIBS Qt6::Widgets Qt6::GuiPrivate)
gps_test(qtui.scale scale_test tests/scale_test.cc ENV QT_QPA_PLATFORM=offscreen)

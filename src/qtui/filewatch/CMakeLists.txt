gps_module(qtui.filewatch SOURCES filewatch.cc MOC filewatch.h LIBS Qt6::Widgets)
gps_test(qtui.filewatch filewatch_test tests/filewatch_test.cc LIBS Qt6::Test)

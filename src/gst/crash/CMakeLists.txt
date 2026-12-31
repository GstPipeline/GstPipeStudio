gps_module(gst.crash SOURCES crash.cc LIBS PkgConfig::GST)
gps_test(gst.crash crash_test tests/crash_test.cc)

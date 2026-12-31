gps_module(gst.culprit SOURCES culprit.cc DEPS gst.base LIBS PkgConfig::GST)
gps_test(gst.culprit culprit_test tests/culprit_test.cc)

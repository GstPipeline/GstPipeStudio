gps_module(gst.found SOURCES found.cc LIBS PkgConfig::GST PkgConfig::GST_VIDEO)
gps_test(gst.found found_test tests/found_test.cc)

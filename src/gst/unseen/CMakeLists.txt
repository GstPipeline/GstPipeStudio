gps_module(gst.unseen SOURCES unseen.cc DEPS gst.base LIBS PkgConfig::GST PkgConfig::GST_VIDEO)
gps_test(gst.unseen unseen_test tests/unseen_test.cc)

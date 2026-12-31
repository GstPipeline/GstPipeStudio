gps_module(gst.mainloop SOURCES mainloop.cc LIBS PkgConfig::GST)
gps_test(gst.mainloop mainloop_test tests/mainloop_test.cc)

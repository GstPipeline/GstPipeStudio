gps_module(gst.registry SOURCES registry.cc DEPS gst.base gst.value model.catalog nvidia.badge os.packages)
gps_test(gst.registry registry_test tests/registry_test.cc DEPS model.caps model.padkey LIBS PkgConfig::GST)

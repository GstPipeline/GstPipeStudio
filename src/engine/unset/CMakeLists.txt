gps_module(engine.unset SOURCES unset.cc DEPS model.catalog model.filesetting model.plan)
gps_test(engine.unset unset_test tests/unset_test.cc DEPS gst.registry model.catalog model.plan LIBS PkgConfig::GST)

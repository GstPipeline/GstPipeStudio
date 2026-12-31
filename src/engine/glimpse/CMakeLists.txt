gps_module(engine.glimpse SOURCES glimpse.cc DEPS engine.api engine.deepstream engine.metadata engine.policy model.caps model.catalog model.padkey model.plan os.clock os.files)
gps_test(engine.glimpse glimpse_test tests/glimpse_test.cc DEPS engine.local gst.base)

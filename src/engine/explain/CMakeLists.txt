gps_module(engine.explain SOURCES explain.cc DEPS engine.api engine.deepstream engine.policy model.capswords model.meter model.padkey model.plan spoken)
gps_test(engine.explain explain_test tests/explain_test.cc)
gps_test(engine.explain explain_real_test tests/explain_real_test.cc DEPS engine.local gst.base)

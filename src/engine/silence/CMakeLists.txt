gps_module(engine.silence SOURCES silence.cc DEPS engine.api engine.policy gst.pipeline model.catalog model.padkey model.plan os.clock spoken)
gps_test(engine.silence silence_test tests/silence_test.cc)

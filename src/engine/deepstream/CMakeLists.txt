gps_module(engine.deepstream SOURCES deepstream.cc DEPS engine.api model.padkey model.plan os.files os.packages)
gps_test(engine.deepstream deepstream_check_test tests/deepstream_check_test.cc)

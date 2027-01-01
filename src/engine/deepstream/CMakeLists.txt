gps_module(engine.deepstream SOURCES deepstream.cc DEPS detector.nvinfer doc.privacy engine.api engine.metadata model.capswords model.padkey model.plan os.files)
gps_test(engine.deepstream deepstream_check_test tests/deepstream_check_test.cc)

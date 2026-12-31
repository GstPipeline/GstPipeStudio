gps_module(detector.fitting SOURCES fitting.cc DEPS detector.nvinfer detector.onnx detector.reading detector.sample engine.api engine.policy identifier model.plan os.files os.toolchain)
gps_test(detector.fitting fitting_test tests/fitting_test.cc)

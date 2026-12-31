gps_module(detector.sample SOURCES sample.cc DEPS detector.nvinfer os.files)
gps_test(detector.sample sample_test tests/sample_test.cc)

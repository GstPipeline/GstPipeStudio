gps_module(detector.nvinfer SOURCES nvinfer.cc DEPS cppliteral detector.reading os.files)
gps_test(detector.nvinfer nvinfer_test tests/nvinfer_test.cc DEPS os.toolchain LIBS ${CMAKE_DL_LIBS}
         ENV GPS_STAND_IN=${CMAKE_CURRENT_SOURCE_DIR}/tests/deepstream)

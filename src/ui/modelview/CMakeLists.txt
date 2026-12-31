gps_module(ui.modelview SOURCES modelview.cc MOC modelview.h DEPS detector.coco detector.fitting detector.nvinfer os.files qtui.words LIBS Qt6::Widgets)
gps_test(ui.modelview modelview_test tests/modelview_test.cc DEPS qtui.theme LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)

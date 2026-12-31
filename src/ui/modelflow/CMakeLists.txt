gps_module(ui.modelflow SOURCES modelflow.cc DEPS ui.modelview detector.fitting os.files qtui.background qtui.prompt LIBS Qt6::Widgets)
gps_test(ui.modelflow modelflow_test tests/modelflow_test.cc DEPS detector.onnx LIBS Qt6::Test
         ENV QT_QPA_PLATFORM=offscreen)

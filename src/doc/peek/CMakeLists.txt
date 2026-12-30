gps_module(doc.peek SOURCES peek.cc DEPS doc.pace doc.trend model.capswords)
gps_test(doc.peek peek_test tests/peek_test.cc DEPS engine.api model.meter)

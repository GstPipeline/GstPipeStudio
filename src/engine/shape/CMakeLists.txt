gps_module(engine.shape SOURCES shape.cc DEPS engine.api model.capswords model.plan)
gps_test(engine.shape shape_test tests/shape_test.cc)

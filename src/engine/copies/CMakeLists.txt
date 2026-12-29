gps_module(engine.copies SOURCES copies.cc DEPS engine.api model.capswords model.padkey model.plan)
gps_test(engine.copies copies_test tests/copies_test.cc)

gps_module(doc.pace SOURCES pace.cc DEPS doc.found doc.trend model.meter)
gps_test(doc.pace pace_test tests/pace_test.cc DEPS engine.api)

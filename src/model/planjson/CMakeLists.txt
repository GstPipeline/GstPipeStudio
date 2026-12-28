gps_module(model.planjson SOURCES planjson.cc DEPS json model.padkey model.plan)
gps_test(model.planjson planjson_test tests/planjson_test.cc)

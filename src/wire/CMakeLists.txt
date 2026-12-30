gps_module(wire SOURCES wire.cc DEPS json engine.api engine.explain model.caps model.capswords model.catalog model.graph model.meter model.padkey model.plan model.planjson os.packages)
gps_test(wire wire_test tests/wire_test.cc)

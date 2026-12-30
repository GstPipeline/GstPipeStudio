gps_module(engine.metadata SOURCES metadata.cc DEPS engine.api model.plan)
gps_test(engine.metadata metadata_test tests/metadata_test.cc DEPS model.padkey)

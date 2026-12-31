gps_module(engine.chroma SOURCES chroma.cc DEPS engine.api model.capswords model.padkey model.plan)
gps_test(engine.chroma chroma_test tests/chroma_test.cc)

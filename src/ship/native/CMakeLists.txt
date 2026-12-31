gps_module(ship.native SOURCES native.cc outline.cc python.cc cpp.cc cameras.cc found.cc
           DEPS cppliteral doc.filenaming doc.privacy engine.api engine.deepstream engine.metadata fingerprint model.caps model.capswords model.catalog model.change model.padkey model.plan os.files ship.manifest ship.package wire)
gps_test(ship.native native_test tests/native_test.cc)

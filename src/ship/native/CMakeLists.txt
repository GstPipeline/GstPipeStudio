gps_module(ship.native SOURCES native.cc outline.cc python.cc cpp.cc found.cc
           DEPS cppliteral doc.planning doc.privacy engine.api engine.deepstream fingerprint model.catalog model.change model.graph model.padkey model.plan os.files ship.manifest ship.package wire)
gps_test(ship.native native_test tests/native_test.cc)

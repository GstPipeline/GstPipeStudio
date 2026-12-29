gps_module(ship.package SOURCES package.cc description.cc documents.cc written.cc
           DEPS cppliteral doc.privacy engine.api engine.deepstream fingerprint identifier json model.catalog model.graph model.padkey model.plan model.planjson os.files os.toolchain ship.manifest wire)
gps_test(ship.package package_test tests/package_test.cc DEPS model.caps
         ENV GPS_RELEASED=${CMAKE_CURRENT_SOURCE_DIR}/tests/released_1_0_1)

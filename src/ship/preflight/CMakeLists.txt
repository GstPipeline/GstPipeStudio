gps_module(ship.preflight SOURCES preflight.cc
           DEPS engine.api model.catalog os.files os.packages ship.manifest)
gps_test(ship.preflight preflight_test tests/preflight_test.cc)

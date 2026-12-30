gps_module(model.filesetting SOURCES filesetting.cc DEPS utf8 model.catalog)
gps_test(model.filesetting filesetting_test tests/filesetting_test.cc DEPS model.catalog)

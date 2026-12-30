gps_module(doc.filenaming SOURCES filenaming.cc DEPS os.files model.filesetting model.plan)
gps_test(doc.filenaming filenaming_test tests/filenaming_test.cc DEPS os.files model.filesetting model.plan)

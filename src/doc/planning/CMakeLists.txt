gps_module(doc.planning SOURCES planning.cc DEPS doc.conffile doc.filenaming doc.templates engine.api model.catalog model.graph model.plan os.files)
gps_test(doc.planning planning_test tests/planning_test.cc)

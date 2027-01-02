gps_module(doc.extraction SOURCES extraction.cc DEPS doc.planning doc.session doc.templates model.graph model.padkey model.plan)
gps_test(doc.extraction extraction_test tests/extraction_test.cc DEPS doc.conffile doc.editrules engine.api model.graph model.plan os.files)

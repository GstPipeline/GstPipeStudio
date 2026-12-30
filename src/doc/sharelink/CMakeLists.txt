gps_module(doc.sharelink SOURCES sharelink.cc DEPS addresses base64 doc.conffile doc.privacy model.graph)
gps_test(doc.sharelink sharelink_test tests/sharelink_test.cc DEPS doc.conffile model.graph)

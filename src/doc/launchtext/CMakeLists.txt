gps_module(doc.launchtext SOURCES launchtext.cc DEPS doc.codetext)
gps_test(doc.launchtext launchtext_test tests/launchtext_test.cc DEPS doc.launchsyntax model.plan)

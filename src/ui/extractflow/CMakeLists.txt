gps_module(ui.extractflow SOURCES extractflow.cc
           DEPS ui.canvas ui.drawing qtui.prompt doc.arrangement doc.extraction doc.session doc.templates layoutengine
           LIBS Qt6::Widgets)

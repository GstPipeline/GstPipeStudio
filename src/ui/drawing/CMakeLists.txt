gps_module(ui.drawing SOURCES drawing.cc
           DEPS ui.boxart ui.linkart ui.look doc.arrangement doc.diagram doc.pace doc.padrows labels layoutengine model.graph model.kind model.padkey nvidia.badge qtui.theme routing
           LIBS Qt6::Widgets)

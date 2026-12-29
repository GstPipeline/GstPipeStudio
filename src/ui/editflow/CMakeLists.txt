gps_module(ui.editflow SOURCES editflow.cc
           DEPS ui.canvas ui.drawing qtui.background qtui.dragged qtui.prompt commands doc.arrangement doc.conffile doc.editrules doc.library doc.remedy doc.session doc.view layoutengine model.graph model.padkey
           LIBS Qt6::Widgets)

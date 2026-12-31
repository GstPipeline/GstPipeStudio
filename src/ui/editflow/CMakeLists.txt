gps_module(ui.editflow SOURCES editflow.cc
           DEPS ui.canvas ui.drawing qtui.background qtui.dragged qtui.prompt commands detector.nvinfer doc.arrangement doc.conffile doc.editrules doc.filenaming doc.launchsyntax doc.library doc.remedy doc.session doc.view layoutengine model.catalog model.filesetting model.graph model.padkey model.plan os.files
           LIBS Qt6::Widgets)

gps_module(ui.runflow SOURCES runflow.cc MOC runflow.h
           DEPS ui.boxart ui.canvas ui.drawing ui.panes qtui.background doc.pace doc.peek doc.problems doc.remedy doc.session doc.standing doc.validationschedule doc.trend doc.view engine.api engine.explain model.capswords model.catalog model.everyday model.graph model.padkey model.plan os.clock
           LIBS Qt6::Widgets)

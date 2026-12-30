gps_module(ui.exportflow SOURCES exportflow.cc DEPS ui.panes qtui.background qtui.prompt
               doc.session engine.api forge.store model.plan ship.manifest ship.native ship.package wire LIBS
                   Qt6::Widgets)

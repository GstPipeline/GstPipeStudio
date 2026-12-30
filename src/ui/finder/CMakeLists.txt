gps_module(ui.finder SOURCES finder.cc MOC finder.h
           DEPS qtui.words ui.document ui.editflow ui.elementlist ui.menus ui.palette qtui.background qtui.theme commands doc.library doc.session doc.templates forge.store model.catalog model.kind model.stock
           LIBS Qt6::Widgets)

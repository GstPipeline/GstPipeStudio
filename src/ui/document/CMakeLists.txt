gps_module(ui.document SOURCES document.cc MOC document.h
           DEPS os.files ui.beginpage ui.canvas ui.drawing ui.debugger ui.findbar ui.stage ui.inspector ui.dock ui.panes ui.peek ui.disknotice ui.codeflow ui.editflow ui.extractflow ui.fileflow ui.runflow ui.exportflow ui.modelflow ui.shareflow qtui.background qtui.dragged qtui.prompt commands detector.fitting detector.nvinfer detector.sample
                doc.arrangement doc.backups doc.codetext doc.known doc.diagram doc.editrules doc.hotexit doc.library doc.padrows doc.panechoice doc.remedy doc.session doc.standing doc.view
                engine.api forge.trial model.graph model.padkey model.plan os.clock
           LIBS Qt6::Widgets)

# The program's modules: leaves only, inner folders group them. A module comes after the ones it uses.
set(GPS_BIN ${CMAKE_BINARY_DIR}/bin)
set(GPS_FIXTURES ${GPS_SRC_ROOT}/testing/make_fixtures.sh)   # makes the media files some tests play

add_library(gps_testing INTERFACE)
target_include_directories(gps_testing INTERFACE ${GPS_SRC_ROOT})
gps_map_uses(testing_libs PkgConfig::GST)                     # testing/ also holds the tests' GStreamer plugins
gps_map_block(testing "${GPS_SRC_ROOT}/testing/check.h" "${testing_libs}")
add_subdirectory(testing)

foreach(module
        addresses base64 colors commands layoutengine geometry utf8 spoken routing labels sight json calls cppliteral identifier fingerprint search
        os/cli os/clock os/files os/lock os/process os/places os/machine os/packages os/toolchain
        nvidia/badge
        forge/spec forge/parts forge/codegen forge/script forge/store
        model/padkey model/caps model/capswords model/mismatch model/catalog model/change model/kind model/filesetting model/everyday model/factoryfilter model/stock model/plan model/planjson model/graph model/meter
        model/history
        gst/base gst/value gst/unseen gst/standin gst/mismatch gst/culprit gst/mainloop gst/crash gst/found gst/pipeline gst/parse gst/registry gst/pretend
        engine/api engine/comparison engine/policy engine/metrics engine/explain engine/verdict engine/silence engine/unset engine/copies engine/shape engine/chroma engine/metadata engine/deepstream engine/glimpse engine/local engine/supervisor
        doc/conffile doc/codetext doc/launchtext doc/launchsyntax doc/importing doc/templates doc/projectfile doc/ownsource doc/filenaming doc/planning doc/editrules doc/editops doc/remedy
        doc/session doc/extraction doc/validationschedule doc/library doc/examples doc/environment doc/privacy doc/sharelink doc/support doc/trend doc/found doc/answer doc/backups doc/known doc/versions doc/pace doc/peek
        doc/timeline doc/hotexit doc/padrows doc/diagram doc/arrangement doc/lookup doc/picture doc/view doc/problems doc/mending doc/standing doc/panechoice
        wire
        ai/bridge ai/transport ai/audit ai/clients
        ship/manifest ship/preflight ship/module ship/package ship/native
        forge/workshop forge/draft forge/trial
        detector/coco detector/onnx detector/reading detector/nvinfer detector/sample detector/fitting
        ai/tools
        programs/refusal programs/start programs/target programs/gps-run programs/gps-check programs/gps-inspect programs/gps-monitor programs/gps-import
        programs/gps-element programs/gps-ship programs/gps-mcp programs/gps-edit programs/gps-doctor programs/gps-project programs/gps-model
        programs/gps-engine-worker programs/gstgpsconf)
    add_subdirectory(${module})
endforeach()

if(Qt6_FOUND)
    foreach(module
            qtui/portal qtui/theme qtui/scale qtui/frame qtui/background qtui/filewatch qtui/prompt qtui/dragged qtui/rows qtui/searchfield qtui/splitter qtui/words
            ui/look ui/debugger ui/dock
            ui/codeview ui/definitionform ui/trialview ui/chart ui/elementstudio ui/boxart ui/linkart ui/drawing ui/canvas ui/peek ui/findbar ui/beginpage ui/inspector ui/stage ui/elementlist ui/panes
            ui/topbar ui/sidebar ui/history ui/activity ui/templateflow ui/explorer ui/palette ui/menus ui/tabs ui/editflow ui/extractflow ui/fileflow ui/disknotice ui/runflow ui/exportflow ui/modelview ui/modelflow ui/codeflow ui/shareflow
            ui/elementflow ui/document ui/finder ui/aiguest ui/settings ui/help ui/window
            programs/gstpipestudio)
        add_subdirectory(${module})
    endforeach()
endif()

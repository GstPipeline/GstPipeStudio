gps_program(programs.gps-model gps-model SOURCES main.cc DEPS programs.refusal programs.start detector.coco detector.fitting detector.nvinfer detector.sample engine.supervisor gst.base os.cli os.files os.places wire)

gps_script_test(programs.gps-model cli_model_test ARGS $<TARGET_FILE:gps-model>)

nvurisrcbin uri=file:///tmp/motorway.webm
! mux.sink_0 nvstreammux name=mux batch-size=1 width=1280 height=720
! nvinfer config-file-path=../robot-eyes/detector.txt
! nvtracker ll-lib-file=/opt/nvidia/deepstream/deepstream/lib/libnvds_nvmultiobjecttracker.so
! tee name=road
road. ! queue ! nvdsosd ! nveglglessink
road. ! queue ! appsink name=eye

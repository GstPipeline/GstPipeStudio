#include "people_counter.hpp"  // GstPipeStudio wrote this class

PeopleCounter pipeline;

// The pipeline tells you what it sees.
pipeline.on_area_count([&](const GstStructure* seen) {
  int people = 0;
  gst_structure_get_int(seen, "count", &people);
  door.set_open(people < 6);
});

pipeline.start();

// You tell it what to do, while it plays.
pipeline.add_camera("yard", "rtsp://192.168.1.12/stream");
pipeline.set_settle(3);
g_object_set(pipeline.element("wall"), "show-source", 2, nullptr);

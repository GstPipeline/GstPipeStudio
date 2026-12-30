from people_counter import PeopleCounter  # GstPipeStudio wrote this class

pipeline = PeopleCounter()

# The pipeline tells you what it sees.
pipeline.on_line_crossed(lambda camera, line, total: print(line, total))
pipeline.on_area_count(lambda camera, area, people: door.set_open(people < 6))

pipeline.start()

# You tell it what to do, while it plays.
pipeline.add_camera("yard", "rtsp://192.168.1.12/stream")
pipeline.settle = 3
pipeline.element("wall").set_property("show-source", 2)  # one camera, large

from street import Street  # GstPipeStudio wrote this class

street = Street()

# It tells you what it sees, and what happens.
street.on_objects(lambda picture: robot.look_at(picture.objects))
street.on_camera(lambda camera, plays: plays or call_for_help(camera))

street.start()

# You tell it what to do, while it plays.
street.add_camera("yard", "rtsp://192.168.1.12/stream")
street.large = 2  # camera 2 fills the picture

# And you take its pictures, as numpy arrays.
while picture := street.read_eye():
    robot.show(picture.array())

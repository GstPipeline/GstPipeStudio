#include "street.hpp"  // GstPipeStudio wrote this class

Street street;

// It tells you what it sees, and what happens.
street.on_objects([&](const auto& picture) { robot.look_at(picture.objects); });
street.on_camera([&](int camera, bool plays) { if (!plays) call_for_help(camera); });

street.start();

// You tell it what to do, while it plays.
street.add_camera("yard", "rtsp://192.168.1.12/stream");
street.set_large(2);  // camera 2 fills the picture

// And you take its pictures.
while (auto picture = street.read_eye()) {
  robot.show(*picture);
}

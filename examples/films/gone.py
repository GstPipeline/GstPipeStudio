"""Hears which camera is gone, and when it is back."""
from wall import Wall

NAMES = ["hall", "lobby", "stop", "door"]


def told(camera, plays):
    print(NAMES[camera], "is back" if plays else "is gone")


wall = Wall()
wall.on_camera(told)
wall.start()
wall.wait()

#!/usr/bin/env python3
"""Chooses the camera by itself: the one where somebody is nearest. All four are watched all the time.

    python3 director.py rtsp://192.168.1.10/stream rtsp://192.168.1.11/stream
"""
from play import play
from wall import Wall

STAYS = 3.0  # seconds a camera is shown, at least
ALL = -1  # the wall of all cameras

wall = Wall()
nearest = {}  # by camera: how high the nearest person is on its picture
shown, since = ALL, 0.0


def look(picture):
    global shown, since
    nearest[picture.camera] = max((person.height for person in picture.objects), default=0)
    if picture.time - since < STAYS:
        return
    best = max(nearest, key=nearest.get)
    wish = best if nearest[best] else ALL
    if wish != shown:
        shown, since = wish, picture.time
        wall.shown = shown
        print("all cameras" if shown == ALL else f"camera {shown}", flush=True)


def heard(camera, plays):
    print(f"camera {camera} is {'back' if plays else 'gone'}", flush=True)
    nearest[camera] = 0  # the others play on


wall.on_camera(heard)
play(wall, look)

#!/usr/bin/env python3
"""Counts people on several cameras and acts on it, while the pipeline plays.

    python3 app.py rtsp://192.168.1.10/stream rtsp://192.168.1.11/stream

people_counter.py is the pipeline as a class; GstPipeStudio writes it from people-counter.conf (README.md says how).
This file is your product around it. Type an address while it plays, and that camera joins. An empty line ends it.
"""
import sys

from people_counter import PeopleCounter

LAB_HOLDS = 6  # people

pipeline = PeopleCounter()


def crossed(camera, line, total):
    print(f"camera {camera}: someone went {line.lower()}, {total} so far")


def counted(camera, area, count):
    print(f"camera {camera}: {count} in the {area.lower()}")
    if area == "Lab" and count == LAB_HOLDS:
        print("The lab is full. Close the door.")  # a relay, a ROS topic, a message to your phone


pipeline.on_line_crossed(crossed)
pipeline.on_area_count(counted)
if len(sys.argv) > 1:
    pipeline.cameras = ",".join(sys.argv[1:])

pipeline.start()
try:
    for number, address in enumerate(iter(input, ""), 1):
        try:
            pipeline.add_camera(f"later-{number}", address)
        except RuntimeError as refused:
            print(refused)  # people-counter.conf has room for five: max-batch-size of source
finally:
    pipeline.stop()

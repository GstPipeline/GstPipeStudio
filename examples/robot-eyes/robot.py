"""What the robot is told. This is the only file to change for yours: a ROS topic, a serial line, a motor's own library."""
import json
import socket

from lens import WIDTH

ROBOT = ("127.0.0.1", 5005)
SEES = 70  # degrees from the left edge of the camera's picture to the right one

_line = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)


def turn_to(thing):
    """Sends how far to turn, in degrees, and returns it: to the right when it is more than 0."""
    degrees = ((thing.left + thing.width / 2) / WIDTH - 0.5) * SEES
    _line.sendto(json.dumps({"turn": round(degrees, 1)}).encode(), ROBOT)
    return degrees


def in_words(degrees):
    return "straight ahead" if abs(degrees) < 2 else f"turn {'right' if degrees > 0 else 'left'} {abs(degrees):.0f}°"

"""robot_eyes_test.py – examples/robot-eyes decides as it says: whom it follows, when it waits, what a click means, where it draws.

The pipeline is not played: a stand-in takes its place, and the test shows the programs its own pictures. DeepStream is not needed.
Usage: robot_eyes_test.py <examples/robot-eyes>
"""
import collections
import importlib
import os
import re
import sys
import types
import xml.etree.ElementTree as xml

from clitest import check, check_eq, finish

FOLDER = sys.argv[1]
sys.dont_write_bytecode = True
sys.path.insert(0, FOLDER)


class Class:
    """In the place of the class that gps-ship writes."""
    def __init__(self):
        self.drawing, self.lens, self.shown, self.left_out = "", "", -1, "0;1;3"

    def element(self, name):
        return name

    def on_camera(self, call):
        played["camera"] = call


Picture = collections.namedtuple("Picture", "camera time width height objects")
played = {}
sys.modules["eye"] = types.SimpleNamespace(Eye=Class)
sys.modules["wall"] = types.SimpleNamespace(Wall=Class)
sys.modules["play"] = types.SimpleNamespace(play=lambda pipeline, look: played.update(pipeline=pipeline, look=look))
sys.modules["window"] = types.SimpleNamespace(listen=lambda screen, click=None, key=None: played.update(screen=screen, click=click, key=key))


def started(name):
    played.clear()
    with open(os.path.join(FOLDER, name + ".py")) as f:
        program = types.ModuleType(name)
        exec(compile(f.read(), name, "exec"), program.__dict__)
    return program


def person(number, left, top=200, height=300, width=100, label="person"):
    return types.SimpleNamespace(id=number, label=label, confidence=0.9, left=left, top=top, width=width, height=height)


def show(*people, time=0.0, camera=0, times=1):
    """What stands on the picture after it, as text."""
    for i in range(times):
        played["look"](Picture(camera, time + i / 25, 1280, 720, list(people)))
    drawing = played["pipeline"].drawing
    return " ".join(e.text for e in xml.fromstring(drawing).iter("{http://www.w3.org/2000/svg}text")) if drawing else ""


def simple_ones():
    print("-- find, track, aim")
    started("detect")
    check_eq(show(person(4, 100)), "person 90% FIND 1 here", "one person")
    check_eq(show(), "FIND 0 here", "nobody")
    names = show(person(1, 100), person(2, 400, label="car"), person(3, 700, label="bicycle"))
    check("car 90%" in names and "bicycle 90%" in names, f"and vehicles: {names}")
    colours = [e.get("stroke") for e in xml.fromstring(played["pipeline"].drawing).iter("{http://www.w3.org/2000/svg}rect") if e.get("stroke")]
    check_eq(len(set(colours)), 3, "each kind in its colour")
    show(person(1, 100, height=40))
    small = next(e for e in xml.fromstring(played["pipeline"].drawing).iter("{http://www.w3.org/2000/svg}text"))
    check_eq(small.get("font-size"), "8.0", "who is far away has a small name")
    with open(os.path.join(FOLDER, "detector.txt")) as f:
        numbers = dict(re.findall(r"(\d) (\w+)", f.readline()))
    check_eq([numbers[n] for n in played["pipeline"].left_out.split(";")], ["road_sign"], "what it leaves out")
    started("track")
    show(person(4, 100))
    check_eq(show(person(4, 110), person(5, 700)), "#4 #5 TRACK 2 seen so far", "two that were followed")
    aim = started("aim")
    said = show(person(1, 100, height=200), person(2, 1000, height=400))
    check("AIM at #2" in said and "turn right 22°" in said, f"the nearest one, and how far: {said}")
    check("at #2" in show(person(1, 100, height=600), person(2, 1000, height=400)), "it stays with whom it chose")
    check("at #2" in show(person(1, 100), time=0.2), "also when a picture or two miss them")
    check("at #1" in show(person(1, 100), time=1), "and takes another one when they went")
    check("nobody here" in show(time=2), "nobody to turn to")
    del aim


def a_moment():
    print("-- who is missing for a moment is still there")
    steady = importlib.import_module("steady").Steady(moment=0.5)
    ids = lambda time, *things, camera=0: sorted(t.id for t in steady(Picture(camera, time, 1280, 720, list(things))).objects)  # noqa: E731
    check_eq(ids(1.0, person(1, 100), person(2, 400)), [1, 2], "both")
    check_eq(ids(1.4, person(1, 110)), [1, 2], "one was missed")
    check_eq(ids(1.6, person(1, 120)), [1], "they went")
    check_eq(ids(1.7, person(-1, 0), person(-1, 500)), [-1, -1, 1], "those without a number are taken as they come")
    check_eq(ids(0.1, person(3, 0)), [3], "a film that begins again")


def crop():
    left, top, width, height = map(int, played["pipeline"].lens.split(":"))
    check(left >= 0 and top >= 0 and left + width <= 1280 and top + height <= 720, f"outside the picture: {played['pipeline'].lens}")
    return left, top, width, height


def a_click():
    print("-- a click means who stands there, near or far")
    pick = started("pick")
    check_eq(played["screen"], "screen", "it listens to the element that shows the video")
    show(person(1, 200, height=150), person(2, 900, height=150))
    played["click"](940, 260)
    check("with #2" in show(person(1, 200, height=150), person(2, 900, height=150), times=100), "it goes with whom was clicked")
    left, top, width, height = crop()
    check(width < 640 and left < 900 and left + width > 1000, f"it came near: {left}:{top}:{width}:{height}")
    x, y = pick.lens.on_screen(940, 260)
    back = pick.lens.in_camera(x, y)
    check(abs(back[0] - 940) < 0.01 and abs(back[1] - 260) < 0.01, "a place on the screen is the same place in the camera")
    box = re.search(r'<rect x="([\d.-]+)" y="([\d.-]+)" width="([\d.]+)"[^>]*#ffb000', played["pipeline"].drawing)
    check(box and abs(float(box[1]) - pick.lens.on_screen(900, 0)[0]) < 0.1, "the box is drawn where the lens shows them")
    played["click"](x, y)
    check("with #2" in show(person(2, 900, height=150)), "a click through the lens finds them too")
    played["click"](5, 5)
    check("click on someone" in show(person(2, 900, height=150), times=200), "a click beside them lets go")
    check(crop()[2] > 1250, "and the whole picture is back")


def modes():
    print("-- it searches, follows, waits and searches again")
    program = started("modes")
    at = 0.0
    check("SEARCH" in show(person(1, 300), times=program.SURE - 1), "it is not sure yet")
    said = show(person(1, 300))
    check("FOLLOW" in said and "turn left" in said, f"the picture in which it is sure is drawn as the new mode: {said}")
    said = show(person(1, 300), person(2, 800, height=500), time=1)
    check("FOLLOW" in said and "turn left" in said, f"it follows the one it is sure of, not the nearer one: {said}")
    said = show(person(2, 800, height=500), time=2)
    check("LOST" in said and "waiting 3 s" in said, f"they went, and that picture says so: {said}")
    said = show(person(2, 800, height=500), time=2.5)
    check("LOST" in said and "waiting 2 s" in said or "waiting 3 s" in said, f"they went: {said}")
    check("FOLLOW" in show(person(7, 330), time=3), "someone who comes back at that place is taken for them")
    at = 4.0
    show(time=at)
    check("LOST" in show(time=at + program.WAITS - 0.1), "it still waits")
    check("SEARCH" in show(time=at + program.WAITS + 0.1), "it has waited long enough")
    show(person(1, 300, height=400), person(2, 800), time=9, times=program.SURE + 1)
    check(program.target.id == 1, "the nearest of those it is sure of")
    played["click"](*program.lens.on_screen(850, 300))
    show(person(1, 300, height=400), person(2, 800), time=10)
    check_eq((program.mode.__name__, program.target.id), ("follow", 2), "a click goes before what it decided")
    played["key"]("space")
    check("SEARCH" in show(person(2, 800), time=11), "the space bar lets go")


def director():
    print("-- the camera where somebody is nearest")
    program = started("director")
    wall = played["pipeline"]
    show(person(1, 100, height=100), camera=0, time=5)
    check_eq(wall.shown, 0, "somebody is there")
    show(person(1, 100, height=300), camera=2, time=6)
    check_eq(wall.shown, 0, "it does not jump at once")
    show(person(1, 100, height=300), camera=2, time=5 + program.STAYS + 0.1)
    check_eq(wall.shown, 2, "the nearer one")
    played["camera"](2, False)
    show(person(1, 100, height=100), camera=0, time=12)
    check_eq(wall.shown, 0, "the camera that was shown is gone")
    show(camera=0, time=20)
    show(camera=2, time=30)
    check_eq(wall.shown, program.ALL, "nobody: all of them")


def told():
    """The README says how short they are."""
    with open(os.path.join(FOLDER, "README.md")) as f:
        rows = re.findall(r"^\| `(\w+\.py)` \|.*\| (\d+) \|$", f.read(), flags=re.M)
    check_eq(len(rows), 6, "the programs in the README")
    for name, lines in rows:
        with open(os.path.join(FOLDER, name)) as f:
            check_eq(int(lines), len(f.readlines()), f"the lines of {name}")


for part in (simple_ones, a_moment, a_click, modes, director, told):
    part()
sys.exit(finish("robot_eyes_test"))

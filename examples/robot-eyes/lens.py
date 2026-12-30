"""Which part of the camera's picture is shown: a camera that turns and zooms inside the real one."""

WIDTH, HEIGHT = 1280, 720  # of the picture, as eye.conf brings it
CALM = 0.08  # how much of the way it goes with each picture: less is calmer
NEAREST = 0.35  # the smallest part it shows, of the whole


class Lens:
    def __init__(self):
        self._x, self._y, self._part = WIDTH / 2, HEIGHT / 2, 1.0  # its middle, and how much of the picture it shows

    def look_at(self, thing):
        """Turns to it, and comes so near that it fills about half of the height."""
        self._go(thing.left + thing.width / 2, thing.top + thing.height / 2, thing.height * 2 / HEIGHT)

    def look_wide(self):
        self._go(WIDTH / 2, HEIGHT / 2, 1.0)

    def _go(self, x, y, part):
        self._part += (min(1.0, max(NEAREST, part)) - self._part) * CALM
        self._x += (x - self._x) * CALM
        self._y += (y - self._y) * CALM
        half = self._part / 2  # it never looks past an edge
        self._x = min(max(self._x, WIDTH * half), WIDTH * (1 - half))
        self._y = min(max(self._y, HEIGHT * half), HEIGHT * (1 - half))

    @property
    def zoom(self):
        return 1 / self._part

    def on_screen(self, x, y):
        """Where a place of the camera's picture is shown."""
        return (x - self._x) * self.zoom + WIDTH / 2, (y - self._y) * self.zoom + HEIGHT / 2

    def in_camera(self, x, y):
        """The place of the camera's picture that is shown there: for a click."""
        return (x - WIDTH / 2) / self.zoom + self._x, (y - HEIGHT / 2) / self.zoom + self._y

    def __str__(self):
        """As nvvideoconvert's src-crop wants it: left:top:width:height."""
        wide, high = WIDTH * self._part, HEIGHT * self._part
        return ":".join(str(int(n)) for n in (self._x - wide / 2, self._y - high / 2, wide, high))

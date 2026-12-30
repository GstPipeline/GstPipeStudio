"""Keeps who was here a moment ago. A detector misses somebody in a picture now and then, and they did not go away."""


class Steady:
    def __init__(self, moment=0.5):
        """moment: seconds in which someone may be missing."""
        self._moment = moment
        self._seen = {}  # the last we saw of each: (when, what)

    def __call__(self, picture):
        """The picture, and in its objects also those who were seen a moment ago, where they were then."""
        now = picture.time
        self._seen = {number: (when, thing) for number, (when, thing) in self._seen.items() if 0 <= now - when < self._moment}
        missing = {number: thing for number, (when, thing) in self._seen.items()}
        for thing in picture.objects:
            missing.pop(thing.id, None)
            if thing.id >= 0:  # less: nothing tells it from the others
                self._seen[thing.id] = (now, thing)
        return picture._replace(objects=[*picture.objects, *missing.values()])

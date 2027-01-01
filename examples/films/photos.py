"""A photo of every truck, out of a pipeline that became a class."""
from pathlib import Path

import cv2
from trucks import Trucks

Path("photos").mkdir(exist_ok=True)
road = Trucks()
road.start()
seen = set()

while picture := road.read_eye():
    image = picture.array()
    for car in picture.objects:
        if car.height > 180 and car.id not in seen:
            seen.add(car.id)
            x, y, w, h = map(int, (car.left, car.top, car.width, car.height))
            cv2.imwrite(f"photos/{car.id}.jpg", image[y:y + h, x:x + w])

"""Converts the simulator's PPM screenshots to PNG and builds a contact sheet."""
import glob
import os
import sys

from PIL import Image

folder = sys.argv[1] if len(sys.argv) > 1 else "."
images = []
for path in sorted(glob.glob(os.path.join(folder, "*.ppm"))):
    img = Image.open(path)
    out = path[:-4] + ".png"
    img.save(out)
    os.remove(path)
    images.append((os.path.basename(out), img))

cols = 4
rows = (len(images) + cols - 1) // cols
sheet = Image.new("RGB", (cols * 500, rows * 500), (40, 40, 40))
for i, (_, img) in enumerate(images):
    sheet.paste(img, ((i % cols) * 500 + 10, (i // cols) * 500 + 10))
sheet.save(os.path.join(folder, "_contact_sheet.png"))
print(f"{len(images)} screenshots -> {folder}")

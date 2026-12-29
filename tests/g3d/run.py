"""Runs build-g3d/test.exe on the owner's extracted files (Python 3.14 or newer, for zstd).

    python tests/g3d/run.py <folder of extracted files> unit
    python tests/g3d/run.py <folder> shaders
    python tests/g3d/run.py <folder> bind [part/parts]
    python tests/g3d/run.py <folder> files [part/parts]     every .bfres, or one part of them (32 parts: under 60 s each)
    python tests/g3d/run.py <folder> obj <.bfres.zst> <animation> <frame>    local/g3d/<model>.obj and a picture of it

Unpacked copies go to local/g3d/ and are deleted again."""

import collections
import compression.zstd as zstd
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
TEST = ROOT / "build-g3d" / "test.exe"
WORK = ROOT / "local" / "g3d"
BATCH = 300 << 20


def unpack(source, folder):
    target = folder / ("%s" % source.name.removesuffix(".zst"))
    if target.exists():
        target = folder / (source.parent.name + "_" + target.name)
    data = source.read_bytes()
    target.write_bytes(zstd.decompress(data) if source.name.endswith(".zst") else data)
    return target


class Results:
    def __init__(self):
        self.totals = collections.Counter()
        self.worst = {}
        self.failed = False

    def run(self, *arguments):
        done = subprocess.run([str(TEST), *map(str, arguments)], capture_output=True, text=True, encoding="utf8",
                              errors="replace")
        self.failed |= done.returncode != 0
        for line in done.stdout.splitlines():
            parts = line.split("\t")
            if parts[0] == "total":
                self.totals[parts[1]] += int(parts[2])
            elif parts[0] == "worst":
                self.worst[parts[1]] = max(self.worst.get(parts[1], 0), float(parts[2]))
            elif line not in ("OK", "FAILED"):
                print(line)
        if done.returncode not in (0, 1):
            print("FAIL: the test ended with", hex(done.returncode & 0xFFFFFFFF), done.stderr[-500:])

    def finish(self):
        for name in sorted(self.totals):
            print("%10d  %s" % (self.totals[name], name))
        for name in sorted(self.worst):
            print("%10.4g  worst: %s" % (self.worst[name], name))
        print("FAILED" if self.failed else "OK")
        return 1 if self.failed else 0


def in_batches(files, tag, results, call):
    folder = WORK / ("batch-" + tag)
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    batch, size = [], 0
    for number, source in enumerate(files):
        batch.append(unpack(source, folder))
        size += batch[-1].stat().st_size
        if size > BATCH or number == len(files) - 1:
            call(batch, folder)
            for path in batch:
                path.unlink()
            batch, size = [], 0
    shutil.rmtree(folder, ignore_errors=True)


def picture(obj, png):
    """A z-buffered picture from the front, lit from the camera."""
    import numpy
    from PIL import Image

    points, faces, colors, part = [], [], [], -1
    for line in open(obj):
        words = line.split()
        if words[0] == "v":
            points.append([float(w) for w in words[1:4]])
        elif words[0] == "f":
            faces.append([int(w) - 1 for w in words[1:4]])
            colors.append(part)
        elif words[0] == "o":
            part += 1
    points, faces = numpy.array(points), numpy.array(faces)
    side = 900
    low, high = points.min(0), points.max(0)
    scale = (side - 40) / max(high[0] - low[0], high[1] - low[1], 1e-6)
    x = (points[:, 0] - (low[0] + high[0]) / 2) * scale + side / 2
    y = side / 2 - (points[:, 1] - (low[1] + high[1]) / 2) * scale
    depth = numpy.full((side, side), -1e30)
    image = numpy.full((side, side, 3), 30.0)
    palette = numpy.random.default_rng(5).uniform(90, 255, (part + 1, 3))
    for face, color in zip(faces, colors):
        a, b, c = points[face]
        normal = numpy.cross(b - a, c - a)
        length = numpy.linalg.norm(normal)
        px, py = x[face], y[face]
        area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0])
        if length == 0 or area == 0:
            continue
        x0, x1 = int(max(px.min(), 0)), int(min(px.max() + 1, side - 1))
        y0, y1 = int(max(py.min(), 0)), int(min(py.max() + 1, side - 1))
        gx, gy = numpy.meshgrid(numpy.arange(x0, x1 + 1) + 0.5, numpy.arange(y0, y1 + 1) + 0.5)
        w1 = ((gx - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (gy - py[0])) / area
        w2 = ((px[1] - px[0]) * (gy - py[0]) - (gx - px[0]) * (py[1] - py[0])) / area
        z = a[2] + w1 * (b[2] - a[2]) + w2 * (c[2] - a[2])
        view = depth[y0 : y1 + 1, x0 : x1 + 1]
        hit = (w1 >= 0) & (w2 >= 0) & (w1 + w2 <= 1) & (z > view)
        view[hit] = z[hit]
        image[y0 : y1 + 1, x0 : x1 + 1][hit] = palette[color] * (0.35 + 0.65 * abs(normal[2]) / length)
    Image.fromarray(image.clip(0, 255).astype("uint8")).save(png)


def main():
    source, mode = pathlib.Path(sys.argv[1]), sys.argv[2]
    results = Results()
    if mode == "obj":
        folder = WORK / "obj"
        folder.mkdir(parents=True, exist_ok=True)
        model = unpack(source / sys.argv[3], folder)
        obj = WORK / (model.stem + ".obj")
        results.run("obj", model, sys.argv[4], sys.argv[5], obj)
        shutil.rmtree(folder)
        picture(obj, obj.with_suffix(".png"))
        return results.finish()
    if mode == "unit":
        in_batches([source / "character/pera/MAR_Plane.bfres.zst"], mode, results, lambda b, f: results.run("unit", b[0]))
        return results.finish()
    if mode == "shaders":
        files = sorted((source / "shaders").glob("*.bfsha.zst"))
        in_batches(files, mode, results, lambda b, f: results.run("shaders", *b))
        return results.finish()

    part, parts = map(int, sys.argv[3].split("/")) if len(sys.argv) > 3 else (0, 1)
    files = sorted(source.rglob("*.bfres.zst"))[part::parts]
    tag = "%s-%d-%d" % (mode, part, parts)
    if mode == "files":

        def call(batch, folder):
            names = folder / "list.txt"
            names.write_text("\n".join(map(str, batch)), encoding="utf8")
            results.run("files", names)

        in_batches(files, tag, results, call)
    elif mode == "bind":
        shaders = WORK / ("shaders-" + tag)
        shutil.rmtree(shaders, ignore_errors=True)
        shaders.mkdir(parents=True)
        for path in (source / "shaders").glob("*.bfsha.zst"):
            unpack(path, shaders)

        def call(batch, folder):
            for i in range(0, len(batch), 40):
                results.run("bind", shaders, *batch[i : i + 40])

        in_batches(files, tag, results, call)
        shutil.rmtree(shaders)
    else:
        sys.exit(__doc__)
    return results.finish()


if __name__ == "__main__":
    sys.exit(main())

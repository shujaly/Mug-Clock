"""Turns a Fog Companion callout pack (the exported .zip) into what goes into Mug Clock:

  res/clocks.bin    every clock as shapes, numbers and labels, for the looks that the app draws itself
  res/clocks/       the pack's own pictures, one for each floor, for the look "Fog Companion"
  res/pictures.rc   the list of them for the build

Usage: python make_data.py <pack.zip>
"""
import io, json, pathlib, re, shutil, struct, sys, zipfile
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent

# As the game writes them. File names in the pack have no punctuation.
NAMES = {
    "Azarovs Resting Place": "Azarov's Resting Place",
    "Badham Preschool I": "Badham Preschool I",
    "Father Campbells Chapel": "Father Campbell's Chapel",
    "Freddy Fazbears Pizza": "Freddy Fazbear's Pizza",
    "Ironworks Of Misery": "Ironworks of Misery",
    "Mothers Dwelling": "Mother's Dwelling",
    "Tricksters Delusion": "Trickster's Delusion",
    "Wreckers Yard": "Wreckers' Yard",
}
REALMS = {
    "Badham": "Springwood",
    "Decimated Borgo": "The Decimated Borgo",
    "Grave of Glennvale": "Grave of Glenvale",
    "HaddonField": "Haddonfield",
    "Lerys Memorial Institute": "Léry's Memorial Institute",
    "MacMillan Estate": "The MacMillan Estate",
}
PRESETS = {"main": 0, "shack": 1, "pallet-gym": 2, "water-tower": 3, "wall": 4,
           "b1149cd5-082f-469e-babc-d5923ba0044e": 5, "b1441d79-fe40-4831-a28e-866d7f2480cc": 6,
           "211f1cec-817a-4ac0-b284-f8f0a0fc938f": 7}
SHAPES = {"rect": 0, "roundedRect": 1, "ellipse": 2}
FILLS = {None: 0, "areaFill": 1, "mapStroke": 2}


def text(s):
    b = s.encode("utf-8")
    assert len(b) < 256
    return struct.pack("<B", len(b)) + b


def points(ps):
    return struct.pack("<H", len(ps)) + b"".join(struct.pack("<ff", *p) for p in ps)


def layout_of(card):
    """1 or 2 where a map has two layouts, else 0."""
    title = card["doc"].get("title") or ""
    if re.search(r"(\b2|II)$", title):
        return 2
    return 1 if card["layouts"] > 1 else 0


def encode(card, name, realm, layout):
    doc = card["doc"]
    ring = doc["outline"]["ring"]
    floors = doc.get("layers") or [{"id": None, "name": ""}]
    ids = [f["id"] for f in floors]
    out = text(name) + text(realm) + struct.pack("<BB", layout, len(floors))
    for f in floors:
        out += text(f["name"]) + points((f.get("shape") or {}).get("ring") or ring)
    items = []
    for o in sorted(doc["objects"], key=lambda o: o["z"]):
        floor = ids.index(o["layer"]) if o.get("layer") else -1
        kind = o["kind"]
        if kind == "clock":
            items.append(struct.pack("<Bb", 0, floor) + struct.pack("<Bfff", o["n"], o["x"], o["y"], o["size"]))
        elif kind == "text":
            items.append(struct.pack("<Bb", 1, floor) + struct.pack("<ffff", o["x"], o["y"], o["size"], o["rotation"]) + text(o["text"]))
        elif kind == "line":
            stroke = o.get("stroke") is not False
            filled = bool(o.get("fillToken"))
            flags = (1 if o["closed"] else 0) | (2 if stroke else 0) | (4 if filled else 0)
            items.append(struct.pack("<Bb", 2, floor) + struct.pack("<BBf", flags, FILLS[o.get("fillToken")], o["strokeScale"]) + points(o["points"]))
        elif kind == "structure":
            label = o["label"]
            items.append(struct.pack("<Bb", 3, floor) + struct.pack("<BBBffffff", PRESETS[o["presetId"]], SHAPES[o["shape"]], 1 if o["filled"] else 0,
                         o["x"], o["y"], o["w"], o["h"], o["rotation"], label.get("size") or -1.0) + text(label.get("text") or ""))
        else:
            raise SystemExit(f"unknown kind {kind}")
    return out + struct.pack("<H", len(items)) + b"".join(items)


def floors_of(png):
    """The still pictures in an animated clock: the frames that are held for a while. One for a plain picture."""
    im = Image.open(io.BytesIO(png))
    held = []
    for k in range(getattr(im, "n_frames", 1)):
        im.seek(k)
        if getattr(im, "n_frames", 1) == 1 or im.info.get("duration", 0) >= 1000:
            held.append(im.convert("RGBA").copy())
    return held


def main():
    pack = zipfile.ZipFile(sys.argv[1])
    plain = lambda s: re.sub(r"[^A-Z]", "", s.upper()).replace("L", "I")
    files = {}
    for f in pack.namelist():
        if f.endswith(".png") and "/" in f:
            realm, stem = f[:-4].split("/")
            m = re.fullmatch(r"(.*?)(?: _(\d)_)?", stem)
            files.setdefault(plain(m[1]), []).append((m[1], realm, int(m[2] or 0), f))
    cards = json.loads(pack.read("pack.json"))["drawings"]
    count = {}
    for c in cards:
        count[c["mapId"]] = count.get(c["mapId"], 0) + 1
    pictures = ROOT / "res" / "clocks"
    shutil.rmtree(pictures, ignore_errors=True)
    body = []
    for c in cards:
        c["layouts"] = count[c["mapId"]]
        stem, realm, _, path = next(x for x in files[plain(c["mapId"])] if x[2] == c["variant"])
        name, realm, layout = NAMES.get(stem, stem), REALMS.get(realm, realm), layout_of(c)
        folder = pictures / realm
        folder.mkdir(parents=True, exist_ok=True)
        held = floors_of(pack.read(path))
        files_of = []
        for k, im in enumerate(held, 1):
            file = folder / (name + (f" (Layout {layout})" if layout else "") + (f" (Floor {k})" if len(held) > 1 else "") + ".png")
            if len(held) == 1:
                file.write_bytes(pack.read(path))
            else:
                im.save(file, optimize=True)
            files_of.append(file.relative_to(ROOT / "res").as_posix())
        body.append((realm, name, layout, encode(c, name, realm, layout), files_of))
    for extra in (".credit", "README.txt"):
        (pictures / extra).write_bytes(pack.read(extra))
    body.sort(key=lambda b: (b[1].removeprefix("The "), b[2]))
    data = b"CLK2" + struct.pack("<H", len(body)) + b"".join(b[3] for b in body)
    (ROOT / "res" / "clocks.bin").write_bytes(data)
    rows = [f'PICTURE_{n}_{k} RCDATA "{file}"' for n, b in enumerate(body) for k, file in enumerate(b[4])]
    (ROOT / "res" / "pictures.rc").write_text("// Made by tools/make_data.py: the clock, by its place in clocks.bin, and the floor.\n" + "\n".join(rows) + "\n", encoding="utf-8")
    print(len(body), "clocks,", len(data), "bytes;", len(rows), "pictures")
    for realm, name, layout, _, _ in body:
        print(f"  {name}{' ' + str(layout) if layout else ''}  |  {realm}")


main()

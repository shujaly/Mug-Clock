"""Makes res/app.ico. Usage: python make_icon.py <dev.exe> <app.ico>"""
import io, pathlib, struct, subprocess, sys, tempfile

with tempfile.TemporaryDirectory() as folder:
    subprocess.run([str(pathlib.Path(sys.argv[1]).resolve()), "icon", folder], check=True)
    pictures = sorted(pathlib.Path(folder).glob("*.png"), key=lambda p: int(p.stem))
    out, body = io.BytesIO(), b""
    out.write(struct.pack("<HHH", 0, 1, len(pictures)))
    for p in pictures:
        size, data = int(p.stem) % 256, p.read_bytes()
        out.write(struct.pack("<BBBBHHII", size, size, 0, 0, 1, 32, len(data), 6 + 16 * len(pictures) + len(body)))
        body += data
    pathlib.Path(sys.argv[2]).write_bytes(out.getvalue() + body)

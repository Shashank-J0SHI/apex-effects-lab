"""Compare this app with recordings of Apex Light. Reads files only.

    python tests/compare_captures.py [folder with the .pcap clips]
"""
import json, pathlib, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent.parent
CAPTURE = HERE.parent / "usb-capture"
sys.path.insert(0, str(CAPTURE))
from analyze import packets

EXE = HERE / "build" / "EffectsLab.exe"
CLIPS = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else CAPTURE / "clips"


def frames(clip):
    """Yield the four raw packets of every complete frame."""
    group = []
    for *_, kind, from_dev, data in packets(clip):
        if kind != 1 or from_dev or not data:
            continue
        group.append(data)
        if data[1:3] == b"\xff\xff":
            if len(group) == 4:
                yield group
            group = []


def colors(frame):
    raw = b"".join(p[3:63] for p in frame[:3])[:150]
    return b"".join(bytes((raw[i + 1], raw[i], raw[i + 2])) for i in range(0, 150, 3))


def app(tmp, mode, text):
    a, b = tmp / f"{mode}.in", tmp / f"{mode}.out"
    a.write_text(text)
    subprocess.run([EXE, mode, a, b], check=True, timeout=60)
    return b.read_text().split("\n")[:-1]


failed = total = 0
seen = {}
with tempfile.TemporaryDirectory() as d:
    tmp = pathlib.Path(d)
    for clip in sorted(CLIPS.glob("*.pcap")):
        real = list(frames(clip))
        if not real:
            continue
        seen[clip.stem] = [colors(f) for f in real]
        ours = app(tmp, "--encode", "".join(c.hex() + "\n" for c in seen[clip.stem]))
        same = sum(o.split() == [p.hex() for p in f] for o, f in zip(ours, real))
        ok = same == len(real) == len(ours)
        failed += not ok
        total += len(real)
        print(f"{'ok  ' if ok else 'FAIL'} packets  {clip.stem:22} {same}/{len(real)} frames identical")

    white = 0xFFFFFF
    for clip, s in {
        "red": dict(effect="SingleColor", colors=[0x0000FF], seconds=1),
        "white-25": dict(effect="SingleColor", colors=[white], brightness=25, seconds=1),
        "lights-off": dict(effect="LightsOff", seconds=1),
        "breathing-white": dict(effect="Breathing", speed=100, custom={"colors": [white]}, seconds=8),
        "rainbow-wave": dict(effect="RainbowWave", speed=40, slider2=10, seconds=12),
    }.items():
        if clip not in seen:
            continue
        ours = {bytes.fromhex(x) for x in app(tmp, "--dump", json.dumps(s))}
        # The start moment differs, so match each recorded frame to our closest one.
        worst = max(min(max(abs(a - b) for a, b in zip(r, o)) for o in ours) for r in set(seen[clip]))
        ok = worst <= 8
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} effect   {clip:22} largest difference {worst} of 255")
print(f"{total} recorded frames, {failed} failed checks")
sys.exit(bool(failed or not total))

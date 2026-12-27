"""Build and verify the loose vehicle fittings used by PalmCoachwork.inl.

Examples, from the repository root:
  python3 Tools/Vehicles/coach.py verify
  python3 Tools/Vehicles/coach.py fit --reference /path/to/shells --out /path/to/kits
  python3 Tools/Vehicles/coach.py verify --out /path/to/kits --model Scythe
"""

import argparse
import importlib
import struct
import zlib
from pathlib import Path

import numpy as np

# IDs are serialized. Append new models without moving the original three.
SHELLS = {"Solano": "Meteora", "Cinder": "Scythe", "Sable": "Vespera"}
MODELS = ("Scythe", "Meteora", "Vespera", *SHELLS)
PIECES = ("body", "driver", "passenger", "light guides")
LAYOUT = np.dtype([("position", "<i2", 3), ("normal", "<i2", 3), ("surface", "u1", 5)])


def require(ok, rule):
    if not ok:
        raise ValueError(rule)


def verify(data, model):
    """Check byte ranges, transforms, section assignments and triangles after quantization."""
    require(16 <= len(data) <= 8 * 1024 * 1024, "file size")
    magic, kind, checksum, words = struct.unpack_from("<4sIII", data)
    moving = model in ("Scythe", "Vespera", "Cinder")
    expected = b"PHK2" if moving else b"PHK1"
    street = magic == b"PHK3"
    require((street or magic == expected) and MODELS.index(model) == kind, "wrong model or version")
    require(zlib.crc32(data[12:]) == checksum, "checksum mismatch")
    require(words <= 8192 and 16 + 2 * words <= len(data), "seam length")
    seams = np.frombuffer(data, "<i2", words, 16)
    cursor = 0
    while cursor < len(seams):
        require(cursor + 2 <= len(seams), "truncated seam")
        plane, n = map(int, seams[cursor : cursor + 2])
        cursor += 2 + 2 * n
        require(0 <= plane <= 5 and n >= 2 and cursor <= len(seams), "bad seam")
    at = 16 + 2 * words
    total = draws = vertices = 0
    parts = PIECES + (("actuator",) if moving else ())
    if street:
        parts += ("street",)
    for part, label in enumerate(parts):
        require(at + 12 <= len(data), f"missing {label}")
        count, a, b = struct.unpack_from("<III", data, at)
        at += 12
        require(
            3 <= count <= 65535 and 0 < a <= 393216 and b <= 393216 and a % 3 == b % 3 == 0,
            f"{label}: dimensions",
        )
        require(part != 3 or b > 0, "missing red guide")
        end = at + count * LAYOUT.itemsize + 2 * (a + b)
        require(end <= len(data), f"{label}: truncated")
        v = np.frombuffer(data, LAYOUT, count, at)
        p = v["position"].astype(np.float64)
        n = v["normal"].astype(np.float64) / 32767.0
        require(
            (abs(p[:, :2]) <= [26000, 13000]).all() and p[:, 2].min() >= -100 and p[:, 2].max() <= 15000,
            f"{label}: position",
        )
        if part in (1, 2):
            require((p[:, 1] * (-1 if part == 1 else 1) > 0).all(), f"{label}: wrong side")
        require(np.max(abs(np.sum(n * n, axis=1) - 1.0)) <= 0.01, f"{label}: normal")
        tri = np.frombuffer(data, "<u2", a + b, at + count * LAYOUT.itemsize).reshape(-1, 3)
        require(int(tri.max()) < count, f"{label}: vertex index")
        x, y, z = p[tri].transpose(1, 0, 2)
        normal = np.cross(z - x, y - x)
        area2 = np.linalg.norm(normal, axis=1)
        require((area2 > 2.0).all(), f"{label}: zero-area triangle")
        if b:
            require(
                len(np.intersect1d(tri[: a // 3], tri[a // 3 :])) == 0,
                f"{label}: two finishes on one vertex",
            )
        if label == "actuator":
            require(np.min(p[:, 1]) < 0 < np.max(p[:, 1]), "missing half of moving assembly")
            if model == "Vespera":
                require(
                    np.min(p[:, 0]) > 14500 and np.max(p[:, 0]) < 20000 and b, "lamps outside the bonnet"
                )
            else:
                require(np.max(p[:, 0]) < -19000 and np.min(p[:, 2]) > 9500, "flap outside rear wing")
        if part == 3:
            for idx in [tri[: a // 3], tri[a // 3 :]]:
                require(np.min(p[idx, 1]) < 0 < np.max(p[idx, 1]), "light missing on one side")
        if label == "body":
            original = count, a, b
        if label == "street":
            v0, a0, b0 = original
            require(count <= v0 and a + b < a0 + b0 and bool(b0) == bool(b), "street mesh contract")
        else:
            # The driver submits one level at a time. Report the close view.
            total += (a + b) // 3
            draws += 1 + int(b > 0)
            vertices += count
        at = end
    require(at == len(data), "trailing data")
    return vertices, total, draws


def fit(folder, model):
    from bake import Car
    from distance_mesh import Body

    with np.load(folder / (SHELLS.get(model, model) + ".npz"), allow_pickle=False) as ref:
        vertices = ref["vertices"]
        indices = ref["triangles"]
        require(
            vertices.ndim == 2 and vertices.shape[1] == 3 and np.isfinite(vertices).all(),
            "expected XYZ vertices",
        )
        require(
            indices.ndim == 2 and indices.shape[1] == 3 and np.issubdtype(indices.dtype, np.integer),
            "expected triangle indices",
        )
        require(indices.min() >= 0 and indices.max() < len(vertices), "shell triangle outside reference")
        span = np.ptp(vertices, axis=0)
        require(
            (span >= [400, 160, 75]).all() and (span <= [510, 230, 155]).all(),
            "expected car coordinates in cm",
        )
        car = Car(vertices, indices)
    car.body = Body()
    importlib.import_module(model.lower()).fit(car)
    return car.body.append_to(car.encode(MODELS.index(model)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("fit", "verify"))
    parser.add_argument("--reference", type=Path)
    parser.add_argument(
        "--out", type=Path, default=Path(__file__).resolve().parents[2] / "Resources/PalmDetail"
    )
    parser.add_argument("--model", choices=MODELS, action="append")
    args = parser.parse_args()
    if args.action == "fit" and args.reference is None:
        parser.error("fit requires --reference with measured Scythe, Meteora and Vespera .npz shells")
    for model in args.model or MODELS:
        dst = args.out / (model + ".phc")
        data = fit(args.reference, model) if args.action == "fit" else dst.read_bytes()
        v, t, d = verify(data, model)
        if args.action == "fit":
            dst.parent.mkdir(parents=True, exist_ok=True)
            temporary = dst.with_suffix(".phc.new")
            temporary.write_bytes(data)
            temporary.replace(dst)
        print(f"{model}: {v:,} vertices, {t:,} triangles, {d} sections, {len(data):,} bytes")


if __name__ == "__main__":
    main()

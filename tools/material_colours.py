"""Edit an embedded GLB's materials with F5 or explicit sRGB colours."""
import argparse
import copy
import io
from pathlib import Path
import re
import secrets
import struct
import time

from prepare_character import check, read, write


def linear(x):
    x /= 255
    return x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4


def srgb(x):
    return round(255 * (12.92 * x if x <= .0031308 else 1.055 * x ** (1 / 2.4) - .055))


def catalog(doc):
    rows = {}
    for i, mat in enumerate(doc.get("materials", [])):
        pbr = mat.get("pbrMetallicRoughness", {})
        factor = pbr.get("baseColorFactor", [1.] * 4)
        check(isinstance(factor, list) and len(factor) == 4 and
              all(type(x) in (float, int) and 0 <= x <= 1 for x in factor), "Bad material factor")
        label = str(mat.get("name") or f"Material {i + 1}")
        label = "".join(c if " " <= c <= "~" and c not in "|\\" else " " for c in label)
        name = " ".join(label.split())[:52] or f"Material {i + 1}"
        rows[i] = (bytes(map(srgb, factor[:3])).hex().upper(), name)
    check(rows, "No explicit materials in this GLB")
    return rows


def pick(items, index):
    check(type(index) is int and 0 <= index < len(items), "Invalid texture reference")
    return items[index]


def dye(doc, buf, pbr, regions, replacement=None, overlay=None):
    """Clone a base map for one material, retaining UV transforms, sampler and alpha."""
    import numpy as np
    from PIL import Image

    info = pbr["baseColorTexture"]
    texture = copy.deepcopy(pick(doc["textures"], info["index"]))
    check(not texture.get("extensions"), "Use an embedded PNG or JPEG texture")
    image = pick(doc["images"], texture["source"])
    view = pick(doc["bufferViews"], image["bufferView"])
    off, size = view.get("byteOffset", 0), view["byteLength"]
    check(view["buffer"] == 0 and type(off) is type(size) is int and off >= 0 and
          0 < size <= 32 << 20 and off + size <= doc["buffers"][0]["byteLength"], "Invalid image range")
    if replacement is not None:
        check(0 < Path(replacement).stat().st_size <= 32 << 20, "Texture exceeds 32 MiB")
    source = replacement if replacement is not None else io.BytesIO(buf[off:off + size])
    with Image.open(source, formats=["PNG", "JPEG"]) as im:
        check(max(im.size) <= 4096 and getattr(im, "n_frames", 1) == 1, "Use a single image up to 4096 square")
        pixels = np.array(im.convert("RGBA"))
    used = np.zeros(pixels.shape[:2], dtype=bool)
    for rgb, mask in regions:
        active = pixels[:, :, 3] > 0
        if mask is not None:
            with Image.open(mask, formats=["PNG"]) as m:
                check(m.size == (pixels.shape[1], pixels.shape[0]) and m.mode in ("L", "1")
                      and m.n_frames == 1, "Use a matching grayscale PNG mask")
                active &= np.asarray(m.convert("L")) >= 128
        check(active.any(), "No visible pixels selected")
        check(not (used & active).any(), "Region masks overlap on visible pixels")
        used |= active
        samples = pixels[active, :3]
        delta = samples[:, 0] * np.float32(.299)
        delta += samples[:, 1] * np.float32(.587)
        delta += samples[:, 2] * np.float32(.114)
        # Anchor both middle samples. Averaging them first shifts the median
        # after clipping, especially for black, white and saturated colours.
        lo, hi = (delta.size - 1) // 2, delta.size // 2
        middle = np.partition(delta, (lo, hi))
        delta -= np.clip(delta, middle[lo], middle[hi])
        del samples, middle
        for channel, target in enumerate(rgb):
            pixels[:, :, channel][active] = np.clip(np.rint(target + delta), 0, 255)
    # Bake the original linear multiplier into the untouched area of a masked map.
    # Without this, setting the factor to neutral also changes the rest of the face.
    factor = pbr.get("baseColorFactor", [1.] * 4)
    for channel in range(3):
        plane = pixels[:, :, channel]
        if replacement is None and factor[channel] != 1:
            lut = np.array([srgb(linear(x) * factor[channel]) for x in range(256)], dtype=np.uint8)
            plane[~used] = lut[plane[~used]]
    if overlay is not None:
        check(0 < Path(overlay).stat().st_size <= 32 << 20, "Overlay exceeds 32 MiB")
        with Image.open(overlay, formats=["PNG"]) as layer:
            check(layer.size == (pixels.shape[1], pixels.shape[0]) and layer.n_frames==1
                  and "A" in layer.getbands(), "Use a single matching RGBA PNG for the overlay")
            rgba=np.asarray(layer.convert("RGBA"))
            check(rgba[:,:,3].any(), "Overlay is fully transparent")
            # Preserve the original silhouette. Transparent artwork changes no texels.
            weight=rgba[:,:,3:4].astype(np.float32)/255
            pixels[:,:,:3]=np.rint(pixels[:,:,:3]*(1-weight)+rgba[:,:,:3]*weight).astype(np.uint8)
    stream = io.BytesIO()
    Image.fromarray(pixels).save(stream, format="PNG")
    raw = stream.getvalue()
    check(len(buf) + len(raw) <= 120 << 20, "Edited textures exceed the GLB size limit")
    doc["bufferViews"].append(dict(buffer=0, byteOffset=len(buf), byteLength=len(raw)))
    buf.extend(raw)
    doc["buffers"][0]["byteLength"] = len(buf)
    buf.extend(bytes(-len(buf) % 4))
    doc["images"].append(dict(bufferView=len(doc["bufferViews"]) - 1, mimeType="image/png"))
    texture["source"] = len(doc["images"]) - 1
    doc["textures"].append(texture)
    info["index"] = len(doc["textures"]) - 1
    pbr["baseColorFactor"] = [1., 1., 1., factor[3]]


def targets(doc, regions):
    rows = catalog(doc)
    grouped = {}
    for key in regions:
        index, name = key
        check(index in rows and re.fullmatch(r"[A-Za-z0-9 _-]{1,32}", name)
              and name == name.strip(), "Use INDEX:Name for each region")
        check("baseColorTexture" in doc["materials"][index].get("pbrMetallicRoughness", {}),
              "Regions require a base texture")
        grouped.setdefault(index, []).append(key)
    result = {}
    for i, (value, label) in rows.items():
        if i in grouped:
            for key in grouped[i]:
                result[key] = (value, f"{key[1]} ({i} {label})"[:52])
        else:
            result[i] = (value, label)
    return result


def apply(doc, data, edits, masks=None, regions=None, textures=None):
    masks = masks or {}
    regions = regions or {}
    textures = textures or {}
    rows = targets(doc, regions)
    check((edits or textures) and edits.keys() <= rows.keys() and masks.keys() <= edits.keys()
          and textures.keys() <= catalog(doc).keys(), "Unknown or missing edit")
    grouped = {}
    for key, value in edits.items():
        check(re.fullmatch("[0-9A-Fa-f]{6}", value), "Use six sRGB hex digits")
        i = key[0] if key in regions else key
        grouped.setdefault(i, []).append((bytes.fromhex(value), regions.get(key, masks.get(i))))
    for i in sorted(grouped.keys() | textures.keys()):
        pbr = doc["materials"][i].setdefault("pbrMetallicRoughness", {})
        if "baseColorTexture" in pbr:
            dye(doc, data, pbr, grouped.get(i, []), textures.get(i))
        else:
            check(i not in masks and i not in textures, "Masks and replacements require a base texture")
            rgb, _ = grouped[i][0]
            alpha = pbr.get("baseColorFactor", [1.] * 4)[3]
            pbr["baseColorFactor"] = [linear(x) for x in rgb] + [alpha]


def choices(items, named=False):
    result = {}
    for arg in items:
        key, sep, value = arg.partition("=")
        number, colon, name = key.partition(":")
        check(sep and re.fullmatch("[0-9]{1,6}", number) and value and (not colon or named and name),
              "Use INDEX=VALUE or INDEX:Name=VALUE")
        slot = (int(number), name) if colon else int(number)
        check(slot not in result, "Duplicate target")
        result[slot] = value
    return result


def exchange(folder, rows, timeout=900, *, stock=False):
    check(folder.is_dir() and 1 <= len(rows) <= 96, "F5 needs a plugins folder and 1 to 96 materials")
    ticket = secrets.token_hex(16)
    request = folder / "modmee_materials.tsv"
    reply = folder / f"modmee_rgb_{ticket}.txt"
    content = ticket + ("\n@stock\n" if stock else "\n") + "".join(f"{value}\t{name}\n" for value, name in rows.values())
    with request.open("x", encoding="ascii", newline="\n") as f:
        f.write(content)
    try:
        print("F5 > Face or Character > Stock RGB. Export writes shared copies only." if stock else
              "Open F5 > Character > Imported materials, edit colours and choose Export colours.", flush=True)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if reply.is_file():
                with reply.open("r", encoding="ascii") as f:
                    lines = f.read(4097).splitlines()
                check(len(lines) == len(rows) + 1 and lines[0] == ticket and
                      all(re.fullmatch("-|[0-9A-F]{6}", v) for v in lines[1:]), "Invalid colour response")
                result = {key: value for key, value in zip(rows, lines[1:]) if value != "-"}
                reply.unlink()
                return result
            time.sleep(.25)
        raise ValueError("F5 edit timed out")
    finally:
        if request.is_file() and request.stat().st_size == len(content) and request.read_bytes() == content.encode():
            request.unlink()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--plugins", type=Path, help="Open a session in the F5 Character tab")
    mode.add_argument("--set", dest="edits", metavar="INDEX=RRGGBB", action="append")
    parser.add_argument("--mask", metavar="INDEX=FILE.png", action="append", default=[])
    parser.add_argument("--region", metavar="INDEX:Name=MASK.png", action="append", default=[],
                        help="Give one area of a shared texture its own wheel. Repeat for other areas.")
    parser.add_argument("--texture", metavar="INDEX=IMAGE", action="append", default=[],
                        help="Replace a base map with a PNG or JPEG in the output copy")
    args = parser.parse_args()
    try:
        doc, data = read(args.model)
        regions = choices(args.region, named=True)
        check(all(isinstance(key, tuple) for key in regions), "Use INDEX:Name=MASK.png")
        rows = targets(doc, regions)
        for i, (code, name) in rows.items():
            key = f"{i[0]}:{i[1]}" if isinstance(i, tuple) else str(i)
            print(f"{key:>3}  #{code}  {name}")
        textures = choices(args.texture)
        if not args.output and not (args.plugins or args.edits or args.mask or textures):
            return
        check(args.output and not args.output.exists(), "Choose a new output GLB")
        masks = choices(args.mask)
        check(masks.keys() <= rows.keys(), "Unknown mask material")
        if args.plugins:
            edits = exchange(args.plugins, rows)
        else:
            edits = choices(args.edits or [], named=True)
        apply(doc, data, edits, masks, regions, textures)
        write(args.output, doc, data)
        print(f"Wrote {args.output}")
    except (ValueError, OSError, TypeError, KeyError, IndexError, AttributeError, struct.error, ImportError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()

"""LinkoArts: a 64 x 64 mark of the map from our white sign on nothing (UI session's art, 1024 x 1024 PNG).

    python mark.py <sign.png> <the game's mark it stands for>   ->  icons/<mark>.png

The game's marks fill about 48 of the 64 pixels, so the sign is brought to 50 in its longer side.
"""
import sys
from pathlib import Path

from PIL import Image

sign = Image.open(sys.argv[1]).convert("RGBA").getchannel("A")
sign = sign.crop(sign.getbbox())
k = 50 / max(sign.size)
sign = sign.resize((round(sign.width * k), round(sign.height * k)), Image.LANCZOS)
mask = Image.new("L", (64, 64), 0)
mask.paste(sign, ((64 - sign.width) // 2, (64 - sign.height) // 2))
out = Image.new("RGBA", (64, 64), (255, 255, 255, 0))
out.putalpha(mask)
to = Path(__file__).parent / "icons" / f"{sys.argv[2]}.png"
out.save(to)
print(to.name, "sign", sign.size)

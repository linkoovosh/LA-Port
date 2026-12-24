# Wardrobe catalog: credits and licences

The single-piece fallback in `source/src/layer_equip_1021.inc` uses the game item protocol
documented by nvianin and [Kerosene](https://github.com/ACDevkit/Kerosene/blob/main/src/metaped.cpp).
[Villain Wear](https://github.com/Villain-GH/Vodka-Villain-Wear/blob/main/SOURCES.md)
provided the reference for combining outfit and individual item changes.

The editor's wardrobe pages (hair, beards, makeup, nails, tattoos, clothes, jewellery and accessories) use a
catalog of the game's named wardrobe pieces: `source/src/wardrobe.inc`, about 6,300 pieces in 43 kinds.

It is generated from the wardrobe catalog of **VISE** by letilav0 (`plugins/vise-menu/src/wardrobe_catalog_data.hpp`),
which is derived from the wardrobe catalog of **Kerosene** by ACDevkit and the Kerosene contributors
(`src/wardrobe_catalog.inc`, https://github.com/ACDevkit/Kerosene). Both are under the MIT License; their notices follow.

The extended model list in `plugins/modmee_people.txt` uses game model identifiers
from [Kerosene's ped list](https://github.com/ACDevkit/Kerosene/blob/main/data/peds.txt)
and was checked against [Menyoo DX12 v4.1.2](https://github.com/joeplenty/menyoo-dx12/releases/tag/v4.1.2)
by full 64-bit model key. Modmee generates its own display labels. No game meshes or textures are included.

The option that shows imported clothes in the game's own wardrobe (`source/src/vise_wardrobe.hpp` and
`source/src/vise_wardrobe.inc`) calls the wardrobe functions that VISE 0.9.5 offers to plugins. Their hashes, arguments and
return codes come from VISE's documentation (`docs/native-wardrobe-store.md`) and its source. No VISE code is copied there.

## VISE

```
MIT License

Copyright (c) 2026 letilav0

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Kerosene

Korean item names and color variants in the Korean menu pack use the matching entries from [Kerosene’s Korean locale](https://github.com/ACDevkit/Kerosene/blob/dc151df/data/locales/ko-KR.ini).

```
MIT License

Copyright (c) 2026 ACDevkit and the Kerosene contributors (https://github.com/ACDevkit/Kerosene, https://kerosene.gg)

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

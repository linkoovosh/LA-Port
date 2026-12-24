# VicePeds notice

**The character and clothes importers in Modmee 0.42.0 build on [VicePeds](https://github.com/FrosttysBots/VicePeds) by FrosttysBots.** Thank you to FrosttysBots for publishing the custom character loader, its importer and its research notes under the MIT licence.

Reviewed revision: `69f3998` ("VicePeds 1.0.6"). Only source files and notes were read. No VicePeds binaries, assets, skeleton data or scripts are included or run.

## What Modmee adapted

- **Bone names** (`importer/src/bonemap.js`): the word lists for joints and sides, the numbered-spine rule and the Japanese bone names. They live in `tools/characters/tools/bones.py`, rewritten and extended for the rigs in Modmee's own tests.
- **The far-away boxes** (`tools/zdd/NOTES.md`, `tools/zdd/writer.py`, `tilted_boxes`): where a game piece keeps one box per mesh, and that the game squeezes what it draws from about 15 m on into that box. Modmee's own writers in `tools/characters/gta6imp/writer.py`, `tools/clothing/app/gta6imp/writer.py` and `source/src/garment_studio/gs_drawable.hpp` now write these boxes for every imported character and garment.

- **What a group of triangles tells the game** (`tools/zdd/NOTES.md`, `tools/zdd/writer.py`): where each group of up to 128 triangles keeps the sphere around it and the way it faces, by which the game decides whether to draw it. The same three Modmee writers now give every group its own sphere.

Everything else in the importers is Modmee's own or named in the other notices.

## Licence

VicePeds is distributed under the MIT licence:

> MIT License
> 
> Copyright (c) 2026 FrosttysBots
> 
> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to deal
> in the Software without restriction, including without limitation the rights
> to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
> copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
> 
> The above copyright notice and this permission notice shall be included in all
> copies or substantial portions of the Software.
> 
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
> SOFTWARE.

Modmee as a whole is distributed under the GPL-3.0; see [LICENSE](LICENSE).

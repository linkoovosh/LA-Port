# FurrVI and VicePeds

Modmee reads files that **FurrVI Studio** and **VicePeds** write. It also saves the garments and characters you imported into
Modmee as `.glb` files, laid out so that FurrVI Studio can open them. It is not made, endorsed or supported by either of them.

## FurrVI

FurrVI Studio, its launcher and its F4 menu are by the FurrVI team. No code, picture, model or other file of theirs is part
of Modmee. The layout of the files (the list of saved looks, the body and garment projects and the models in them) and which
pieces of a saved look the F4 menu puts on were learned from the sources FurrVI publishes and ships. Modmee's readers, checks
and tests are its own work, and its test files are made up. Modmee only reads FurrVI's folders and never writes into them.

## VicePeds

[VicePeds](https://github.com/FrosttysBots/VicePeds) is by **FrosttysBots**, MIT licence. The layout of its `.character`
files, the axes and the joint names of its importer's models come from its source. So do the names and places of the main
joints in the `.glb` files Modmee saves (`source/src/garment_studio/gs_export.hpp`).

```
MIT License

Copyright (c) 2026 FrosttysBots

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

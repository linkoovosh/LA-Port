# Offline character material experiment

Use a local GLB and the same verified FR1 reference directory as the character converter. Choose a new output directory for each run.

```sh
python -B tools/characters/multimaterial.py model.glb refs output
python -B tools/characters/check_multimaterial.py output --compare model.glb refs
```

The first command produces a private bank, three drawables covering four detail levels, source images and a material manifest. Each opaque material gets its own BC1 colour texture with ten mip levels. The original embedded colour images are stored unchanged alongside the output. A zero-specular diffuse-only specular/glossiness material is supported. Other material maps are recorded where present. The game shader still uses the carrier's neutral surface. Transparent materials and vertex tints need other paths.

The second command checks the output, including deliberate in-memory corruption of the material and LOD links. The optional comparison samples the decoded high-detail mesh at triangle centres. It requires an undressed textured GLB with unmodified colour factors, matching sampler axes and no dropped vertices. It measures colour error in nominal 8-bit RGB values. It cannot measure scene lighting or specular response.

For a local decoded garment, add `--fit-native VIRTUAL_SIZE,GEOMETRY=FILE.zdd` to the converter and use the matching `--native-texture` if available. Run the checker without `--compare` on layered output. The converter can move garment vertices in the bind pose. Check `credit.clothes` in the manifest for outstanding intersections. Motion can reveal further clipping.

Keep this output separate from installed slots. The RC5 runtime verifies a single colour binding. F5's game wardrobe uses ordinary streamed items on the disposable visual copy. It does not run this offline converter or persist those overlays in a body fit.

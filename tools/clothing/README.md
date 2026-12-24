# Custom clothing in F5

Modmee 0.42.4 includes **F5 → Clothes → Custom clothing**. It picks, fits, previews, recolours, saves and wears a garment entirely inside F5, without Python or any setup on the command line. See [GARMENT-STUDIO.md](../../GARMENT-STUDIO.md). The AutoFit route below remains available unchanged for existing setups. Custom clothing can also reuse AutoFit's game files read-only.

# Import clothing with AutoFit

AutoFit adds a wearable to the current session on Jason or Lucia. It fits the model to the selected body and reuses a game material. Start with a single garment in a self-contained GLB. Colours, textures, fabric simulation and full outfits from the source model do not transfer. A successful fit can still clip, disappear or fail when the game loads it.

## Set up once

Install Modmee first and close the game before installing or updating the converter. Use the **plugins** folder containing `modmee.asi`, the **game data** folder containing `packs.rpf` and your own **vicerpf.exe** with support for `ls --json` and `extract -p` on nested archives. Use 64-bit Python 3.11 or 3.12 with pip. The separate converter setup downloads binary wheels for NumPy, SciPy and trimesh into its own environment. For offline setup add `--wheelhouse "C:\Wheels"` pointing to a local folder of compatible wheels.

From the root of the extracted Universal ZIP, change the three example paths and run this PowerShell command.

```powershell
python -IB tools\clothing\setup.py --plugins "C:\Runner\plugins" --game "C:\GameData" --vicerpf "C:\Tools\vicerpf.exe"
```

Setup creates `plugins\modmee_conv`. It reads local fitting data from game build 1.0.2.1, checks that the required files exist and marks the converter ready. It leaves the game archives alone. Keep Python installed. Do not share the generated folder. The regular editor and Tattoo Studio work without this setup.

## Add a garment

1. Put a trusted garment file in `Documents\Modmee\Import`. The editor can open this folder. Use a short filename such as `black-vest.glb`. A descriptive name helps when the shape is ambiguous. The converter accepts OBJ, GLB, glTF with local buffers, garment-only VRM and FBX via a local Blender install. Use files no larger than 96 MiB.
2. In free roam, open **F5 → Clothes → Import clothing**, choose the file and select the body. Wait for **Ready**. Close F5 to add the converted kit.
3. Reopen **Clothes → My imports**, pick the new card and close F5. Check the fit while moving. Imports require an available game slot. Avoid updating or swapping plugins while imported items are active.

If a fit fails, check `modmee_conv\kit\ingame` for the job's `conv.log` and `af\result.json`. Use a shorter installation path if the loader rejects a long filename. To disable the converter, close the game and move `modmee_conv` outside the plugins folder. Setup refuses to overwrite an existing folder, including a partial install. Move that folder aside before retrying.

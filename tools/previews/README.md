# Local wardrobe pictures

The Windows installer can build transparent 192 × 192 wardrobe cards from a local 1.0.2.1 installation. This is optional. Install the editor first, then choose **Build pictures** with the game and its launcher closed. Select the data folder containing `AppxManifest.xml`, `game_scarlett_master.exe`, `packs.rpf` and `data.rpf`. Use a fixed local drive. Keep at least 20 GiB free on the system drive.

After confirmation, the installer obtains Python, Pillow, Node.js, Three.js and SixNG from the URLs in [Pictures.cs](../../installer/Pictures.cs). The installer checks SHA-256 digests and keeps the tools under `%LOCALAPPDATA%\Modmee\PreviewTools-1`. It uses an installed Edge or Chrome with WebGL2 and an isolated temporary browser profile. It installs no system packages. Rendering uses a local loopback connection. The first build can take tens of minutes. No upload, screenshot, camera movement or gameplay hook is needed.

On Windows the browser can hand off from its first process to another one. The renderer then waits for its own completion or silence, not for that first process, and closes the browser through its loopback DevTools endpoint before the temporary profile is removed.

The installer processes watches, necklaces, earrings, bracelets and rings before the remaining story wardrobe. The catalogue pictures represent the item and colour. Different wear states may share one image. Hair uses a neutral head. Some NPC-only items, tattoos and other unsupported styles keep their labels. Geometry, lighting, patterns and colour can differ from the game.

**Pause** stops the worker. Run **Build pictures** again to reuse verified checkpoints. A game or runner detected by executable name also stops the worker. A renamed executable may go undetected. Keep the launcher closed. A partial run may leave scratch files under `%LOCALAPPDATA%\Modmee\LocalCards`. The cache includes private game-derived data. Do not share that folder or a generated picture pack.

On success, the tool publishes a checked pack to `plugins\modmee_thumbs\stock.msc` beside the installed editor. A previous pack is preserved as `stock-<sha256>.bak`. The installer’s plugin Undo leaves user-generated files alone. To restore an older pack, close the game, preserve the current file and copy the selected backup to `stock.msc`. Start the game and open F5. **Settings → Pictures → Local item pictures** controls display. The default `stock_cards=2` uses stock cards first. Use 1 for older body pictures first or 0 to ignore stock cards.

## If rendering stops

Preview fix 1 retries the same exported batch in software mode, then tries another detected browser if available. The next batch starts with the last working choice. An explicit `--browser` restricts retries to that executable. Browser profiles are temporary. If rendering still stops, record the browser, mode and first error shown in the installer. Keep your local cache. Updated scripts can cause pictures to rebuild while retaining the verified game index.

## If a download stops

For a secure channel error at `Getting python.zip` in 0.37.1, extract the corrected installer package to a fresh folder. Close the game and launcher, open the new installer, select the existing VISE folder and choose **Build pictures**. You can keep your installed editor. The installer uses the Windows TLS defaults and retries a failed negotiation once with TLS 1.2. It verifies certificates and SHA-256 hashes. If it still fails, record the file name, host and error shown in the installer. Check the Windows clock, updates and HTTPS proxy settings.

## Offline developer use

From a source checkout, supply 64-bit Python 3.11+ with Pillow, Node 22+, the official SixNG 0.49.0 Windows x64 ZIP and standalone Three.js r169 module. Put the last two beside `previews.py` or pass `--six-zip` and `--three`. For a local test run from the checkout root, use the following command.

```powershell
python -I -B tools/previews/previews.py --game 'E:\Games\VI' --source . --body both --slots watch,neck,ears,bracelet,ring --story
```

Without `--plugins`, output stays in the private cache. The installer supplies that option automatically. Use `--runner` for an extra process name. The CLI also supports `--all` for an extended NPC pass requiring the full source checkout and at least 40 GiB free. This is outside the installer workflow.

The pack reader displays the catalogue layer for an item ID and body. Exact variant shards in the private build cache are separate. Never use a non-default shard as the whole wardrobe. The scripts are GPL-3.0-or-later with the credits in the project root, including KLVS and Z-ROX. Third-party tools retain their respective licences.

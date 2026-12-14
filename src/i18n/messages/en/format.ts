// Shared labels and wording from src/lib (format.ts, compat.ts, theme.ts).
export default {
  /** Short job stages, by the launcher's stage_kind. */
  stage: {
    downloading: "Downloading",
    building: "Building",
    warming: "Warming up",
    installing_tools: "Installing tools",
    uninstalling: "Uninstalling",
    moving: "Moving",
    importing: "Importing",
    playing: "Playing",
  },
  /** Graphics modes (MODES in src/lib/format.ts). */
  mode: {
    fast: { label: "Fast", detail: "Series S at half scale, memory saver on: for 8 GB cards or 16 GB of RAM" },
    balanced: { label: "Balanced", detail: "Series S at three quarters, fit to your screen" },
    best: { label: "Best quality", detail: "Series X at full resolution, fit to your screen" },
  },
  /** Output resolutions (OUTPUTS); the others are written as numbers ("1080p"). */
  output: {
    default: "Game default",
    screen: "Fit screen (16:9)",
  },
  /** Memory saver levels (MEMORY_SAVERS in src/lib/format.ts). */
  memory: {
    Normal: "Normal",
    Light: "Light (16 GB of RAM)",
    VeryLight: "Very light (softer textures)",
  },
  /** The launcher's looks (THEMES in src/lib/theme.ts). */
  theme: {
    dark: "Dark",
    light: "Light",
    calm: "Calm",
    paws: "Paws",
    winter: "Winter",
  },
  /** The project list's orders (SORTS in src/lib/compat.ts). */
  sort: {
    personalFps: "Personal FPS",
    listing: "VIPortLive order",
    name: "Name",
    fps: "Frame rate",
    stars: "Stars",
    commits: "Recent commits",
  },
  /** How a build suits the player's PC (src/lib/compat.ts). {amount} is a size such as "8 GB". */
  compat: {
    gpu: "Graphics card",
    ram: "System memory",
    vram: "Video memory",
    commit: "Commit limit",
    noCommitUsage: "The author didn't report peak commit",
    commitUnknown: "Commit limit not read on this PC",
    commitAbove: "Above the {amount} peak commit the author reported, with room to spare",
    commitBelow: "Below the {amount} peak commit the author reported, plus a safety margin",
    madeForYours: "Made for {vendor} cards, like yours",
    madeFor: "Made for {cards} cards",
    noCards: "The author hasn't said which cards it runs on",
    noUsage: "No usage reported",
    reported: "The author reported about {amount}",
    above: "Above the {amount} the author reported",
    close: "Close to the {amount} the author reported",
    below: "Below the {amount} the author reported",
    unsupportedNote: "No mesh shaders (Shader Model 6.6), which the build needs",
    headline: {
      card: "Made for {cards}: it may not start, or run slowly, on your card.",
      memory: "It may run slowly on your PC: it used more memory on the author's.",
      close: "Close to what your PC has: it may run a little slower than the author's.",
      unsupported: "The build will not start on your graphics card: it lacks mesh shaders (Shader Model 6.6). It needs an NVIDIA RTX 20 or newer, an AMD RX 6000 or newer, or an Intel Arc.",
      oldCpu: "The build will not start on your processor: it lacks instructions the game's code uses. It needs a 4th-generation Intel Core (Haswell, 2013) or newer, or an AMD Ryzen.",
      good: "A good match for your PC, from what its author reported.",
      unknown: "Not enough is known yet to compare it with your PC.",
    },
    warning: {
      unsupported: "{card} is not supported: no mesh shaders (Shader Model 6.6). It needs an NVIDIA RTX 20+, an AMD RX 6000+ or an Intel Arc",
      oldCpu: "{cpu}: no {missing} instructions, which the game's code uses. The game will hang or crash at the start. It needs a 4th-generation Intel Core (Haswell) or newer, or an AMD Ryzen",
      card: "Made for {cards} cards, not {vendor}",
      ram: "Used {used} of memory on the author's PC; yours has {have}",
      vram: "Used {used} of video memory on the author's PC; yours has {have}",
      commit: "Peak commit of {used} on the author's PC; this PC's commit limit is {have}",
      close: "Close to your PC's limits: it may run a little slower",
    },
  },
} as const

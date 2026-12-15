// LinkoArts build's ready-made sets of the Mode tab: which choices each sets, which one suits the
// player's PC, and what the launcher can tell about that PC beforehand. The sets change only the
// picture and speed choices (DLSS, frame generation, shadows, the cap); the panel, the controls and
// the passes stay as the player has them.
import { mainGpu } from "./compat"
import type { LinkoDetail, LinkoMemory, LinkoMode, SystemInfo } from "./types"

export type PresetId = "light" | "balanced" | "smooth" | "quality" | "nodlss"

/** The choices a set makes. */
export type PresetChoices = Pick<LinkoMode, "dlss" | "framegen" | "less_shadows" | "fps_cap">

export interface Preset {
  id: PresetId
  choices: PresetChoices
  /** Needs DLSS frame generation: RTX 40 and newer. */
  framegen: boolean
  /** Needs DLSS: an RTX card. */
  dlss: boolean
}

/** In the order the tab shows them: from the lightest PC to the strongest, then without DLSS. */
export const PRESETS: readonly Preset[] = [
  { id: "light", choices: { dlss: "performance", framegen: "off", less_shadows: true, fps_cap: 0 }, framegen: false, dlss: true },
  { id: "balanced", choices: { dlss: "balanced", framegen: "off", less_shadows: false, fps_cap: 0 }, framegen: false, dlss: true },
  { id: "smooth", choices: { dlss: "balanced", framegen: "on", less_shadows: false, fps_cap: 0 }, framegen: true, dlss: true },
  { id: "quality", choices: { dlss: "quality", framegen: "off", less_shadows: false, fps_cap: 0 }, framegen: false, dlss: true },
  { id: "nodlss", choices: { dlss: "off", framegen: "off", less_shadows: true, fps_cap: 0 }, framegen: false, dlss: false },
]

/** The set `mode` is, or null when it was changed by hand (a set of the player's own). */
export function presetOf(mode: LinkoMode): PresetId | null {
  const same = (c: PresetChoices) =>
    c.dlss === mode.dlss && c.framegen === mode.framegen && c.less_shadows === mode.less_shadows && c.fps_cap === mode.fps_cap
  return PRESETS.find((p) => same(p.choices))?.id ?? null
}

/** `mode` with the set's choices put in. */
export function withPreset(mode: LinkoMode, id: PresetId): LinkoMode {
  const preset = PRESETS.find((p) => p.id === id)
  return preset ? { ...mode, ...preset.choices } : mode
}

/** What the card's name tells: an RTX card's series (20, 30, 40, 50) and class (50, 60, 70, ...). */
export interface Card {
  name: string
  /** The card's maker as the launcher read it. */
  vendor: SystemInfo["gpus"][number]["vendor"]
  nvidia: boolean
  rtx: boolean
  series: number | null
  tier: number | null
  vram_gb: number | null
}

export function cardOf(system: SystemInfo | null): Card | null {
  const gpu = mainGpu(system)
  if (!gpu) return null
  const nvidia = gpu.vendor === "NVIDIA"
  const number = /\bRTX\s*(\d{2})(\d{2})\b/i.exec(gpu.name)
  return {
    name: gpu.name,
    vendor: gpu.vendor,
    nvidia,
    rtx: nvidia && /\bRTX\b/i.test(gpu.name),
    series: number ? Number(number[1]) : null,
    tier: number ? Number(number[2]) : null,
    vram_gb: gpu.vram_gb,
  }
}

/** Whether DLSS frame generation runs on the card: RTX 40 and newer. Null when it is not known. */
export function framegenHere(card: Card | null): boolean | null {
  if (!card) return null
  if (!card.rtx) return false
  return card.series == null ? null : card.series >= 40
}

/**
 * The set that suits the PC. A card that is not an RTX gets the set without DLSS; under 8 GB of
 * video memory or 24 GB of RAM the light set; 12 GB and an xx70 class or higher the quality set;
 * the rest the build's own default. Frame generation is never picked for the player: it is a taste.
 * Null when nothing is known about the PC.
 */
export function suggestedPreset(system: SystemInfo | null): PresetId | null {
  const card = cardOf(system)
  if (!card) return null
  if (!card.rtx) return "nodlss"
  // Windows rounds: 8 GB reads as 7.9-8.0, 32 GB of RAM as 31-32.
  if ((card.vram_gb != null && card.vram_gb < 7.5) || (system?.ram_gb != null && system.ram_gb < 24)) return "light"
  if (card.vram_gb != null && card.vram_gb >= 11.5 && (card.tier ?? 0) >= 70) return "quality"
  return "balanced"
}

/** The game's graphics settings in the order the tab shows them: the game's own first. */
export const DETAILS: readonly LinkoDetail[] = ["game", "high", "medium", "low", "potato"]

/**
 * The game's graphics settings that suit the PC (build 0.21 and newer). Not an RTX card, under 8 GB
 * of video memory or 24 GB of RAM: low; 12 GB and an xx70 class or higher: high; other 8-11 GB
 * cards: medium. Null when nothing is known about the PC. The launcher never sets it by itself.
 */
export function suggestedDetail(system: SystemInfo | null): LinkoDetail | null {
  const card = cardOf(system)
  if (!card) return null
  if (!card.rtx) return "low"
  if ((card.vram_gb != null && card.vram_gb < 7.5) || (system?.ram_gb != null && system.ram_gb < 24)) return "low"
  if (card.vram_gb != null && card.vram_gb >= 11.5 && (card.tier ?? 0) >= 70) return "high"
  return "medium"
}

/** What the launcher recommends for the PC: a ready-made set and the game's graphics. */
export interface Recommended {
  preset: PresetId
  detail: LinkoDetail
}

/** The set and the game's graphics that suit the PC; null when nothing is known about it. */
export function recommendedFor(system: SystemInfo | null): Recommended | null {
  const preset = suggestedPreset(system)
  const detail = suggestedDetail(system)
  return preset && detail ? { preset, detail } : null
}

/** `mode` with the recommended set and game graphics put in. */
export function withRecommended(mode: LinkoMode, r: Recommended): LinkoMode {
  return { ...withPreset(mode, r.preset), detail: r.detail }
}

export type Note = "amd" | "noNvidia" | "noRtx" | "noFramegen" | "lowVram" | "lowRam" | "smallPageFile"

/** What is worth saying about the PC before a start, in the order it matters. */
export function notesFor(system: SystemInfo | null): Note[] {
  const card = cardOf(system)
  const notes: Note[] = []
  if (card?.vendor === "AMD") notes.push("amd")
  else if (card && !card.nvidia) notes.push("noNvidia")
  else if (card && !card.rtx) notes.push("noRtx")
  else if (framegenHere(card) === false) notes.push("noFramegen")
  if (card?.vram_gb != null && card.vram_gb < 7.5) notes.push("lowVram")
  if (system?.ram_gb != null && system.ram_gb < 24) notes.push("lowRam")
  // The game with the build commits 17-22 GB; with the system and the launcher about 26 GB is needed.
  else if (system?.commit_limit_gb != null && system.commit_limit_gb < 28) notes.push("smallPageFile")
  return notes
}

/**
 * The memory saving that suits the PC (build 0.22 and newer), or null when none is needed: with
 * 16 GB of RAM or less the pipelines made ahead are let go; with that and a card of 8 GB or less,
 * textures take less of the card too. Not measured on such PCs yet: a suggestion.
 */
export function suggestedMemory(system: SystemInfo | null): LinkoMemory | null {
  const ram = system?.ram_gb ?? null
  const vram = cardOf(system)?.vram_gb ?? null
  if (ram == null || ram > 17) return null
  return vram != null && vram <= 8.5 ? "all" : "ram"
}

/**
 * LinkoArts build on larp (0.30 and newer): F10 settings for RTX cards by their memory, all with larp's
 * own frame generation (MVFG) at 6x, which works on every RTX card and takes about 21 MB of it. The 8 GB
 * set was tested on an RTX 4060 8 GB with a Ryzen 5 7500F and 32 GB (7 Dec 2026): the card was the limit
 * at every setting; this gave the most real frames with the picture close to the game's. The others are
 * the same idea, lighter below 8 GB and the game's own above 11 GB: not measured. Written to the build's
 * settings.ini, the file F10 keeps. object_detail_distance is larp's lod_scale before build 0.36; the launcher
 * writes it under the name the installed build lists.
 */
const LARP_6X = { frame_generation: "6x", frame_generator: "mvfg" }

/**
 * The frame generation a build on larp gets on this card (9 Dec 2026): larp's own MVFG, which handles it
 * best of the three here and works on every card, while NVIDIA's DLSS frame generation needs an RTX 40 or
 * 50 and video memory 8 GB cards lack. At 3x rather than the 6x measured on 7 Dec: players saw artifacts
 * at 6x with few real frames. 2x below 8 GB of video memory.
 */
export function larpFrameGeneration(card: Card | null): Record<string, string> {
  const vram = card?.vram_gb ?? null
  const two = (vram != null && vram < 7.5) || olderRtx(card)
  return { frame_generation: two ? "2x" : "3x", frame_generator: "mvfg" }
}

/** An RTX 20 or 30: no DLSS frame generation of its own, and MVFG above 2x lost the card there. */
function olderRtx(card: Card | null): boolean {
  return Boolean(card?.rtx && (card.series === 20 || card.series === 30))
}

/**
 * Whether F10's frame generation is one that lost the card on an RTX 20 or 30 (15 Dec 2026: an RTX
 * 3070 at MVFG 4x lost it 3 minutes into the game, the same as 12 earlier reports with frame
 * generation on such cards, an RTX 3070 at MVFG 3x 4 times in 4 minutes): more than 2x from MVFG,
 * or from the build's own generator (null), which is MVFG on a card without DLSS frame generation.
 */
export function mvfgRisky(card: Card | null, generator: string | null | undefined, generation: string | null | undefined): boolean {
  const times = Number.parseInt(generation ?? "", 10)
  return olderRtx(card) && Number.isFinite(times) && times > 2 && (!generator || generator === "mvfg")
}

export const LARP_SMALL: Record<string, string> = {
  ...LARP_6X,
  texture_detail: "2 levels down",
  directional_shadow_quality: "low",
  global_illumination_quality: "low",
  shadow_soft_shadows: "low",
  volumetrics_quality: "low",
  grass_lod: "0.25",
  object_detail_distance: "0.5",
}

export const LARP_8GB: Record<string, string> = {
  ...LARP_6X,
  texture_detail: "1 level down",
  directional_shadow_quality: "medium",
  global_illumination_quality: "medium",
  shadow_soft_shadows: "medium",
  volumetrics_quality: "medium",
  grass_lod: "0.5",
  object_detail_distance: "0.75",
}

export const LARP_BIG: Record<string, string> = { ...LARP_6X, texture_detail: "full" }

/**
 * The F10 settings recommended for an RTX card on a build on larp, or null (no RTX card found).
 *
 * Players' game logs of 11 Dec 2026 (about 30, sent by launcher 0.7.5) bear these out: nobody on
 * these sets crashed. The crashes and freezes came from settings players chose against them: DLSS
 * frame generation on 8 GB cards (an RTX 5060 Laptop stopped twice for streamed memory, then
 * played an hour on MVFG), DLSS native with ultra trees on an 8 GB RTX 3070 (16 fps, 10% under 5).
 * The frame rate follows the processor far more than the card (RTX 4090 with i9-13900KF: 45; RTX
 * 5070 Ti: 36 with i5-14600KF, 23 with a Xeon E5 v4; RTX 4060 with Ryzen 5 5600: 20).
 */
export function larpRecommended(system: SystemInfo | null): Record<string, string> | null {
  const card = cardOf(system)
  if (!card?.rtx) return null
  const set = larpSetFor(card, system)
  return { ...set, ...larpFrameGeneration(card) }
}

/** The F10 picture settings by the card's memory and the RAM (their frame generation replaced by the card's). */
function larpSetFor(card: Card, system: SystemInfo | null): Record<string, string> {
  const vram = card.vram_gb
  if (vram != null && vram < 7.5) return LARP_SMALL
  if (vram != null && vram >= 11.5) return LARP_BIG
  // Players' logs of 7-8 Dec 2026: 8 GB cards with 16 GB of RAM ran at about 14 fps and an 8 GB
  // card at 2 fps with its memory full: below 24 GB of RAM the lighter set.
  if (system?.ram_gb != null && system.ram_gb < 24) return LARP_SMALL
  return LARP_8GB
}

/** The Mode for a build on larp with the F10 recommendation: generation on, DLSS by the card's memory. */
export function withLarpRecommended(mode: LinkoMode, system: SystemInfo | null): LinkoMode {
  const vram = cardOf(system)?.vram_gb ?? null
  return { ...mode, dlss: vram != null && vram >= 11.5 ? "balanced" : "performance", framegen: "on" }
}

import { describe, expect, it } from "vitest"
import buildContract from "../../src-tauri/linkoarts/f10-build-0.48.36.json"
import { cardOf, DETAILS, LARP_8GB, LARP_BIG, LARP_SMALL, larpFrameGeneration, larpRecommended, framegenHere, mvfgRisky, notesFor, PRESETS, presetOf, recommendedFor, suggestedDetail, suggestedPreset, withPreset, withRecommended } from "./linko-presets"
import type { LinkoMode, SystemInfo } from "./types"

const pc = (name: string, vram_gb: number | null, ram_gb: number | null, vendor: SystemInfo["gpus"][number]["vendor"] = "NVIDIA", over: Partial<SystemInfo> = {}): SystemInfo => ({
  gpus: [{ name, vendor, vram_gb }],
  ram_gb,
  cpu: null,
  cpu_cores: null,
  ...over,
})

const base: LinkoMode = {
  dlss: "balanced",
  framegen: "off",
  less_shadows: false,
  detail: "game",
  fps_cap: 0,
  panel: true,
  mouse: false,
  start_key: true,
  skinning: false,
  rays: false,
  mouse_sens: 100,
  mouse_invert_y: false,
  mouse_floor: 25,
  memory: "normal",
}

describe("presets", () => {
  it("are told apart by their choices", () => {
    const ids = PRESETS.map((p) => presetOf({ ...base, ...p.choices }))
    expect(ids).toEqual(PRESETS.map((p) => p.id))
  })

  it("the launcher's default mode is the balanced set", () => {
    expect(presetOf(base)).toBe("balanced")
  })

  it("a mode changed by hand is the player's own", () => {
    expect(presetOf({ ...base, fps_cap: 30 })).toBeNull()
    expect(presetOf({ ...base, dlss: "quality", less_shadows: true })).toBeNull()
  })

  it("keep the panel, the controls and the passes", () => {
    const mine = { ...base, panel: false, mouse: true, start_key: false, rays: true }
    const light = withPreset(mine, "light")
    expect(light).toEqual({ ...mine, dlss: "performance", less_shadows: true })
  })
})

describe("the card", () => {
  it("reads an RTX card's series and class", () => {
    expect(cardOf(pc("NVIDIA GeForce RTX 4060 Laptop GPU", 8, 32))).toMatchObject({ rtx: true, series: 40, tier: 60 })
    expect(cardOf(pc("NVIDIA GeForce RTX 3080 Ti", 12, 32))).toMatchObject({ rtx: true, series: 30, tier: 80 })
    expect(cardOf(pc("NVIDIA GeForce GTX 1660 SUPER", 6, 16))).toMatchObject({ rtx: false, series: null })
  })

  it("frame generation from RTX 40 on", () => {
    expect(framegenHere(cardOf(pc("NVIDIA GeForce RTX 5060", 8, 32)))).toBe(true)
    expect(framegenHere(cardOf(pc("NVIDIA GeForce RTX 3070", 8, 32)))).toBe(false)
    expect(framegenHere(cardOf(pc("NVIDIA GeForce GTX 1080", 8, 32)))).toBe(false)
    expect(framegenHere(null)).toBeNull()
  })
})

describe("the game's graphics", () => {
  it("the game's own first, then from high to the lowest", () => {
    expect(DETAILS).toEqual(["game", "high", "medium", "low", "potato"])
  })

  it("a set keeps the game's graphics as the player chose them", () => {
    expect(withPreset({ ...base, detail: "low" }, "quality").detail).toBe("low")
    expect(presetOf({ ...base, detail: "low" })).toBe("balanced")
  })

  it("suits the PC", () => {
    expect(suggestedDetail(pc("NVIDIA GeForce RTX 4060", 7.99, 31.2))).toBe("medium")
    expect(suggestedDetail(pc("NVIDIA GeForce RTX 2060", 6, 32))).toBe("low")
    expect(suggestedDetail(pc("NVIDIA GeForce RTX 4060", 8, 15.9))).toBe("low")
    expect(suggestedDetail(pc("NVIDIA GeForce GTX 1660 SUPER", 6, 16))).toBe("low")
    expect(suggestedDetail(pc("NVIDIA GeForce RTX 4070 SUPER", 12, 32))).toBe("high")
    expect(suggestedDetail(pc("NVIDIA GeForce RTX 3060", 12, 32))).toBe("medium")
    expect(suggestedDetail(null)).toBeNull()
  })
})

describe("the recommendation", () => {
  it("an AMD card with 8 GB: without DLSS, low graphics", () => {
    const amd = pc("AMD Radeon RX 6600 XT", 8, 16, "AMD")
    expect(cardOf(amd)?.vendor).toBe("AMD")
    expect(recommendedFor(amd)).toEqual({ preset: "nodlss", detail: "low" })
  })

  it("the author's RTX 4060: balanced, medium graphics", () => {
    expect(recommendedFor(pc("NVIDIA GeForce RTX 4060", 7.99, 31.2))).toEqual({ preset: "balanced", detail: "medium" })
  })

  it("puts in the set and the graphics, keeping the rest", () => {
    const mine = { ...base, panel: false }
    expect(withRecommended(mine, { preset: "light", detail: "low" })).toEqual({ ...mine, dlss: "performance", less_shadows: true, detail: "low" })
  })

  it("nothing known: no recommendation", () => {
    expect(recommendedFor(null)).toBeNull()
  })
})

describe("the suggested set", () => {
  it("the author's PC: balanced", () => {
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 4060", 7.99, 31.2))).toBe("balanced")
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 3060", 12, 32))).toBe("balanced")
  })

  it("little video memory or RAM: light", () => {
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 2060", 6, 32))).toBe("light")
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 4060", 8, 15.9))).toBe("light")
  })

  it("12 GB and a 70 class or higher: quality", () => {
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 4070 SUPER", 12, 32))).toBe("quality")
    expect(suggestedPreset(pc("NVIDIA GeForce RTX 3090", 24, 64))).toBe("quality")
  })

  it("no RTX, or not NVIDIA: without DLSS", () => {
    expect(suggestedPreset(pc("NVIDIA GeForce GTX 1660", 6, 16))).toBe("nodlss")
    expect(suggestedPreset(pc("AMD Radeon RX 7600", 8, 32, "AMD"))).toBe("nodlss")
  })

  it("nothing known: none", () => {
    expect(suggestedPreset(null)).toBeNull()
  })
})

describe("the notes", () => {
  it("the author's PC: none", () => {
    expect(notesFor(pc("NVIDIA GeForce RTX 4060", 8, 32, "NVIDIA", { commit_limit_gb: 60 }))).toEqual([])
  })

  it("an RTX 30 card with 16 GB", () => {
    expect(notesFor(pc("NVIDIA GeForce RTX 3060", 12, 16))).toEqual(["noFramegen", "lowRam"])
  })

  it("a GTX with 6 GB, an AMD card", () => {
    expect(notesFor(pc("NVIDIA GeForce GTX 1660", 6, 32))).toEqual(["noRtx", "lowVram"])
    expect(notesFor(pc("AMD Radeon RX 6600", 8, 32, "AMD"))).toEqual(["amd"])
    expect(notesFor(pc("Intel Arc A770", 16, 32, "Intel"))).toEqual(["noNvidia"])
  })

  it("24 GB with a small page file", () => {
    expect(notesFor(pc("NVIDIA GeForce RTX 4060", 8, 24, "NVIDIA", { commit_limit_gb: 26 }))).toEqual(["smallPageFile"])
  })
})

describe("larp recommendation from players' logs", () => {
  it("is MVFG for every RTX card, 3x, and 2x below 8 GB and on an RTX 20 or 30", () => {
    for (const card of [pc("NVIDIA GeForce RTX 4070", 12, 32), pc("NVIDIA GeForce RTX 5060", 8, 32)]) {
      expect(larpRecommended(card)).toMatchObject({ frame_generator: "mvfg", frame_generation: "3x" })
    }
    for (const card of [pc("NVIDIA GeForce RTX 3050", 6, 16), pc("NVIDIA GeForce RTX 3070", 8, 32), pc("NVIDIA GeForce RTX 2080 Ti", 11, 32), pc("NVIDIA GeForce RTX 3090", 24, 64)]) {
      expect(larpRecommended(card)).toMatchObject({ frame_generator: "mvfg", frame_generation: "2x" })
    }
  })

  it("warns of MVFG above 2x on an RTX 20 or 30 only", () => {
    const rtx3070 = cardOf(pc("NVIDIA GeForce RTX 3070 Laptop GPU", 8, 32))
    expect(mvfgRisky(rtx3070, "mvfg", "4x")).toBe(true)
    expect(mvfgRisky(rtx3070, null, "3x")).toBe(true)
    expect(mvfgRisky(rtx3070, "mvfg", "2x")).toBe(false)
    expect(mvfgRisky(rtx3070, "dlss", "4x")).toBe(false)
    expect(mvfgRisky(rtx3070, "mvfg", "off")).toBe(false)
    expect(mvfgRisky(cardOf(pc("NVIDIA GeForce RTX 2060", 6, 16)), "mvfg", "6x")).toBe(true)
    expect(mvfgRisky(cardOf(pc("NVIDIA GeForce RTX 4060", 8, 32)), "mvfg", "6x")).toBe(false)
    expect(mvfgRisky(cardOf(pc("AMD Radeon RX 7800 XT", 16, 32, "AMD")), "mvfg", "6x")).toBe(false)
  })

  it("takes the set by the card's memory, and the lighter one for 8 GB with under 24 GB of RAM", () => {
    expect(larpRecommended(pc("NVIDIA GeForce RTX 4070", 12, 32))?.texture_detail).toBe(LARP_BIG.texture_detail)
    expect(larpRecommended(pc("NVIDIA GeForce RTX 4060", 8, 32))?.texture_detail).toBe(LARP_8GB.texture_detail)
    expect(larpRecommended(pc("NVIDIA GeForce RTX 3070", 8, 16))?.texture_detail).toBe(LARP_SMALL.texture_detail)
  })

  it("has nothing for a card without RTX", () => {
    expect(larpRecommended(pc("AMD Radeon RX 6700 XT", 12, 32, "AMD"))).toBeNull()
  })
})

// What the build reads from settings.ini, dumped from it (src-tauri/linkoarts/f10-build-<build>.json,
// scripts/build-link.mjs): every value the recommendation writes is one of the option's own.

describe("the recommendation against the build", () => {
  const options = new Map(buildContract.settings.map((o) => [o.key, o.choices.map(([text]) => String(text))]))
  const renamed = new Map(buildContract.renamed.map(([from, to]) => [from, to]))
  it("writes only keys and values the build takes", () => {
    const sets = [LARP_SMALL, LARP_8GB, LARP_BIG, larpFrameGeneration(null), larpFrameGeneration(cardOf(pc("NVIDIA GeForce RTX 4060", 6, 32)))]
    for (const set of sets) {
      for (const [key, value] of Object.entries(set)) {
        const choices = options.get(renamed.get(key) ?? key)
        expect(choices, key).toBeDefined()
        expect(choices, `${key} = ${value}`).toContain(value)
      }
    }
    expect(options.get("language")).toContain("ru")
  })
})

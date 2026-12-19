import { expect, it } from "vitest"
import { fileName, importedSet, keepImported, leftOut, readImported, type F10Plan } from "./f10-file"
import type { LinkoMode } from "./types"

const mode = { dlss: "balanced", framegen: "off", less_shadows: false, detail: "game", fps_cap: 0 } as LinkoMode

it("marks the set as the player's own after an import, until a choice changes", () => {
  const kept = readImported(keepImported("C:\\Users\\me\\Desktop\\F10 пресет RTX 4060 - баланс.ini", mode))
  expect(kept?.file).toBe("F10 пресет RTX 4060 - баланс.ini")
  expect(importedSet(kept, mode)).toBe("F10 пресет RTX 4060 - баланс.ini")
  expect(importedSet(kept, { ...mode, dlss: "quality" })).toBeNull()
  expect(importedSet(null, mode)).toBeNull()
  expect(readImported("junk")).toBeNull()
  expect(readImported(null)).toBeNull()
  expect(fileName("/home/me/a.ini")).toBe("a.ini")
})

it("counts what an import leaves out", () => {
  const plan: F10Plan = {
    changes: [],
    same: 0,
    skipped: [["settings.pipeline_cache_dir", "machine"], ["settings.texture_detail", "path"], ["settings.frame_rate", "value"], ["menu.style", "f10_only"]],
    ignored: ["other.no_such_section"],
    kept: ["settings.no_such_option", "menu.newer_switch"],
    fixed: [],
    later: [],
    table: [],
    yours: [],
    playing: false,
    untested_now: [],
    frames: [null, null],
  }
  expect(leftOut(plan)).toEqual({ machine: 2, invalid: 1, f10Only: 1, unknown: 1, kept: 2 })
})

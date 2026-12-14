import { expect, it } from "vitest"
import { flakeCount, inSeason, planWinter, seasonOf, weakPc, winterMoves, type WinterRecord } from "./winter"

const day = (y: number, m: number, d: number) => new Date(y, m - 1, d, 12)

it("the season runs from 1 December to 14 January and is named by its January", () => {
  expect(inSeason(day(2026, 11, 30))).toBe(false)
  expect(inSeason(day(2026, 12, 1))).toBe(true)
  expect(inSeason(day(2027, 1, 14))).toBe(true)
  expect(inSeason(day(2027, 1, 15))).toBe(false)
  expect(seasonOf(day(2026, 12, 14))).toBe(2027)
  expect(seasonOf(day(2027, 1, 10))).toBe(2027)
})

it("puts winter on once a season and remembers the look before", () => {
  const first = planWinter("calm", null, day(2026, 12, 14))
  expect(first).toEqual({ kind: "apply", record: { season: 2027, previous: "calm", state: "applied" } })
  // The next start of the same season, whatever the player did: nothing again.
  for (const state of ["applied", "player", "kept"] as const) {
    expect(planWinter("dark", { season: 2027, previous: "calm", state }, day(2027, 1, 3)).kind).toBe("none")
  }
  // Winter chosen already: only noted, nothing to bring back later.
  expect(planWinter("winter", null, day(2026, 12, 20))).toEqual({ kind: "note", record: { season: 2027, previous: "winter", state: "kept" } })
  // A new season after an old record: offered again.
  expect(planWinter("dark", { season: 2026, previous: "dark", state: "done" }, day(2026, 12, 1)).kind).toBe("apply")
})

it("brings the look before back after the season, unless the player chose one", () => {
  const applied: WinterRecord = { season: 2027, previous: "light", state: "applied" }
  expect(planWinter("winter", applied, day(2027, 1, 15))).toEqual({ kind: "restore", record: { ...applied, state: "done" } })
  expect(planWinter("winter", applied, day(2027, 1, 14)).kind).toBe("none")
  // The player went back, or picked winter themselves, or another look: left as it is.
  expect(planWinter("winter", { ...applied, state: "player" }, day(2027, 1, 20)).kind).toBe("none")
  expect(planWinter("winter", { ...applied, state: "kept" }, day(2027, 2, 1)).kind).toBe("none")
  expect(planWinter("calm", applied, day(2027, 1, 20)).kind).toBe("none")
  expect(planWinter("winter", { ...applied, state: "done" }, day(2027, 3, 1)).kind).toBe("none")
})

it("draws as many flakes as MurCHAT: 85 at most, 36 on a weak PC", () => {
  expect(flakeCount(1280, 800, false)).toBe(60)
  expect(flakeCount(2560, 1440, false)).toBe(85)
  expect(flakeCount(1280, 800, true)).toBe(32)
  expect(flakeCount(2560, 1440, true)).toBe(36)
  expect(flakeCount(0, 0, false)).toBe(0)
  expect(weakPc({ hardwareConcurrency: 4 })).toBe(true)
  expect(weakPc({ hardwareConcurrency: 12, deviceMemory: 4 })).toBe(true)
  expect(weakPc({ hardwareConcurrency: 12, deviceMemory: 16 })).toBe(false)
})

it("never moves while the game runs, even with the window in view and in focus", () => {
  const calm = { playing: false, reducedMotion: false, motion: true, visible: true, focused: true }
  expect(winterMoves(calm)).toBe(true)
  expect(winterMoves({ ...calm, playing: true })).toBe(false)
  expect(winterMoves({ ...calm, reducedMotion: true })).toBe(false)
  expect(winterMoves({ ...calm, motion: false })).toBe(false)
  expect(winterMoves({ ...calm, visible: false })).toBe(false)
  expect(winterMoves({ ...calm, focused: false })).toBe(false)
})

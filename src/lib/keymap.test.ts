import { describe, expect, it } from "vitest"
import en from "@/i18n/messages/en/keys"
import { clashes, clashesOf, GAME_IDS, labelOf, OTHER_IDS, withEdit } from "./keymap"
import type { KeyBinding, KeyEdit } from "./types"

const ALL: KeyBinding["modes"] = ["solo", "online", "rp"]
const b = (id: string, keys: number[], over: Partial<KeyBinding> = {}): KeyBinding => ({
  id,
  source: id.startsWith("game.") ? "game" : id.split(".")[0],
  keys,
  modes: ALL,
  when: "any",
  on: true,
  change: false,
  ...over,
})

const E = 0x45

describe("held changes", () => {
  it("keep one change a control, merge the nitro's, and a picked layout drops the game's keys before it", () => {
    let e: KeyEdit[] = []
    e = withEdit(e, { kind: "game", control: "jump", key: 0x42 })
    e = withEdit(e, { kind: "mod", id: "kerosene.ghost", key: 0x22 })
    e = withEdit(e, { kind: "game", control: "jump", key: 0x43 })
    expect(e.filter((x) => x.kind === "game")).toEqual([{ kind: "game", control: "jump", key: 0x43 }])
    e = withEdit(e, { kind: "nitro", on: false })
    e = withEdit(e, { kind: "nitro", key: 0x5a })
    expect(e.filter((x) => x.kind === "nitro")).toEqual([{ kind: "nitro", on: false, key: 0x5a }])
    e = withEdit(e, { kind: "profile", profile: "classic" })
    expect(e.some((x) => x.kind === "game")).toBe(false)
    expect(e.some((x) => x.kind === "mod")).toBe(true)
    e = withEdit(e, { kind: "game", control: "sprint", key: 0x20 })
    expect(e.map((x) => x.kind)).toEqual(["mod", "nitro", "profile", "game"])
  })
})

describe("clashes", () => {
  it("the RP's hold E clashes with Classic PC's E that gets in a car, on the RP only", () => {
    const list = [b("game.enter_vehicle", [0x46, E]), b("rp.place", [E], { modes: ["rp"], when: "foot" })]
    const found = clashes(list)
    expect(found).toHaveLength(1)
    expect(found[0].key).toBe(E)
    expect(found[0].modes).toEqual(["rp"])
    expect(clashesOf("rp.place", found).map((x) => x.id)).toEqual(["game.enter_vehicle"])
  })

  it("the hit on foot and the hit out of the vehicle share B without a clash (build 0.48.36)", () => {
    const found = clashes([b("game.jump", [0x42]), b("game.vehicle_melee", [0x42], { when: "car" }), b("game.headlights", [0x48], { when: "car" })])
    expect(found).toEqual([])
    // Another control put on B at the wheel is a clash still.
    expect(clashes([b("game.vehicle_melee", [0x42], { when: "car" }), b("game.headlights", [0x42], { when: "car" })]).length).toBe(1)
  })

  it("VISE's horn boost on E clashes at the wheel in single player; the nitro on Left Shift with crouch does not", () => {
    const LSHIFT = 0xa0
    const list = [
      b("game.enter_vehicle", [0x46, E]),
      b("game.crouch", [LSHIFT]),
      b("vise.horn_boost", [E], { modes: ["solo"], when: "car" }),
      b("nitro", [LSHIFT], { when: "car", source: "nitro" }),
    ]
    const found = clashes(list)
    expect(found.map((c) => [c.a.id, c.b.id])).toEqual([["game.enter_vehicle", "vise.horn_boost"]])
  })

  it("a car's control takes its key over from an on-foot one: no clash between the game's own", () => {
    const list = [
      b("game.sprint", [0x20]),
      b("game.handbrake", [0x20], { when: "car" }),
      b("game.flight_fire", [0x20], { when: "air" }),
    ]
    expect(clashes(list)).toEqual([])
    // Two of the game's controls on one key at the same time do clash.
    expect(clashes([b("game.jump", [0x42]), b("game.reload", [0x42])])).toHaveLength(1)
  })

  it("only what is on, in a mode both act in, and at the same time", () => {
    expect(clashes([b("game.dpad_up", [0x54]), b("build.chat", [0x54], { modes: ["online", "rp"], on: false })])).toEqual([])
    expect(clashes([b("mod.kerosene.menu", [0x74], { modes: ["solo"] }), b("mod.multi.hud", [0x74], { modes: ["online", "rp"] })])).toEqual([])
    expect(clashes([b("rp.place", [E], { modes: ["rp"], when: "foot" }), b("nitro", [E], { modes: ["rp"], when: "car" })])).toEqual([])
  })
})

describe("labels", () => {
  it("every binding the launcher lists has a message", () => {
    for (const id of GAME_IDS) expect(en.labels.game[id], id).toBeTruthy()
    for (const id of OTHER_IDS) expect(en.labels.other[id], id).toBeTruthy()
    expect(labelOf("mod.kerosene.first_person")).toEqual({ other: "kerosene_first_person" })
    expect(labelOf("script.vehicle_sandbox.boost")).toEqual({ other: "script_vehicle_sandbox_boost" })
    expect(labelOf("game.enter_vehicle")).toEqual({ game: "enter_vehicle" })
    expect(labelOf("game.nothing")).toBeNull()
  })
})

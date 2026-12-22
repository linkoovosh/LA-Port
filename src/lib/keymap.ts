// The Keys page («Раскладка»): what each binding is called and which of them clash. The launcher
// reads and writes the keys (src-tauri/src/launcher/keymap.rs); a clash is found here.
import type { KeyBinding, KeyEdit, KeyMode, KeyWhen } from "./types"

/** The game's controls (controls.ini), as the launcher lists them. */
export const GAME_IDS = [
  "move_up", "move_down", "move_left", "move_right", "sprint", "jump", "reload", "enter_vehicle", "interact",
  "weapon_wheel", "cover", "crouch", "look_behind", "focus", "menu", "view", "dpad_up", "dpad_down", "dpad_left",
  "dpad_right", "shoot_key", "aim_key", "handbrake", "right_stick_mouse", "right_stick_up", "right_stick_down",
  "right_stick_left", "right_stick_right", "walk", "horn", "radio_wheel", "headlights", "vehicle_melee", "nitrous",
  "left_stick_drag",
  "right_stick_drag", "flight_throttle_up", "flight_throttle_down", "flight_yaw_left", "flight_yaw_right",
  "flight_pitch_down", "flight_pitch_up", "flight_roll_left", "flight_roll_right", "flight_fire", "flight_gear",
] as const
export type GameId = (typeof GAME_IDS)[number]

/** Every other binding, by its message's key (see [`otherKey`]). */
export const OTHER_IDS = [
  "kerosene_menu", "kerosene_ghost", "kerosene_noclip", "kerosene_first_person", "kerosene_clean",
  "multi_hud", "multi_players", "multi_aid",
  "build_f5", "build_f6", "build_f7", "build_f8", "build_f9", "build_f10", "build_home", "build_chat",
  "rp_place", "vise_menu", "vise_horn_boost", "modmee_editor", "nitro",
  "script_vehicle_sandbox_boost", "script_vehicle_sandbox_repair", "script_vehicle_sandbox_flip",
  "script_vehicle_sandbox_units", "script_vise_trainer_god", "script_vise_trainer_wanted",
  "script_vise_trainer_repair", "script_vise_trainer_clock", "script_vise_trainer_up",
  "script_vise_trainer_waypoint", "script_vise_trainer_ammo", "script_vise_trainer_boost",
  "script_vise_trainer_slowmo",
] as const
export type OtherId = (typeof OTHER_IDS)[number]

/** The groups of the game's controls, in the page's order. */
export const GAME_GROUPS = ["move", "act", "fight", "car", "menus", "camera", "air"] as const
export type GameGroup = (typeof GAME_GROUPS)[number]

/** A binding's label: `{ game }` for a control of the game, `{ other }` for the rest. */
export function labelOf(id: string): { game: GameId } | { other: OtherId } | null {
  if (id.startsWith("game.")) {
    const g = id.slice(5)
    return (GAME_IDS as readonly string[]).includes(g) ? { game: g as GameId } : null
  }
  const o = otherKey(id)
  return (OTHER_IDS as readonly string[]).includes(o) ? { other: o as OtherId } : null
}

/** `mod.kerosene.menu` → `kerosene_menu`, `build.f5` → `build_f5`. */
export function otherKey(id: string): string {
  return id.replace(/^mod\./, "").replace(/\./g, "_")
}

/**
 * Pairs that share a key on purpose: the nitro on Left Shift with Classic PC's crouch (Shift, the
 * left stick's click), which has nothing to do at the wheel.
 */
const TOGETHER: readonly (readonly [string, string])[] = [
  ["nitro", "game.crouch"],
  // One button of the pad (X): the hit on foot and the hit out of the vehicle, each in its place.
  ["game.jump", "game.vehicle_melee"],
]

function together(a: string, b: string): boolean {
  return TOGETHER.some(([x, y]) => (x === a && y === b) || (x === b && y === a))
}

/**
 * Whether two bindings act at the same time. A control of the game for the car or the pilot's seat
 * takes its key over from the on-foot one there (larp's own rule), so two of the game's controls
 * clash only when they act in the same place; anything else clashes wherever both may act.
 */
function sameTime(a: KeyWhen, b: KeyWhen, bothGame: boolean): boolean {
  if (bothGame) return a === b
  return a === b || a === "any" || b === "any"
}

export interface Clash {
  key: number
  a: KeyBinding
  b: KeyBinding
  /** Where both act: single player, online, RP. */
  modes: KeyMode[]
}

/** Every pair of bindings that is on, shares a key and acts at the same time in the same mode. */
export function clashes(list: readonly KeyBinding[]): Clash[] {
  const out: Clash[] = []
  const on = list.filter((b) => b.on)
  for (let i = 0; i < on.length; i++) {
    for (let j = i + 1; j < on.length; j++) {
      const a = on[i]
      const b = on[j]
      if (together(a.id, b.id)) continue
      if (!sameTime(a.when, b.when, a.source === "game" && b.source === "game")) continue
      const modes = a.modes.filter((m) => b.modes.includes(m))
      if (modes.length === 0) continue
      for (const key of a.keys) {
        if (b.keys.includes(key)) out.push({ key, a, b, modes })
      }
    }
  }
  return out
}

/**
 * The page's held changes with `edit` made: one change a control (the last one counts), the
 * nitro's switch and key in one change, and a layout picked whole takes the game's keys changed
 * before it with it.
 */
export function withEdit(edits: readonly KeyEdit[], edit: KeyEdit): KeyEdit[] {
  switch (edit.kind) {
    case "game":
      return [...edits.filter((e) => !(e.kind === "game" && e.control === edit.control)), edit]
    case "mod":
      return [...edits.filter((e) => !(e.kind === "mod" && e.id === edit.id)), edit]
    case "nitro": {
      const was = edits.find((e) => e.kind === "nitro")
      const merged: KeyEdit = { ...(was?.kind === "nitro" ? was : {}), ...edit }
      return [...edits.filter((e) => e.kind !== "nitro"), merged]
    }
    case "profile":
      return [...edits.filter((e) => e.kind !== "game" && e.kind !== "profile"), edit]
  }
}

/** The bindings a binding clashes with. */
export function clashesOf(id: string, all: readonly Clash[]): KeyBinding[] {
  return all.flatMap((c) => (c.a.id === id ? [c.b] : c.b.id === id ? [c.a] : []))
}

// F10's settings to and from a file on the Mode tab of a build on larp (launcher/linko_share.rs).
import type { LinkoMode } from "./types"

/** What an import would change, or changed (`linko_settings_import`). */
export interface F10Plan {
  /** `place`: the file, settings.ini, F10's menu file or its controls file. */
  changes: { key: string; place: "settings" | "menu" | "controls"; from: string | null; to: string | null }[]
  same: number
  /** Keys left out and why: machine (folders, budgets, DLLs, devices), path, value (not one it takes), f10_only ([menu], [controls]). */
  skipped: [string, "machine" | "path" | "value" | "f10_only"][]
  /** Keys of sections F10's files do not have: nowhere to keep them. */
  ignored: string[]
  /** Keys this build does not have (a newer build's): kept in F10's files as written. */
  kept: string[]
  /** Options the file leaves at `default` that the launcher's own set (the Mode tab) fills at the next Play. */
  table: string[]
  yours: string[]
  /** A whole profile (a ZIP, launcher/linko_profile.rs): the parts it has, the ones taken, whether it has the game's own settings file, and the checkpoint its save became. */
  profile?: { has: ProfileParts; take: ProfileParts; title: boolean; checkpoint: string | null }
  /** Changes a game that runs takes only at its next start (it takes the rest at once). */
  later: string[]
  /** The game runs now. */
  playing: boolean
  /** Untested options the game would take at once while it plays (one of them ended it: 0x7b5799). */
  untested_now: string[]
  /** The frame generation the file leaves F10 with: generator, generation (null: the build's own). */
  frames: [string | null, string | null]
  /** What something else fixes at the start (the player's own lines, the launcher's MFG Unlocker, the way to play): written, but it waits. */
  fixed: string[]
}

/** The parts of a profile: F10's settings (and the game's own), the key layout, the save. */
export interface ProfileParts {
  settings: boolean
  keys: boolean
  saves: boolean
}

/** Where the last import is kept: its file's name and the Mode tab's choices at that moment. */
export const IMPORTED_KEY = "linko.f10.imported"

export interface Imported {
  file: string
  mode: string
}

/** A file's name from its path (either slash). */
export function fileName(path: string): string {
  return path.split(/[\\/]/).pop() || path
}

/** The kept import, if it can be read. */
export function readImported(text: string | null): Imported | null {
  try {
    const r = JSON.parse(text ?? "null") as Imported | null
    return r && typeof r.file === "string" && typeof r.mode === "string" ? r : null
  } catch {
    return null
  }
}

/** What to keep after an import with the Mode tab at `mode`. */
export function keepImported(path: string, mode: LinkoMode): string {
  return JSON.stringify({ file: fileName(path), mode: JSON.stringify(mode) } satisfies Imported)
}

/**
 * The file a set of the player's own came from: the settings were imported and the Mode tab's
 * choices not changed since. A set picked after it (or a choice changed) is no import any more.
 */
export function importedSet(kept: Imported | null, mode: LinkoMode): string | null {
  return kept && kept.mode === JSON.stringify(mode) ? kept.file : null
}

/** The counts the window says of what an import leaves out. */
export function leftOut(plan: F10Plan) {
  const count = (why: F10Plan["skipped"][number][1]) => plan.skipped.filter(([, w]) => w === why).length
  return { machine: count("machine") + count("path"), invalid: count("value"), f10Only: count("f10_only"), unknown: plan.ignored.length, kept: plan.kept?.length ?? 0 }
}

import { useSyncExternalStore } from "react"

/**
 * The winter look (the owner's word of 14 Dec 2026, after MurCHAT's "New Year"): snow, a garland and
 * a tree (src/components/shell/winter.tsx) over the edition's own colours (`data-theme="winter"` in
 * src/styles.css adds only a warm glow where the tree stands).
 * It turns itself on from 1 December to 14 January, once a season, with an offer to keep it or go
 * back; after 14 January the look chosen before comes back, unless the player chose another since.
 * Kept in this PC's local storage, as the look itself is.
 */

/** 1 December to 14 January, by this PC's clock. */
export const inSeason = (d: Date) => d.getMonth() === 11 || (d.getMonth() === 0 && d.getDate() <= 14)

/** The year whose January the season ends in: December 2026 is the season 2027. */
export const seasonOf = (d: Date) => (d.getMonth() === 11 ? d.getFullYear() + 1 : d.getFullYear())

export interface WinterRecord {
  season: number
  /** The look before winter. */
  previous: string
  /** applied: the launcher turned winter on (and turns it off after the season); kept: winter was on already;
   *  player: the player chose a look of their own since; done: the look before came back. */
  state: "applied" | "kept" | "player" | "done"
}

export type WinterStep =
  | { kind: "apply"; record: WinterRecord }
  | { kind: "restore"; record: WinterRecord }
  | { kind: "note"; record: WinterRecord }
  | { kind: "none" }

/** What a start does: put winter on (once a season), bring the look before back after it, note that winter was on already, or nothing. */
export function planWinter(theme: string, record: WinterRecord | null, now: Date): WinterStep {
  if (inSeason(now)) {
    const season = seasonOf(now)
    if (record?.season === season) return { kind: "none" }
    if (theme === "winter") return { kind: "note", record: { season, previous: theme, state: "kept" } }
    return { kind: "apply", record: { season, previous: theme, state: "applied" } }
  }
  if (record?.state === "applied" && theme === "winter") return { kind: "restore", record: { ...record, state: "done" } }
  return { kind: "none" }
}

const RECORD_KEY = "linkoarts-launcher.winter"
const MOTION_KEY = "linkoarts-launcher.winter-motion"

export function readWinter(): WinterRecord | null {
  try {
    const r = JSON.parse(localStorage.getItem(RECORD_KEY) ?? "null") as WinterRecord | null
    return r && typeof r.season === "number" && typeof r.previous === "string" ? r : null
  } catch {
    return null
  }
}

export function writeWinter(record: WinterRecord) {
  try {
    localStorage.setItem(RECORD_KEY, JSON.stringify(record))
  } catch {
    // No storage: the offer comes again at the next start, nothing worse.
  }
}

/** The player chose another look: after the season nothing is brought back. */
export function playerChoseLook(theme: string) {
  const record = readWinter()
  if (record?.state === "applied" && theme !== "winter") writeWinter({ ...record, state: "player" })
}

/** How many flakes for a window of `width` x `height` CSS pixels (as MurCHAT: 85 at most, 36 on a weak PC). */
export function flakeCount(width: number, height: number, low: boolean) {
  return Math.max(0, Math.min(low ? 36 : 85, Math.round((width * height) / (low ? 32000 : 17000))))
}

/** A PC with few cores or little memory draws fewer flakes. */
export function weakPc(nav: { hardwareConcurrency?: number; deviceMemory?: number } = typeof navigator === "undefined" ? {} : navigator) {
  return (nav.hardwareConcurrency ?? 8) <= 4 || (nav.deviceMemory ?? 8) <= 4
}

/**
 * Whether snow falls and lights blink now. Never while the game (or its shader preparation) runs, even with the
 * launcher's window in view: the launcher takes no frames from the game. Nor for reduced motion, nor with the
 * player's switch off, nor while the window is hidden or not in focus.
 */
export function winterMoves(s: { playing: boolean; reducedMotion: boolean; motion: boolean; visible: boolean; focused: boolean }) {
  return !s.playing && !s.reducedMotion && s.motion && s.visible && s.focused
}

const listeners = new Set<() => void>()
const readMotion = () => {
  try {
    return localStorage.getItem(MOTION_KEY) !== "0"
  } catch {
    return true
  }
}
let motion = readMotion()

/** The player's switch for snow and blinking (on unless turned off). */
export function setWinterMotion(on: boolean) {
  motion = on
  try {
    localStorage.setItem(MOTION_KEY, on ? "1" : "0")
  } catch {
    // Kept for this run only.
  }
  listeners.forEach((listener) => listener())
}

export function useWinterMotion(): boolean {
  return useSyncExternalStore(
    (listener) => {
      listeners.add(listener)
      return () => listeners.delete(listener)
    },
    () => motion,
    () => true,
  )
}

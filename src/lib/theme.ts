import { useSyncExternalStore } from "react"
import { t } from "@/i18n"

/**
 * The launcher's look. The choice is kept in the browser's local storage, so it needs no settings
 * change in the backend. Every colour lives in src/styles.css under a `data-theme` attribute.
 */
export const THEMES = [{ id: "dark" }, { id: "light" }, { id: "calm" }, { id: "winter" }] as const

export type Theme = (typeof THEMES)[number]["id"] | "paws"

/** A look's name in the current language ("Dark"). */
export const themeLabel = (theme: Theme) => t(`format.theme.${theme}`)

const THEME_KEY = "linkoarts-launcher.theme"
const EDITION_KEY = "linkoarts-launcher.edition"

/**
 * The edition's look (src/styles.css `data-edition`): "sp" is the single-player launcher's violet,
 * anything else the RP/MP launcher's orange on black. The program says which it is before the
 * page's own code runs (main.rs sets `__LINKO_EDITION__`); the browser mock says it with the first
 * snapshot, and the last one known is kept so a reload does not start in the other look.
 */
export type Edition = "sp" | "mp"

const readEdition = (): Edition => {
  const told = (window as { __LINKO_EDITION__?: string }).__LINKO_EDITION__ ?? localStorage.getItem(EDITION_KEY)
  return told === "sp" ? "sp" : "mp"
}

let edition: Edition = readEdition()
const editionListeners = new Set<() => void>()
document.documentElement.dataset.edition = edition

export function setEdition(next: Edition) {
  localStorage.setItem(EDITION_KEY, next)
  if (next === edition) return
  edition = next
  document.documentElement.dataset.edition = next
  editionListeners.forEach((listener) => listener())
}

/** The edition whose look is on, updated when the snapshot names another. */
export function useEdition(): Edition {
  return useSyncExternalStore(
    (listener) => {
      editionListeners.add(listener)
      return () => editionListeners.delete(listener)
    },
    () => edition,
    () => "mp",
  )
}
const PAWS_KEY = "linkoarts-launcher.paws"

const readTheme = (): Theme => {
  const saved = localStorage.getItem(THEME_KEY)
  if (saved === "paws" && localStorage.getItem(PAWS_KEY) === "1") return "paws"
  return THEMES.some((theme) => theme.id === saved) ? (saved as Theme) : "dark"
}

let current: Theme = readTheme()
const listeners = new Set<() => void>()

function apply() {
  document.documentElement.dataset.theme = current
  listeners.forEach((listener) => listener())
}

apply()

export function setTheme(theme: Theme) {
  current = theme
  localStorage.setItem(THEME_KEY, theme)
  apply()
}

/** The hidden theme. Seven clicks on the logo unlock it; it then appears in Settings → Appearance. */
export function unlockPaws() {
  localStorage.setItem(PAWS_KEY, "1")
  setTheme("paws")
}

export function pawsUnlocked() {
  return localStorage.getItem(PAWS_KEY) === "1"
}

function subscribe(listener: () => void) {
  listeners.add(listener)
  return () => listeners.delete(listener)
}

/** The current theme, updated when it changes. */
export function useTheme(): Theme {
  return useSyncExternalStore(subscribe, () => current, () => "dark")
}

/**
 * In the browser preview only (never in the window): opens a dialog or a tab named in the address, so
 * a screen can be shown without clicking to it. `?open=input|pad_check|notice|cold_start`, `?tab=graphics|launch|…`,
 * `?fakepad=1` (a DualSense that presses nothing, for the gamepad's check). The mock reads the rest
 * (`?crash=…`, `?built=…`).
 */
import { useStore } from "@/lib/store"
import type { ProjectTab } from "@/lib/store"

const REPO = "linkoovosh/LinkoArts-build"

/** A connected pad that answers nothing: what the check shows before a button is pressed. */
function fakePad() {
  const pad = {
    id: "DualSense Wireless Controller (STANDARD GAMEPAD Vendor: 054c Product: 0ce6)",
    index: 0,
    connected: true,
    mapping: "standard",
    timestamp: 0,
    axes: [0, 0, 0, 0],
    buttons: Array.from({ length: 17 }, () => ({ pressed: false, touched: false, value: 0 })),
  }
  Object.defineProperty(navigator, "getGamepads", { configurable: true, value: () => [pad, null, null, null] })
}

export function openFromAddress() {
  const params = new URLSearchParams(location.search)
  if (params.has("fakepad")) fakePad()
  let done = false
  const apply = () => {
    const s = useStore.getState()
    if (done) return true
    if (!s.snap) return false
    // Opening a dialog notifies the subscription below again: it must find this done.
    done = true
    const view = params.get("view")
    if (view === "mods" || view === "settings" || view === "library") s.setView(view)
    const tab = params.get("tab")
    if (tab) s.setTab(tab as ProjectTab)
    const open = params.get("open")
    if (open === "input") s.open({ kind: "input", repo: REPO })
    else if (open === "pad_check") s.open({ kind: "pad_check" })
    else if (open === "notice") s.open({ kind: "notice" })
    else if (open === "tutorial") s.open({ kind: "tutorial" })
    else if (open === "servers") s.open({ kind: "servers", repo: REPO })
    else if (open === "cold_start") s.open({ kind: "cold_start", repo: REPO })
    return true
  }
  if (apply()) return
  const stop = useStore.subscribe(() => {
    if (apply()) stop()
  })
}

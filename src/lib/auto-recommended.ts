import { toast } from "sonner"
import { getLocale, t } from "@/i18n"
import { act } from "@/lib/api"
import { withSpec } from "@/lib/compat"
import { heapAsk, heapFallback, heapFor, heapKept, heapNos, heapNosAfter, HEAP_KEPT, HEAP_NOS } from "@/lib/nv-heap"
import { cardOf, larpRecommended, recommendedFor, withLarpRecommended, withRecommended } from "@/lib/linko-presets"
import { allProjects, useStore } from "@/lib/store"
import type { LinkoMenuView, LinkoNvView, SystemInfo } from "@/lib/types"

/** Set once the launcher chose the settings for this PC by itself, or found the player's own. */
const DONE = "linko.autoRecommended.v2"
/** Set once the launcher wrote its own language into F10 (only where F10 had none chosen). */
const LANGUAGE_SET = "linko.menuLanguage.v1"
/** The build whose first start last checked the key layout (`refresh_linko_controls`). */
const CONTROLS_CHECKED = "linko.controlsCheckedBuild.v1"

/**
 * Before LinkoArts build starts, what players' logs showed to matter, chosen for this PC:
 *
 * - NVIDIA's shader heap. Every 0x887A0005 (device lost) in the logs of 7-8 Dec 2026 ran with
 *   the driver's default 512 MiB, on an RTX 3090 with 24 GB as on 8 GB cards: the launcher asks
 *   Windows once to raise it (1024 MiB up to 10 GB of video memory, 2048 above), as larp's own
 *   troubleshooting says. The player answers Windows' prompt; a No is not asked again.
 * - The Mode tab's recommendation for the card, its memory and the RAM (8 GB cards: textures
 *   down and DLSS performance; the logs show an 8 GB card at 2 fps with its memory full), put in
 *   once, and only while the player has chosen nothing of their own in F10, on the Mode tab's
 *   list or in Launch options.
 *
 * Never throws: a failure here does not stop the start.
 */
export async function recommendOnFirstPlay(repo: string): Promise<void> {
  try {
    const snap = useStore.getState().snap
    if (!snap) return
    const project = allProjects(snap).find((p) => p.repo === repo)
    if (!project || project.kind !== "release") return
    const system = withSpec(snap.system, snap.settings)
    await refreshControls(repo)
    await raiseShaderHeap(system)
    const language = getLocale().startsWith("ru") ? "ru" : "en"
    const menu = await act<LinkoMenuView>({ type: "linko_menu", language })
    // The build's list is still being read: which kind of build it is is not known yet.
    if (menu.state === "loading") return
    // F10 speaks the language of Windows' own interface, which is English on many Russian PCs: the
    // launcher's language goes into F10 once, as a value of its file (F10 can still change it).
    if (menu.format === "larp-ini" && !localStorage.getItem(LANGUAGE_SET)) {
      const now = menu.values?.language
      if (language === "ru" && (!now || now.from === "default" || now.from === "build")) {
        await act({ type: "set_linko_menu", var: "language", value: "ru" })
      }
      localStorage.setItem(LANGUAGE_SET, "done")
    }
    if (localStorage.getItem(DONE)) return
    // The language is not a choice of picture: the launcher may have put it in itself.
    const own = Object.entries(menu.values ?? {}).some(([key, v]) => key !== "language" && (v.from === "f1" || v.from === "options"))
    if (own) {
      localStorage.setItem(DONE, "the player's own")
      return
    }
    if (menu.format === "larp-ini") {
      const set = larpRecommended(system)
      if (!set) return
      for (const [key, value] of Object.entries(set)) await act({ type: "set_linko_menu", var: key, value })
      await act({ type: "set_linko_mode", mode: withLarpRecommended(snap.linko.mode, system) })
    } else {
      const recommended = recommendedFor(system)
      if (!recommended) return
      await act({ type: "set_linko_mode", mode: withRecommended(snap.linko.mode, recommended) })
    }
    localStorage.setItem(DONE, "applied")
    toast(t("linko.own.autoRecommended"))
  } catch {
    // The start goes on with what is set.
  }
}

/**
 * NVIDIA's shader heap at the driver's default on an NVIDIA card: Windows is asked to raise it,
 * and asked again when the driver lost it later; asked at every Play until the player said No (or
 * it failed) twice since it was last raised (the crash window still offers it). See lib/nv-heap.ts.
 */
async function raiseShaderHeap(system: SystemInfo | null) {
  const card = cardOf(system)
  if (!card?.nvidia) {
    await act({ type: "set_linko_heap_fallback", on: false }).catch(() => undefined)
    return
  }
  // Read again now, not the answer kept from earlier in this run: the heap may have been raised
  // since (in the game's own window, or F10), and the A/B is decided by it.
  const view = await readHeap()
  if (view.state !== "ready") return
  const nos = heapNos(localStorage.getItem(HEAP_NOS), localStorage.getItem(HEAP_KEPT))
  if (!heapAsk(nos, view.mb)) {
    if (view.mb != null && view.mb > 512) {
      localStorage.setItem(HEAP_KEPT, "raised")
      localStorage.setItem(HEAP_NOS, "0")
    }
    await act({ type: "set_linko_heap_fallback", on: heapFallback(nos, view.mb) }).catch(() => undefined)
    return
  }
  await askWindows(heapFor(card.vram_gb), nos)
}

/** The heap as the driver has it now (read again, waited for a few seconds). */
async function readHeap(): Promise<LinkoNvView> {
  let view = await act<LinkoNvView>({ type: "linko_nv_status", again: true })
  for (let i = 0; i < 20 && view.state === "busy"; i++) {
    await new Promise((resolve) => window.setTimeout(resolve, 500))
    view = await act<LinkoNvView>({ type: "linko_nv_status", again: false })
  }
  return view
}

/** Windows is asked to raise the heap to `mb`; the player's answer is kept (No counted). */
async function askWindows(mb: number, nos: number) {
  toast(t("linko.own.heapAsk", { mb: String(mb) }), { duration: 15000 })
  await act({ type: "set_linko_nv_heap", mb })
  // The driver reads the heap when the game starts: wait for the player's answer to Windows first.
  for (let i = 0; i < 180; i++) {
    await new Promise((resolve) => window.setTimeout(resolve, 500))
    const now = await act<LinkoNvView>({ type: "linko_nv_status", again: false })
    if (now.state !== "busy") {
      const kept = heapKept(now.note, now.mb)
      const after = heapNosAfter(nos, kept)
      localStorage.setItem(HEAP_KEPT, kept)
      localStorage.setItem(HEAP_NOS, String(after))
      await act({ type: "set_linko_heap_fallback", on: heapFallback(after, now.mb) }).catch(() => undefined)
      break
    }
  }
}

/**
 * At the launcher's start, not only at Play: NVIDIA's shader heap at the driver's 512 MiB is
 * offered to be raised (the owner's word of 14 Dec 2026), as a notice with a button. Windows asks
 * only when the player presses it; a notice closed counts as no No, and Play still asks as before.
 */
export async function offerHeapAtStart(): Promise<void> {
  try {
    const snap = useStore.getState().snap
    if (!snap || !allProjects(snap).some((p) => p.kind === "release" && p.installed)) return
    const card = cardOf(withSpec(snap.system, snap.settings))
    if (!card?.nvidia) return
    const view = await readHeap()
    if (view.state !== "ready") return
    const nos = heapNos(localStorage.getItem(HEAP_NOS), localStorage.getItem(HEAP_KEPT))
    if (!heapAsk(nos, view.mb)) return
    const mb = heapFor(card.vram_gb)
    toast.warning(t("linko.own.heapStart", { mb: String(mb) }), {
      duration: Infinity,
      action: { label: t("linko.own.heapStartRaise", { mb: String(mb) }), onClick: () => void askWindows(mb, nos).catch(() => undefined) },
    })
  } catch {
    // Play asks again.
  }
}

/**
 * The first start of each new LinkoArts build: a key layout of the player's own goes back to
 * Classic PC, the file kept beside it (launcher/linko_menu.rs `refresh_controls_for_build`).
 * `controls.ini` names pad buttons, not actions, and layouts made by hand or carried over from
 * older builds crossed them through every update ("the punch key jumps", 11 Dec 2026).
 */
async function refreshControls(repo: string): Promise<void> {
  if (!repo.endsWith("/LinkoArts-build")) return
  const build = useStore.getState().snap?.linko?.installed
  if (!build || localStorage.getItem(CONTROLS_CHECKED) === build) return
  const done = await act<{ reset: boolean; backup: string | null }>({ type: "refresh_linko_controls", build })
  localStorage.setItem(CONTROLS_CHECKED, build)
  if (done.reset) {
    toast.info(t("library.action.controlsReset.title"), {
      description: t("library.action.controlsReset.text", { backup: done.backup ?? "" }),
      duration: 30_000,
    })
  }
}

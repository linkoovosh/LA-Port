import { AlertTriangle } from "lucide-react"
import { useEffect, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { useT } from "@/i18n"
import { act, inTauri, openUrl } from "@/lib/api"
import { NVIDIA_DRIVERS_URL } from "@/lib/links"
import { oldRtx50Driver } from "@/lib/nv-driver"
import { withSpec } from "@/lib/compat"
import { cardOf } from "@/lib/linko-presets"
import { HEAP_KEPT, HEAP_NOS, heapFor, heapKept, heapNos, heapNosAfter, type HeapKept } from "@/lib/nv-heap"
import { allProjects, run, useStore } from "@/lib/store"
import type { CrashKind, LinkoNvView } from "@/lib/types"

/** The switch each advice offers to add to the player's own (Launch options), if any. */
const SWITCH: Partial<Record<CrashKind, string>> = {
  device_lost: "VICTORY_D3D12_DRED=1",
  watchdog: "VICTORY_TITLE_WATCHDOG=0",
  watchdog_start: "VICTORY_TITLE_WATCHDOG=0",
}

/** The project tab each advice opens, if one holds its first step. */
const TAB: Partial<Record<CrashKind, "graphics" | "launch">> = {
  device_lost: "graphics",
  water: "graphics",
  memory: "graphics",
}

/** The window comes up over whatever is in front once the game is gone, so the advice is seen at once. */
async function raiseWindow() {
  if (!inTauri) return
  try {
    const { getCurrentWindow } = await import("@tauri-apps/api/window")
    const window = getCurrentWindow()
    await window.unminimize()
    await window.setFocus()
  } catch {
    // The advice is in the window either way.
  }
}

/**
 * After LinkoArts build stopped with an error: what it was and what to do, read by the launcher from
 * the exit code and the end of the game's log (launcher/crash.rs). Shown at once, over everything.
 */
/** Raising Windows' GPU timeout: the button, then where it stands (the runner asks for administrator rights). */
function TdrRaise() {
  const t = useT()
  const [state, setState] = useState<string | null>(null)
  useEffect(() => {
    if (state !== "busy") return
    const id = window.setInterval(async () => {
      const now = (await run({ type: "linko_tdr_status" })) as { state: string | null } | undefined
      if (now?.state && now.state !== "busy") setState(now.state)
    }, 1000)
    return () => window.clearInterval(id)
  }, [state])
  const raise = async () => {
    setState("busy")
    await run({ type: "raise_linko_tdr" })
  }
  const known = ["busy", "done", "cancelled", "old_build", "failed"]
  return (
    <div className="space-y-2 rounded-lg border border-line bg-fill-1 px-3 py-2">
      <p className="text-secondary text-fg">{t("linko.crash.shortTdr")}</p>
      {state && known.includes(state) ? (
        <p className="text-caption text-fg-2">{t(`linko.crash.tdr.${state as "busy"}`)}</p>
      ) : null}
      {state !== "busy" && state !== "done" && (
        <Button variant="primary" onClick={() => void raise()}>{t("linko.crash.tdr.raise")}</Button>
      )}
    </div>
  )
}

/**
 * NVIDIA's shader heap at the driver's 512 MiB: the button that raises it (the runner asks for
 * administrator rights), then how it went. Play asks until two No since it was raised
 * (lib/nv-heap.ts), so the crash that follows offers it here too; a No here counts as one.
 */
function HeapRaise() {
  const t = useT()
  const vram = useStore((s) => cardOf(withSpec(s.snap?.system ?? null, s.snap?.settings))?.vram_gb ?? null)
  const mb = heapFor(vram)
  const [state, setState] = useState<"idle" | "busy" | HeapKept>("idle")
  useEffect(() => {
    if (state !== "busy") return
    const id = window.setInterval(async () => {
      const now = await act<LinkoNvView>({ type: "linko_nv_status", again: false })
      if (now.state === "busy") return
      const kept = heapKept(now.note, now.mb)
      const nos = heapNos(localStorage.getItem(HEAP_NOS), localStorage.getItem(HEAP_KEPT))
      localStorage.setItem(HEAP_KEPT, kept)
      localStorage.setItem(HEAP_NOS, String(heapNosAfter(nos, kept)))
      setState(kept)
    }, 1000)
    return () => window.clearInterval(id)
  }, [state])
  const raise = async () => {
    setState("busy")
    await run({ type: "set_linko_nv_heap", mb })
  }
  return (
    <div className="space-y-2 rounded-lg border border-line bg-fill-1 px-3 py-2">
      <p className="text-secondary text-fg">{t("linko.crash.smallHeap")}</p>
      {state !== "idle" && <p className="text-caption text-fg-2">{t(`linko.crash.heap.${state}`, { mb: String(mb) })}</p>}
      {state !== "busy" && state !== "raised" && (
        <Button variant="primary" onClick={() => void raise()}>
          {t("linko.crash.heap.raise", { mb: String(mb) })}
        </Button>
      )}
    </div>
  )
}

/** The launcher's mod of a name the build gives it, for the ones the advice turns off. */
const OVERLAY_MODS: Record<string, string> = { ViceMon: "vicemon" }

/**
 * The GPU lost before the first frame, with mods in: the mods are named, and an overlay that
 * hooks the picture is offered to be turned off first. A player's seven starts of 14 Dec 2026
 * (0.48.11, RTX 5070) each lost the GPU 3 s after it was made with Kerosene and ViceMon in; the
 * same PC without mods played 1 h 14 min.
 */
function StartLoss({ mods, onMods, alreadyOff = [] }: { mods: string[]; onMods: () => void; alreadyOff?: string[] }) {
  const t = useT()
  const [off, setOff] = useState<string[]>(alreadyOff)
  const overlays = mods.filter((name) => OVERLAY_MODS[name] && !off.includes(name))
  const turnOff = async (name: string) => {
    await run({ type: "set_mod_enabled", id: OVERLAY_MODS[name], enabled: false }, t("linko.crash.startLoss.off", { name }))
    setOff((list) => [...list, name])
  }
  return (
    <div className="space-y-2 rounded-lg border border-warn/30 bg-warn/8 px-3 py-2">
      <p className="text-secondary text-fg">{t("linko.crash.startLoss.text", { mods: mods.join(", ") })}</p>
      <div className="flex flex-wrap gap-2">
        {overlays.map((name) => (
          <Button key={name} variant="primary" onClick={() => void turnOff(name)}>
            {t("linko.crash.startLoss.turnOff", { name })}
          </Button>
        ))}
        <Button variant="secondary" onClick={onMods}>
          {t("linko.crash.startLoss.mods")}
        </Button>
      </div>
    </div>
  )
}

/**
 * Steam's overlay and VISE hooking the frame's output from each other until the stack ran out:
 * VISE (and what needs it) offered to be turned off. A player's five starts of 14 Dec 2026, the
 * launcher started through Steam.
 */
function OverlayLoop() {
  const t = useT()
  const [off, setOff] = useState(false)
  const turnOff = async () => {
    await run({ type: "set_mod_enabled", id: "vise", enabled: false }, t("linko.crash.overlayLoop.off"))
    setOff(true)
  }
  return (
    <div className="space-y-2 rounded-lg border border-warn/30 bg-warn/8 px-3 py-2">
      {off ? (
        <p className="text-secondary text-fg">{t("linko.crash.overlayLoop.off")}</p>
      ) : (
        <Button variant="primary" onClick={() => void turnOff()}>{t("linko.crash.overlayLoop.turnOff")}</Button>
      )}
    </div>
  )
}

export function CrashDialog() {
  const t = useT()
  const crash = useStore((s) => s.snap!.job.crash)
  // An RTX 50 on an NVIDIA driver older than 621: its hangs (0x887A0006) are told as such.
  const oldDriver = useStore((s) => oldRtx50Driver(s.snap?.system)?.version ?? null)
  const repo = useStore((s) => s.snap!.job.repo)
  const project = useStore((s) => (repo ? allProjects(s.snap!).find((p) => p.repo === repo) ?? null : null))
  const setTab = useStore((s) => s.setTab)
  const setView = useStore((s) => s.setView)
  const key = crash ? `${crash.code}:${crash.kind}:${crash.detail}` : null
  useEffect(() => {
    if (key) void raiseWindow()
  }, [key])
  if (!crash) return null
  const close = () => void run({ type: "dismiss_crash" })
  const goTo = (tab: "graphics" | "launch" | "activity") => {
    if (repo) void run({ type: "select", repo })
    setView("library")
    setTab(tab)
    close()
  }
  const line = SWITCH[crash.kind]
  const switches = project?.launch.switches ?? ""
  const hasLine = !!line && switches.split(/\r?\n/).some((l) => l.trim() === line)
  const addLine = async () => {
    if (!line || !repo) return
    const name = line.slice(0, line.indexOf("=") + 1)
    const kept = switches.split(/\r?\n/).filter((l) => l.trim() !== "" && !l.trim().startsWith(name))
    await run({ type: "set_project_switches", repo, value: [...kept, line].join("\n") })
    toast.success(t("linko.crash.added", { line }))
  }
  const tab = TAB[crash.kind]
  const k = `linko.crash.kinds.${crash.kind}` as const
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && close()}
      eyebrow={
        <span className="flex items-center gap-1.5 text-bad">
          <AlertTriangle className="size-3.5" />
          {crash.code ? t("linko.crash.code", { code: crash.code.toUpperCase().replace(/^0X/, "0x") }) : t("linko.crash.noCode")}
        </span>
      }
      title={t(`${k}.title`)}
      description={t(`${k}.what`)}
      className="w-[min(620px,calc(100vw-48px))]"
      footer={
        <>
          <Button variant="primary" onClick={close}>{t("linko.crash.ok")}</Button>
          {tab && <Button variant="ghost" onClick={() => goTo(tab)}>{t(`linko.crash.open.${tab}`)}</Button>}
          {crash.kind === "app_control" && (
            <Button variant="ghost" onClick={() => void run({ type: "open_app_control" })}>
              {t("linko.crash.kinds.app_control.open")}
            </Button>
          )}
          {(crash.kind === "game_files" || crash.kind === "game_exe") && (
            <Button
              variant="ghost"
              onClick={() => {
                setView("settings")
                close()
              }}
            >
              {t("linko.crash.open.files")}
            </Button>
          )}
          {line && !hasLine && <Button variant="ghost" onClick={() => void addLine()}>{t("linko.crash.add", { line })}</Button>}
          <Button variant="ghost" className="mr-auto" onClick={() => goTo("activity")}>{t("linko.crash.open.activity")}</Button>
        </>
      }
    >
      <div className="space-y-3">
        {crash.kind === "device_lost" && crash.before_first_frame && crash.mods.length > 0 && (
          <StartLoss
            mods={crash.mods}
            alreadyOff={crash.vicemon_off ? ["ViceMon"] : []}
            onMods={() => {
              setView("mods")
              close()
            }}
          />
        )}
        {crash.code?.toLowerCase() === "0x887a0006" && oldDriver != null && (
          <div className="space-y-2 rounded-lg border border-warn/30 bg-warn/8 px-3 py-2">
            <p className="text-secondary text-fg">{t("dialogs.oldDriver.text", { version: oldDriver })}</p>
            <Button size="sm" variant="primary" onClick={() => void openUrl(NVIDIA_DRIVERS_URL)}>
              {t("dialogs.oldDriver.download")}
            </Button>
          </div>
        )}
        {crash.vicemon_off && (
          <p className="rounded-lg border border-warn/30 bg-warn/8 px-3 py-2 text-secondary text-fg">{t("linko.crash.vicemon.off")}</p>
        )}
        {crash.vicemon_not_cause && (
          <p className="rounded-lg border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">{t("linko.crash.vicemon.notCause")}</p>
        )}
        {crash.small_heap && crash.kind === "device_lost" && <HeapRaise />}
        {crash.short_tdr && crash.kind === "device_lost" && <TdrRaise />}
        <p className="whitespace-pre-line text-body text-fg-2" data-selectable>{t(`${k}.steps`)}</p>
        {crash.kind === "overlay_loop" && <OverlayLoop />}
        {crash.detail && (
          <div className="space-y-1">
            <p className="text-caption font-medium text-fg-3">{t("linko.crash.detail")}</p>
            <p className="break-words rounded-md bg-fill-2 px-2.5 py-1.5 font-mono text-caption text-fg-2" data-selectable>{crash.detail}</p>
          </div>
        )}
        {/* Smart App Control is the PC's setting: nothing to send. */}
        {crash.kind !== "app_control" && <p className="text-caption text-fg-3">{t("linko.crash.more")}</p>}
      </div>
    </Dialog>
  )
}

import { useEffect } from "react"
import { Toaster, toast } from "sonner"
import { Sidebar } from "@/components/shell/sidebar"
import { WindowControls } from "@/components/shell/window-controls"
import { WinterGarland, WinterHost } from "@/components/shell/winter"
import { TooltipProvider } from "@/components/ui/tooltip"
import { Dialogs, FIRST_RUN_DONE } from "@/features/dialogs/dialogs"
import { formatBytes, useT } from "@/i18n"
import { LibrarySkeleton, LibraryView } from "@/features/library/library-view"
import { SettingsView } from "@/features/settings/settings-view"
import { ModsView } from "@/features/mods/mods-view"
import { OnlineView } from "@/features/online/online-view"
import { KeysView } from "@/features/keys/keys-view"
import { MurchatJoin, MurchatReportAsk } from "@/features/mods/murchat-panel"
import { act, getBackend, platformName } from "@/lib/api"
import { offerHeapAtStart } from "@/lib/auto-recommended"
import { scheduleRefresh, useStore } from "@/lib/store"
import { setEdition } from "@/lib/theme"

/** Whether this run offered to raise NVIDIA's shader heap already. */
let heapOffered = false
/** Whether this run showed the first-run screen already. */
let firstRunShown = false
/** When the offer to clear old shader caches was last shown: not again for a week. */
const STALE_ASKED = "linko.staleCaches.asked"
/** Old caches worth a word: a gigabyte or more. */
const STALE_WORTH = 1024 ** 3
/** The last change of F10's files the window has read (launcher/f10_sync.rs). */
let f10Seen: number | null = null

export function App() {
  const t = useT()
  // Only whether a snapshot came and the platform: the window's frame is not drawn again for every snapshot.
  const ready = useStore((s) => s.snap !== null)
  const mac = (useStore((s) => s.snap?.brand.platform) ?? platformName()) === "macos"
  const view = useStore((s) => s.view)
  // The PC's card is known once the launcher looked: NVIDIA's shader heap is offered then, once.
  const gpuKnown = useStore((s) => (s.snap?.system?.gpus?.length ?? 0) > 0)
  // The edition's look (violet for single player, orange on black for RP/MP), as the snapshot says.
  const edition = useStore((s) => s.snap?.brand.edition)
  useEffect(() => {
    if (edition) setEdition(edition === "sp" ? "sp" : "mp")
  }, [edition])
  // A new player's first start: the first-run screen, once a run, until it was seen through.
  // It comes after the notice: the notice is agreed to first, alone on the screen.
  const firstRun = useStore((s) => s.snap?.linko.first_run ?? false)
  const noticeAccepted = useStore((s) => s.snap?.notice_accepted ?? false)
  useEffect(() => {
    if (firstRun && noticeAccepted && !firstRunShown && !localStorage.getItem(FIRST_RUN_DONE)) {
      firstRunShown = true
      useStore.getState().open({ kind: "first_run" })
    }
  }, [firstRun, noticeAccepted])
  // F10's files changed (in the game, or by the launcher into a game that takes it while it plays):
  // every page that shows them reads them again, and the player sees they are in step.
  const sync = useStore((s) => s.snap?.f10_sync)
  useEffect(() => {
    if (!sync) return
    const first = f10Seen === null
    if (!first && sync.generation !== f10Seen) {
      window.dispatchEvent(new Event("linko-f10-changed"))
      if (sync.from === "game" || sync.live) toast.success(t("linko.sync.done"), { id: "f10-sync", duration: 2500 })
    }
    f10Seen = sync.generation
  }, [sync, t])
  // Old shader caches the launcher found: said once a week with what and how much, cleared only on the player's word.
  const stale = useStore((s) => s.snap?.stale_caches)
  const staleBytes = stale ? stale.driver_bytes + stale.builds_bytes : 0
  useEffect(() => {
    if (!stale || staleBytes < STALE_WORTH) return
    const asked = Number(localStorage.getItem(STALE_ASKED) ?? 0)
    if (Date.now() - asked < 7 * 86_400_000) return
    localStorage.setItem(STALE_ASKED, String(Date.now()))
    toast.message(t("linko.stale.found", { size: formatBytes(staleBytes) }), {
      id: "stale-caches",
      duration: Infinity,
      description: t("linko.stale.what", { driver: formatBytes(stale.driver_bytes), builds: formatBytes(stale.builds_bytes), count: stale.builds.length }),
      action: {
        label: t("linko.stale.clear", { size: formatBytes(staleBytes) }),
        onClick: () =>
          void act<number>({ type: "clear_stale_caches" }).then(
            (freed) => toast.success(t("linko.stale.cleared", { size: formatBytes(freed) })),
            (e) => toast.error(String(e)),
          ),
      },
      cancel: { label: t("linko.stale.later"), onClick: () => undefined },
    })
  }, [stale, staleBytes, t])
  useEffect(() => {
    if (gpuKnown && !heapOffered) {
      heapOffered = true
      void offerHeapAtStart()
    }
  }, [gpuKnown])
  useEffect(() => {
    let off: (() => void) | undefined
    void getBackend().then(async (b) => {
      off = await b.onChange(scheduleRefresh)
      // The launcher follows the system's language unless the player chose one.
      await act({ type: "set_system_languages", languages: [...navigator.languages] }).catch(() => undefined)
      scheduleRefresh()
    })
    return () => off?.()
  }, [])
  return (
    <TooltipProvider>
      <div className="flex h-full">
        <Sidebar />
        <main className="relative min-w-0 flex-1">
          <WinterGarland />
          {/* The top of the window drags it; the controls sit over the art. WebView2 (Windows)
              moves the window from the `drag` class; WebKitGTK and WKWebView ignore it, so Tauri
              drags from data-tauri-drag-region there. */}
          {/* macOS draws its own traffic lights (top left, over the sidebar), so no buttons here. */}
          <div data-tauri-drag-region="deep" className="drag absolute inset-x-0 top-0 z-30 flex h-10 justify-end">
            {!mac && <WindowControls />}
          </div>
          {!ready ? view === "library" && <LibrarySkeleton /> : view === "library" ? <LibraryView /> : view === "mods" ? <ModsView /> : view === "online" ? <OnlineView /> : view === "keys" ? <KeysView /> : <SettingsView />}
        </main>
      </div>
      <WinterHost />
      <Dialogs />
      <MurchatJoin />
      <MurchatReportAsk />
      <Toaster
        position="bottom-right"
        theme="dark"
        containerAriaLabel={t("shell.notifications")}
        toastOptions={{ className: "!glass !rounded-lg !text-fg !border-line !text-[13px]" }}
      />
    </TooltipProvider>
  )
}

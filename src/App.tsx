import { useEffect } from "react"
import { Toaster } from "sonner"
import { Sidebar } from "@/components/shell/sidebar"
import { WindowControls } from "@/components/shell/window-controls"
import { WinterGarland, WinterHost } from "@/components/shell/winter"
import { TooltipProvider } from "@/components/ui/tooltip"
import { Dialogs, FIRST_RUN_DONE } from "@/features/dialogs/dialogs"
import { useT } from "@/i18n"
import { LibrarySkeleton, LibraryView } from "@/features/library/library-view"
import { SettingsView } from "@/features/settings/settings-view"
import { ModsView } from "@/features/mods/mods-view"
import { OnlineView } from "@/features/online/online-view"
import { KeysView } from "@/features/keys/keys-view"
import { MurchatJoin, MurchatReportAsk } from "@/features/mods/murchat-panel"
import { act, getBackend, platformName } from "@/lib/api"
import { offerHeapAtStart } from "@/lib/auto-recommended"
import { scheduleRefresh, useStore } from "@/lib/store"

/** Whether this run offered to raise NVIDIA's shader heap already. */
let heapOffered = false
/** Whether this run showed the first-run screen already. */
let firstRunShown = false

export function App() {
  const t = useT()
  // Only whether a snapshot came and the platform: the window's frame is not drawn again for every snapshot.
  const ready = useStore((s) => s.snap !== null)
  const mac = (useStore((s) => s.snap?.brand.platform) ?? platformName()) === "macos"
  const view = useStore((s) => s.view)
  // The PC's card is known once the launcher looked: NVIDIA's shader heap is offered then, once.
  const gpuKnown = useStore((s) => (s.snap?.system?.gpus?.length ?? 0) > 0)
  // A new player's first start: the first-run screen, once a run, until it was seen through.
  const firstRun = useStore((s) => s.snap?.linko.first_run ?? false)
  useEffect(() => {
    if (firstRun && !firstRunShown && !localStorage.getItem(FIRST_RUN_DONE)) {
      firstRunShown = true
      useStore.getState().open({ kind: "first_run" })
    }
  }, [firstRun])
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

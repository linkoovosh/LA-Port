import { AlertTriangle, ArrowDownToLine, Check, Clock, ExternalLink, Gamepad2, Globe, Heart, Keyboard, MessageCircle, Minus, Plus, Puzzle, RefreshCw, Settings2 } from "lucide-react"
import { useEffect, useRef } from "react"
import { toast } from "sonner"
import { ProjectAvatar } from "@/components/art/project-avatar"
import { Spinner } from "@/components/ui/spinner"
import { Button } from "@/components/ui/button"
import { formatBytes, useT } from "@/i18n"
import { openUrl, platformName } from "@/lib/api"
import { COMMUNITY_URL, SUPPORT_URL } from "@/lib/links"
import { shortStage } from "@/lib/format"
import { allProjects, run, useAlias, useJob, useSelected, useStore } from "@/lib/store"
import { mainGpu } from "@/lib/compat"
import type { Project, ReadyStatus } from "@/lib/types"
import { useShallow } from "zustand/react/shallow"
import { cn } from "@/lib/utils"
import { Brand } from "./brand"
import { LauncherUpdate } from "@/features/shared/launcher-update"
import { JobCard } from "./job-card"
import { Bone } from "./skeleton"

/**
 * The sidebar of a launcher with one build: the two pages, and what a start needs
 * (the build, the game files, NVIDIA's files) with its state at a glance.
 */
export function Sidebar() {
  const t = useT()
  // macOS draws its traffic lights over the sidebar's top left: they get the top strip, the brand sits below.
  const mac = (useStore((s) => s.snap?.brand.platform) ?? platformName()) === "macos"
  const view = useStore((s) => s.view)
  const setView = useStore((s) => s.setView)
  const site = useStore((s) => s.snap?.brand.site)
  const screenshot = useStore((s) => s.screenshot)
  const open = useStore((s) => s.open)
  // The single-player launcher has no online page (playing with others is the online launcher's),
  // but for a player who was playing online before the two were split.
  const sp = useStore((s) => s.snap?.brand.edition) === "sp"
  const online = useStore((s) => s.snap?.brand.online ?? !sp)
  const other = async () => {
    const done = await run<{ opened: "program" | "page" | "soon" }>({ type: "open_other_edition" })
    if (done?.opened === "page") toast.message(t("linko.edition.getSp"))
  }
  return (
    <aside className="snow-cap flex w-[264px] shrink-0 flex-col border-r border-line bg-sidebar">
      <div data-tauri-drag-region="deep" className={cn("drag flex shrink-0 items-center px-4", mac ? "h-[78px] items-end pb-3" : "h-12")}>
        <Brand />
      </div>
      <nav className="space-y-1 px-2 pt-1" aria-label={t("shell.nav.label")}>
        <NavItem icon={<Gamepad2 />} label={t("shell.nav.library")} active={view === "library"} onClick={() => setView("library")} />
        {online && <NavItem icon={<Globe />} label={t("shell.nav.online")} active={view === "online"} onClick={() => setView("online")} />}
        <NavItem icon={<Puzzle />} label={t("shell.nav.mods")} active={view === "mods"} onClick={() => setView("mods")} />
        <NavItem icon={<Keyboard />} label={t("shell.nav.keys")} active={view === "keys"} onClick={() => setView("keys")} />
        <NavItem icon={<Settings2 />} label={t("shell.nav.settings")} active={view === "settings"} onClick={() => setView("settings")} />
      </nav>
      <div className="min-h-0 flex-1 space-y-6 overflow-y-auto px-2 pt-6 pb-4">
        <Builds />
        <Checklist />
        <ModsOn />
      </div>
      <div className="space-y-2 border-t border-line px-2 py-3">
        <LauncherUpdate />
        <ReadyLine />
        <JobCard />
        {!screenshot && <UpdateCheck />}
        {!screenshot && sp && <OnlineLauncher />}
        {!screenshot && !sp && (
          <Button variant="ghost" size="sm" className="w-full justify-start gap-3 px-2" title={t("linko.edition.toSpHint")} onClick={() => void other()}>
            <Gamepad2 className="size-4!" /> <span className="min-w-0 truncate">{t("linko.edition.toSp")}</span>
          </Button>
        )}
        {!screenshot && (
          <Button variant="ghost" size="sm" className="w-full justify-start gap-3 px-2 text-accent-fg" onClick={() => void openUrl(SUPPORT_URL)}>
            <Heart className="size-4!" /> {t("linko.links.support")}
          </Button>
        )}
        {!screenshot && (
          <Button variant="ghost" size="sm" className="w-full justify-start gap-3 px-2" onClick={() => void openUrl(COMMUNITY_URL)}>
            <MessageCircle className="size-4!" /> {t("linko.links.community")}
          </Button>
        )}
        {!screenshot && site && (
          <Button variant="ghost" size="sm" className="w-full justify-start gap-3 px-2" onClick={() => void openUrl(site)}>
            <ExternalLink className="size-4!" /> {t("linko.status.page")}
          </Button>
        )}
        {!screenshot && (
          <Button variant="ghost" size="sm" className="w-full justify-start gap-3 px-2" onClick={() => open({ kind: "import" })}>
            <Plus className="size-4!" /> {t("linko.builds.add")}
          </Button>
        )}
      </div>
    </aside>
  )
}

/**
 * The launcher's own update, one row above the links: the version and where the check stands
 * under it. A press checks; with a release found it downloads it, with one downloaded it restarts.
 * A check the player asked for says its answer once, also when there is nothing new.
 */
function UpdateCheck() {
  const t = useT()
  const u = useStore((s) => s.snap?.updater)
  const version = useStore((s) => s.snap?.version)
  const asked = useRef(false)
  // The answer to a check the player asked for, once: when the state leaves "checking", or at once
  // when the check came back before a "checking" state was seen.
  const answer = () => {
    const now = useStore.getState().snap?.updater
    if (!asked.current || !now || now.state === "checking") return
    asked.current = false
    if (now.state === "current") toast.success(t("linko.links.updates.upToDate", { version: version ?? "" }))
    else if (now.state === "failed") toast.error(t("linko.links.updates.failed"), { description: now.error ?? undefined })
  }
  useEffect(answer, [u?.state])
  if (!u) return null
  // The card above (LauncherUpdate) carries a found, downloading or downloaded release, unless the
  // player put that release off with "Later": then this row offers it.
  const later = localStorage.getItem("linkoarts-launcher.update-later") === u.tag
  if (u.state === "downloading" || u.state === "downloaded" || (u.state === "available" && !later)) return null
  const busy = u.state === "checking"
  const fresh = u.state === "available"
  const v = version ?? ""
  const label = fresh
    ? t("linko.links.updates.install", { tag: u.tag ?? "" })
    : busy
      ? t("linko.links.updates.checking")
      : t("linko.links.updates.check")
  const sub = fresh
    ? t("linko.links.updates.from", { version: v })
    : u.state === "current"
      ? t("linko.links.updates.current", { version: v })
      : u.state === "failed"
        ? t("linko.links.updates.notChecked", { version: v })
        : t("linko.links.updates.version", { version: v })
  const press = () => {
    if (fresh) void run({ type: "download_update" })
    else if (!busy) {
      asked.current = true
      // The state is read again first: the launcher sets "checking" before the action returns.
      void run({ type: "check_update" })
        .then(() => useStore.getState().refresh())
        .then(answer)
    }
  }
  const icon = busy ? <Spinner className="size-4" /> : fresh ? <ArrowDownToLine className="size-4" /> : <RefreshCw className="size-4" />
  return (
    <button
      type="button"
      onClick={press}
      disabled={busy}
      aria-busy={busy}
      className={cn(
        "flex w-full cursor-pointer items-center gap-3 rounded-md px-2 py-1.5 text-left transition-colors duration-150 hover:bg-fill-1 active:bg-fill-2 disabled:cursor-default disabled:hover:bg-transparent",
        fresh && "bg-accent/10 hover:bg-accent/15",
      )}
    >
      <span className={cn("grid size-4 shrink-0 place-items-center", fresh ? "text-accent-fg" : "text-fg-3")}>{icon}</span>
      <span className="min-w-0 flex-1">
        <span className={cn("block truncate text-secondary font-medium", fresh ? "text-accent-fg" : "text-fg/90")}>{label}</span>
        <span className={cn("block truncate text-caption", u.state === "failed" ? "text-warn" : "text-fg-3")}>{sub}</span>
      </span>
    </button>
  )
}

/**
 * "Play with others / RP" in the single-player launcher: playing with others is the online
 * launcher's, a program of its own. Opens it when it is on this PC, the page of its release when
 * it has one, and says it is coming before that. Until it is out, a player who plays online
 * keeps the online part here (launcher/solo.rs), or asks for it from this card.
 */
function OnlineLauncher() {
  const t = useT()
  const state = useStore((s) => s.snap?.brand.online_launcher) ?? "soon"
  const kept = useStore((s) => s.snap?.brand.online_kept) ?? false
  const refresh = useStore((s) => s.refresh)
  const keep = async () => {
    await run({ type: "keep_online" })
    await refresh()
    toast.success(t("linko.edition.kept"))
  }
  const press = async () => {
    const done = await run<{ opened: "program" | "page" | "soon" }>({ type: "open_other_edition" })
    if (done?.opened === "page") toast.message(t("linko.edition.getOnline"), { duration: 15000 })
    else if (done?.opened === "soon") {
      if (kept) toast.message(t("linko.edition.soon"), { description: t("linko.edition.soonKept"), duration: 15000 })
      else toast.message(t("linko.edition.soon"), { description: t("linko.edition.soonAsk"), duration: 20000, action: { label: t("linko.edition.keep"), onClick: () => void keep() } })
    }
  }
  const sub = state === "installed" ? t("linko.edition.open") : state === "available" ? t("linko.edition.download") : kept ? t("linko.edition.soonSubKept") : t("linko.edition.soonSub")
  return (
    <button
      type="button"
      onClick={() => void press()}
      title={t("linko.edition.toOnlineHint")}
      className={cn(
        "flex w-full cursor-pointer items-center gap-3 rounded-md px-2 py-1.5 text-left transition-colors duration-150 hover:bg-fill-1 active:bg-fill-2",
        state === "available" && "bg-accent/10 hover:bg-accent/15",
      )}
    >
      <span className={cn("grid size-4 shrink-0 place-items-center", state === "available" ? "text-accent-fg" : "text-fg-3")}>
        {state === "available" ? <ArrowDownToLine className="size-4" /> : state === "soon" ? <Clock className="size-4" /> : <Globe className="size-4" />}
      </span>
      <span className="min-w-0 flex-1">
        <span className={cn("block truncate text-secondary font-medium", state === "available" ? "text-accent-fg" : "text-fg/90")}>{t("linko.edition.toOnline")}</span>
        <span className="block truncate text-caption text-fg-3">{sub}</span>
      </span>
    </button>
  )
}

/**
 * Everything the online and the RP need, made ready in the background (launcher/ready.rs), in one
 * line: ready, what is being updated and how far, that it waits for the game, or what did not
 * download with Retry.
 */
function ReadyLine() {
  const t = useT()
  const r = useStore(useShallow((s) => s.snap?.linko.ready ?? null))
  const job = useJob()
  // Shown once the build is in, or on a new player's profile, where the pass installs it.
  const installed = useStore((s) => (s.snap ? s.snap.linko.first_run || allProjects(s.snap).some((p) => p.kind === "release" && p.installed) : false))
  // The single-player launcher prepares the build, the mods and the card's files, no online
  // (unless it keeps the online part).
  const sp = useStore((s) => !(s.snap?.brand.online ?? s.snap?.brand.edition !== "sp"))
  if (!r || !installed) return null
  const what = (status: ReadyStatus) => (status.what ? t(`linko.ready.what.${status.what}`, { name: status.name }).trim() : "")
  const progress = r.total > 0 ? t("linko.ready.progress", { got: formatBytes(r.got), total: formatBytes(r.total) }) : ""
  const failed = r.state === "failed"
  const label =
    r.state === "ready"
      ? t(sp ? "linko.ready.readySp" : "linko.ready.ready")
      : r.state === "working"
        ? r.what
          ? t("linko.ready.working", { what: what(r) })
          : t("linko.ready.checking")
        : r.state === "after_game"
          ? t("linko.ready.afterGame")
          : failed
            ? t("linko.ready.failed", { what: what(r) })
            : t("linko.ready.checking")
  const sub =
    r.state === "ready"
      ? t(sp ? "linko.ready.readySubSp" : "linko.ready.readySub")
      : r.state === "working"
        ? r.what === "build" && job?.running
          ? job.stage
          : progress
        : r.state === "after_game"
          ? t("linko.ready.afterGameSub")
          : failed
            ? r.error
            : ""
  const icon =
    r.state === "ready" ? (
      <Check className="size-4 text-ok" strokeWidth={2.25} />
    ) : r.state === "after_game" ? (
      <Clock className="size-4 text-fg-3" />
    ) : failed ? (
      <AlertTriangle className="size-4 text-warn" />
    ) : (
      <Spinner className="size-4 text-accent-fg" />
    )
  const body = (
    <>
      <span className="grid size-4 shrink-0 place-items-center">{icon}</span>
      <span className="min-w-0 flex-1">
        <span className={cn("block truncate text-secondary font-medium", failed ? "text-warn" : "text-fg/90")}>{label}</span>
        {sub && <span className="block truncate text-caption text-fg-3">{sub}</span>}
      </span>
    </>
  )
  // A build the launcher installed by itself: its first start prepares the shaders again.
  const built = r.built ? (
    <p role="note" className="rounded-md bg-accent/10 px-2 py-1.5 text-caption text-fg-2">
      {t("linko.ready.built", { version: r.built.replace(/^v/i, "") })}
    </p>
  ) : null
  if (!failed) {
    return (
      <>
        {built}
        <div role="status" aria-live="polite" title={sub || undefined} className="flex w-full items-center gap-3 rounded-md px-2 py-1.5">
          {body}
        </div>
      </>
    )
  }
  return (
    <>
      {built}
      <div role="alert" className="flex w-full items-start gap-3 rounded-md bg-warn/8 px-2 py-1.5">
        <span className="grid size-4 shrink-0 place-items-center pt-0.5">{icon}</span>
        <span className="min-w-0 flex-1">
          <span className="block truncate text-secondary font-medium text-warn" title={label}>{label}</span>
          <span className="flex items-center gap-2">
            <span className="min-w-0 flex-1 truncate text-caption text-fg-3" title={r.error}>{r.error}</span>
            <button
              type="button"
              onClick={() => void run({ type: "retry_ready" })}
              className="shrink-0 cursor-pointer rounded px-1 text-caption font-medium text-accent-fg hover:bg-fill-2"
            >
              {t("linko.ready.retry")}
            </button>
          </span>
        </span>
      </div>
    </>
  )
}

/** The builds: LinkoArts build first, then the ones the player added. Shown once there is more than one. */
function Builds() {
  const t = useT()
  const projects = useStore(useShallow((s) => (s.snap ? allProjects(s.snap) : [])))
  const selected = useStore((s) => s.snap?.selected ?? null)
  const setView = useStore((s) => s.setView)
  const job = useJob()
  const alias = useAlias()
  if (projects.length < 2) return null
  // LinkoArts build first, whatever order the launcher lists them in.
  const ordered = [...projects.filter((p) => p.kind === "release"), ...projects.filter((p) => p.kind !== "release")]
  const line = (p: Project) => {
    const working = p.build_job?.running ? p.build_job : job?.running && job.repo === p.repo ? job : null
    if (working) return <><Spinner className="size-3 text-accent-fg" /> {shortStage(working.stage_kind, working.stage)}</>
    if (p.update) return t("linko.builds.update")
    if (!p.installed) return t("linko.builds.notInstalled")
    return p.kind === "zip" ? t("linko.builds.imported") : p.kind === "local" ? t("linko.builds.local") : p.custom ? t("linko.builds.byLink") : t("linko.builds.installed")
  }
  return (
    <section aria-label={t("linko.builds.title")}>
      <h2 className="px-2 pb-1 text-caption font-semibold tracking-[0.01em] text-fg-2">{t("linko.builds.title")}</h2>
      <ul role="list" className="space-y-0.5">
        {ordered.map((p) => (
          <li key={p.repo}>
            <button
              type="button"
              aria-current={selected === p.repo ? "true" : undefined}
              onClick={() => {
                setView("library")
                void run({ type: "select", repo: p.repo })
              }}
              className={cn(
                "flex h-[46px] w-full cursor-pointer items-center gap-3 rounded-md px-2 text-left transition-colors duration-150 hover:bg-fill-1 active:bg-fill-2",
                selected === p.repo && "bg-fill-3 hover:bg-fill-3",
              )}
            >
              <ProjectAvatar project={p} owner={alias(p).owner} size={28} />
              <span className="min-w-0 flex-1">
                <span className="block truncate text-body font-medium text-fg/90">{alias(p).name}</span>
                <span className={cn("flex items-center gap-1 truncate text-caption", p.update ? "text-warn" : "text-fg-3")}>{line(p)}</span>
              </span>
            </button>
          </li>
        ))}
      </ul>
    </section>
  )
}

/** The mods that are on: a row opens the Mods page. */
function ModsOn() {
  const t = useT()
  const setView = useStore((s) => s.setView)
  const mods = useStore(useShallow((s) => s.snap?.linko.mods ?? []))
  return (
    <section aria-label={t("mods.sidebar.title")}>
      <h2 className="px-2 pb-1 text-caption font-semibold tracking-[0.01em] text-fg-2">{t("mods.sidebar.title")}</h2>
      {mods.length === 0 ? (
        <button type="button" onClick={() => setView("mods")} className="w-full cursor-pointer rounded-md px-2 py-1.5 text-left text-caption text-fg-3 hover:bg-fill-1">
          {t("mods.sidebar.none")}
        </button>
      ) : (
        <ul role="list" className="space-y-0.5">
          {mods.map((name) => (
            <li key={name}>
              <button type="button" onClick={() => setView("mods")} className="flex w-full cursor-pointer items-center gap-2 rounded-md px-2 py-1.5 text-left text-body text-fg/90 hover:bg-fill-1">
                <Puzzle className="size-3.5 shrink-0 text-accent-fg" />
                <span className="truncate">{name}</span>
              </button>
            </li>
          ))}
        </ul>
      )}
    </section>
  )
}

type Level = "good" | "todo" | "warn"

/** What a start needs, each with its state: a row opens the place where it is set. */
function Checklist() {
  const t = useT()
  const setView = useStore((s) => s.setView)
  const setTab = useStore((s) => s.setTab)
  const shownProject = useSelected()
  const ours = useStore((s) => (s.snap ? (allProjects(s.snap).find((p) => p.kind === "release") ?? null) : null))
  const project = shownProject?.kind === "release" ? shownProject : ours
  const state = useStore(
    useShallow((s) =>
      s.snap
        ? {
            files: s.snap.files.ok,
            chosen: s.snap.files.chosen,
            nvidia: s.snap.linko.nvidia_ready,
            amd: s.snap.linko.amd_ready,
            // A card without DLSS (AMD, Intel): FSR is its upscaler, from AMD's files.
            noDlss: (mainGpu(s.snap.system)?.vendor ?? "NVIDIA") !== "NVIDIA",
            // No card makes DLSS-G (RTX 20, 30, GTX): frame generation is FSR's, from the same files.
            fsrFrames: !!s.snap.linko.fsr_needed,
            dlss: s.snap.linko.mode.dlss,
            installed: s.snap.linko.installed,
            drive: s.snap.linko.cache_drive,
            free: s.snap.linko.cache_free,
            lowFree: s.snap.linko.low_free,
          }
        : null,
    ),
  )
  if (!state || !project) {
    return (
      <div aria-hidden className="space-y-3 px-2">
        <Bone className="h-3 w-24" />
        {[0, 1, 2].map((i) => (
          <Bone key={i} className="h-9 w-full rounded-md" />
        ))}
      </div>
    )
  }
  const toBuild = () => {
    void run({ type: "select", repo: project.repo })
    setView("library")
    setTab("overview")
  }
  const toMode = () => {
    void run({ type: "select", repo: project.repo })
    setView("library")
    setTab("graphics")
  }
  const rows: { label: string; value: string; level: Level; onClick(): void }[] = [
    {
      label: t("linko.status.build"),
      value: !project.installed
        ? t("linko.status.notInstalled")
        : project.update
          ? t("linko.status.update", { version: project.update })
          : (state.installed ?? t("linko.status.installed")),
      level: !project.installed ? "todo" : project.update ? "warn" : "good",
      onClick: toBuild,
    },
    {
      label: t("linko.status.game"),
      value: state.files ? t("linko.status.gameFound") : state.chosen ? t("linko.status.gameIncomplete") : t("linko.status.gameMissing"),
      level: state.files ? "good" : state.chosen ? "warn" : "todo",
      onClick: () => setView("settings"),
    },
    {
      label: t("linko.status.nvidia"),
      value: state.nvidia ? t("linko.status.nvidiaReady") : state.dlss === "off" ? t("linko.status.nvidiaNotNeeded") : t("linko.status.nvidiaMissing"),
      level: state.nvidia ? "good" : state.dlss === "off" ? "good" : "warn",
      onClick: state.nvidia ? toMode : () => setView("settings"),
    },
    ...(state.noDlss || state.amd || state.fsrFrames
      ? [
          {
            label: t("linko.status.amd"),
            value: state.amd
              ? t("linko.status.amdReady")
              : state.fsrFrames && !state.noDlss
                ? t("linko.status.amdForFrames")
                : state.dlss === "off"
                  ? t("linko.status.amdNotNeeded")
                  : t("linko.status.amdMissing"),
            level: (state.amd || (state.dlss === "off" && !state.fsrFrames) ? "good" : "warn") as Level,
            onClick: state.amd ? toMode : () => setView("settings"),
          },
        ]
      : []),
    {
      label: t("linko.status.disk"),
      value:
        state.free == null
          ? t("linko.status.diskUnknown")
          : state.free < state.lowFree
            ? t("linko.status.diskLow", { drive: state.drive, size: formatBytes(state.free) })
            : t("linko.status.diskFree", { drive: state.drive, size: formatBytes(state.free) }),
      level: state.free == null ? "todo" : state.free < state.lowFree ? "warn" : "good",
      onClick: () => setView("settings"),
    },
  ]
  return (
    <section aria-label={t("linko.status.title")}>
      <h2 className="px-2 pb-1 text-caption font-semibold tracking-[0.01em] text-fg-2">{t("linko.status.title")}</h2>
      <ul role="list" className="space-y-0.5">
        {rows.map((row) => (
          <li key={row.label}>
            <button
              type="button"
              onClick={row.onClick}
              className="group flex h-[46px] w-full cursor-pointer items-center gap-3 rounded-md px-2 text-left transition-colors duration-150 hover:bg-fill-1 active:bg-fill-2"
            >
              <span className="grid size-5 shrink-0 place-items-center">
                {row.level === "good" ? (
                  <Check className="size-4 text-ok" strokeWidth={2.25} />
                ) : row.level === "warn" ? (
                  <AlertTriangle className="size-4 text-warn" />
                ) : (
                  <Minus className="size-4 text-fg-4" />
                )}
              </span>
              <span className="min-w-0 flex-1">
                <span className="block truncate text-body font-medium text-fg/90">{row.label}</span>
                <span className={cn("block truncate text-caption", row.level === "warn" ? "text-warn" : "text-fg-3")}>{row.value}</span>
              </span>
            </button>
          </li>
        ))}
      </ul>
    </section>
  )
}

function NavItem({ icon, label, active, onClick }: { icon: React.ReactNode; label: string; active: boolean; onClick(): void }) {
  return (
    <button
      type="button"
      onClick={onClick}
      aria-current={active ? "page" : undefined}
      className={cn(
        "flex h-8 w-full cursor-pointer items-center gap-3 rounded-md px-2 text-body font-medium transition-colors duration-150 [&_svg]:size-4",
        active ? "picked text-fg [&_svg]:text-accent-fg" : "text-fg-2 hover:bg-fill-2 hover:text-fg active:bg-fill-3 [&_svg]:text-fg-3",
      )}
    >
      {icon}
      {label}
    </button>
  )
}

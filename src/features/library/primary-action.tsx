import { Download, ExternalLink, Hourglass, MessageCircle, Play, RefreshCw, Square, Wrench } from "lucide-react"
import { useEffect, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Spinner } from "@/components/ui/spinner"
import { formatList, t, Trans, useT } from "@/i18n"
import { shortCommit, shortStage } from "@/lib/format"
import { openUrl } from "@/lib/api"
import { MURCHAT_URL } from "@/lib/links"
import { allProjects, run, useAlias, useJob, useStore } from "@/lib/store"
import { useShallow } from "zustand/react/shallow"
import type { ModsView, PlayNext, Project, Snapshot } from "@/lib/types"
import { requestInstall } from "@/features/dialogs/trust-dialog"
import { loadInputPrefs } from "@/lib/pad-check"
import { recommendOnFirstPlay } from "@/lib/auto-recommended"
import { oldRtx50Driver } from "@/lib/nv-driver"
import { UpdateButton } from "./update-button"
import { LAST_SERVER_NAME } from "@/features/dialogs/servers-dialog"

export type ActionState =
  | { kind: "busy"; label: string }
  /** `other`: the name of the project the job is for; null when it isn't one in the list. */
  | { kind: "waiting"; other: string | null }
  | { kind: "setup"; reason: string }
  /** The online launcher plays with a MurCHAT account only: `state` is MurCHAT's link (off, waiting, asking, not_signed_in, revoked, denied). */
  | { kind: "signin"; state: string }
  | { kind: "install" }
  | { kind: "update" }
  | { kind: "play" }
  | { kind: "stop" }
  | { kind: "nothing" }

/** What the main button does for `p` now: never off without a way forward. Texts are in the current language. */
export function actionState(p: Project, snap: Snapshot, name: (p: Project) => string): ActionState {
  const job = snap.job
  if (p.build_job?.running) return { kind: "busy", label: shortStage(p.build_job.stage_kind, p.build_job.stage) }
  // While the game runs, the main button stops it, as Steam does. "Playing" is the stage a game run sets.
  if (job.running && job.repo === p.repo && job.stoppable && job.stage_kind === "playing") return { kind: "stop" }
  if (job.running && job.repo === p.repo) return { kind: "busy", label: shortStage(job.stage_kind, job.stage) }
  if (job.running) {
    const other = job.repo ? allProjects(snap).find((q) => q.repo === job.repo) : undefined
    return { kind: "waiting", other: other ? name(other) : null }
  }
  const needsTools = !p.installed && p.kind === "git" && !!snap.tools && !snap.tools.ready
  const needsFiles = !p.standalone && !snap.files.ok
  if (!p.installed) {
    if (needsTools) return { kind: "setup", reason: t("library.action.needsTools", { tools: formatList(snap.tools?.missing ?? []) }) }
    return p.kind === "git" || p.kind === "release" ? { kind: "install" } : { kind: "nothing" }
  }
  if (p.update) return { kind: "update" }
  if (snap.active_builds > 0) return { kind: "waiting", other: null }
  if (!p.runnable) return { kind: "nothing" }
  if (needsFiles) return { kind: "setup", reason: t("library.action.needsFiles") }
  // The online launcher (edition `mp`) plays with a MurCHAT account only (the owner's word of 19 Dec 2026).
  if (p.kind === "release" && snap.brand.edition === "mp" && !snap.murchat?.signed_in) {
    return { kind: "signin", state: snap.murchat?.state ?? "off" }
  }
  return { kind: "play" }
}

/**
 * "Sign in with MurCHAT": the link is asked for (MurCHAT then asks the player once to allow the
 * launcher). With no MurCHAT app running here, the window to sign in through the browser opens.
 */
export async function signIn() {
  await run({ type: "murchat", what: "connect" })
  await useStore.getState().refresh()
  // The MurCHAT app answers within a moment when it runs; `waiting` is a PC without it running.
  for (let i = 0; i < 6; i++) {
    const state = useStore.getState().snap?.murchat?.state
    if (state && state !== "waiting" && state !== "off") return
    await new Promise((r) => setTimeout(r, 250))
    await useStore.getState().refresh()
  }
  // Opened from the first-run window, it goes back there when closed (the live walk of 22 Dec
  // 2026: the new player was left on the main page instead).
  const back = useStore.getState().dialog?.kind === "first_run"
  if (!useStore.getState().snap?.murchat?.signed_in) useStore.getState().open({ kind: "murchat_sign_in", back })
}

/** Whether this run of the launcher said already that the RTX 50's driver is too old. */
let oldDriverSaid = false
/** Whether this run of the launcher said already that the game's version is not the build's. */
let versionSaid = false

/** The build whose long first start the player was told of before Play, in this run of the launcher. */
let coldSaid = ""

/**
 * Play: first the question how the player plays (gamepad or keyboard), unless they chose
 * not to be asked; their earlier answer is then already in the build's F10 menu file.
 */
export async function startPlay(repo: string, driverSaid = false, coldOk = false) {
  // An RTX 50 on an NVIDIA driver older than 621: said once a run of the launcher, before Play.
  if (!driverSaid && !oldDriverSaid && oldRtx50Driver(useStore.getState().snap?.system)) {
    oldDriverSaid = true
    useStore.getState().open({ kind: "old_driver", repo })
    return
  }
  // A game of another version than the build was checked on: said once a run, before Play, with
  // the version found and the one needed (the owner, 22 Dec 2026).
  const files = useStore.getState().snap?.files
  if (!versionSaid && files?.version && !files.version_ok) {
    versionSaid = true
    useStore.getState().open({ kind: "game_version", repo })
    return
  }
  // A build's first start on this PC prepares its shaders for minutes, the picture standing: said
  // before Play, once a build, so the game is not closed as hung (a player of 0.49.0 did).
  const linko = useStore.getState().snap?.linko
  const project = useStore.getState().snap ? allProjects(useStore.getState().snap!).find((p) => p.repo === repo) : undefined
  if (!coldOk && project?.kind === "release" && linko?.cold && coldSaid !== (linko.installed ?? "")) {
    coldSaid = linko.installed ?? ""
    useStore.getState().open({ kind: "cold_start", repo })
    return
  }
  const prefs = loadInputPrefs()
  if (prefs.ask || !prefs.choice) {
    useStore.getState().open({ kind: "input", repo })
    return
  }
  await playNow(repo)
}

/** Play without the question. With online on, LinkoArts build first asks where to play
 * (`servers`): a server, the shared ones, or single player; `picked` once that was answered. */
export async function playNow(repo: string, picked = false) {
  if (!picked) {
    const snap = useStore.getState().snap
    const project = snap ? allProjects(snap).find((p) => p.repo === repo) : undefined
    if (project?.kind === "release") {
      const mods = await run<ModsView>({ type: "mods" })
      if (mods?.multi.enabled) {
        useStore.getState().open({ kind: "servers", repo })
        return
      }
    }
  }
  await recommendOnFirstPlay(repo)
  const next = await run<PlayNext>({ type: "play", repo })
  if (!next) return
  const open = useStore.getState().open
  if (next.next === "presets") open({ kind: "presets", repo, choice: next.choice })
  else if (next.next === "saves") open({ kind: "saves", repo })
  else {
    toast(t("library.action.starting"))
    firstStartOfBuild(repo)
  }
}

/** The LinkoArts build's first start after an update rebuilds the shaders' pipelines: 15 to 25
 * minutes at the menu, with the count across the top (game logs of 11 Dec 2026: players
 * closed the game after 12 and 42 minutes, taking it for a hang). Said once per build, and
 * once per graphics driver: a new driver throws the pipelines away too (a player's logs of
 * 11 Dec: the same build, a newer driver, a second full build closed after 8 minutes). */
export function firstStartOfBuild(repo: string) {
  if (!repo.endsWith("/LinkoArts-build")) return
  const build = useStore.getState().snap?.linko?.installed
  if (!build) return
  const key = "linkoarts.lastStartedBuild"
  const driverKey = "linkoarts.lastStartedDriver"
  const driver = useStore.getState().snap?.system?.gpu_driver ?? null
  let last: string | null = null
  let lastDriver: string | null = null
  try {
    last = localStorage.getItem(key)
    localStorage.setItem(key, build)
    lastDriver = localStorage.getItem(driverKey)
    if (driver) localStorage.setItem(driverKey, driver)
  } catch {
    return
  }
  // (Not when the dialog before Play said it already: launcher/linko.rs `cold_start`.)
  if (last !== build && coldSaid !== build) {
    toast.info(t("library.action.firstStart.title", { build }), {
      description: t("library.action.firstStart.text"),
      duration: 30_000,
    })
  } else if (driver && lastDriver && lastDriver !== driver) {
    toast.info(t("library.action.newDriver.title"), {
      description: t("library.action.newDriver.text"),
      duration: 30_000,
    })
  }
}

export function PrimaryAction({ project: p }: { project: Project }) {
  const t = useT()
  const open = useStore((s) => s.open)
  const alias = useAlias()
  // Worked out in the selector: drawn again only when the button itself would change, not for each snapshot.
  const state = useStore(useShallow((s) => actionState(p, s.snap!, (q) => alias(q).name)))
  switch (state.kind) {
    case "busy":
      return (
        <Button variant="primary" size="lg" aria-busy aria-disabled tabIndex={-1} className="pointer-events-none relative overflow-hidden">
          <span className="absolute inset-0 animate-[busy_1.6s_linear_infinite] bg-[linear-gradient(110deg,transparent_30%,rgb(255_255_255/0.18)_50%,transparent_70%)] bg-[length:200%_100%]" />
          <Spinner className="relative text-on-accent" /> <span className="relative">{state.label}</span>
        </Button>
      )
    case "waiting":
      return (
        <Button variant="primary" size="lg" disabled>
          <Spinner className="text-on-accent" /> {t("library.action.waiting")}
        </Button>
      )
    case "setup":
      return (
        <Button variant="primary" size="lg" onClick={() => open({ kind: "setup", repo: p.repo })}>
          <Wrench /> {t("library.action.setUp")}
        </Button>
      )
    case "signin":
      return (
        <Button variant="primary" size="lg" onClick={() => void signIn()}>
          <MessageCircle /> {t("library.action.signIn")}
        </Button>
      )
    case "install":
      return (
        <Button variant="primary" size="lg" onClick={() => requestInstall(p)}>
          <Download /> {t("library.action.install")}
        </Button>
      )
    case "update":
      return (
        <UpdateButton repo={p.repo} variant="primary" size="lg">
          <RefreshCw /> {t("library.action.update")}
        </UpdateButton>
      )
    case "play":
      return (
        <Button variant="primary" size="lg" onClick={() => void startPlay(p.repo)}>
          <Play className="fill-current" /> {t("library.action.play")}
        </Button>
      )
    case "stop":
      return (
        <Button variant="danger" size="lg" onClick={() => void run({ type: "stop" })}>
          <Square /> {t("library.action.stop")}
        </Button>
      )
    case "nothing":
      return (
        <Button variant="secondary" size="lg" disabled>
          {t("library.action.built")}
        </Button>
      )
  }
}

/** One quiet line under the main button: what it will do, or what it waits for. */
/**
 * Under Play, large, while the installed build has not reached the world on this PC
 * (launcher/linko.rs `cold_start`): its first start prepares the shaders for minutes, the picture
 * standing. Before Play and while the game runs, so the game is not closed as hung.
 */
export function ColdStartNote({ project: p }: { project: Project }) {
  const t = useT()
  const cold = useStore((s) => p.kind === "release" && p.installed && !!s.snap?.linko.cold)
  const build = useStore((s) => s.snap?.linko.installed ?? "")
  const running = useStore((s) => !!s.snap && s.snap.job.running && s.snap.job.repo === p.repo && s.snap.job.stage_kind === "playing")
  // How much of the game's shader queue is made while it runs (launcher/linko.rs PipelineBuild): also after a new driver, when the build is warm.
  const pipelines = useStore(useShallow((s) => (s.snap?.job.repo === p.repo ? (s.snap?.job.pipelines ?? null) : null)))
  const building = !!pipelines && !pipelines.done
  if (!cold && !building) return null
  return (
    <div role="status" className="mt-4 flex max-w-[640px] items-start gap-3 rounded-lg border border-warn/40 bg-warn/10 px-4 py-3">
      <Hourglass className="mt-0.5 size-5 shrink-0 text-warn" />
      <div className="min-w-0 space-y-1">
        <p className="text-body font-semibold text-fg">{running || building ? t("library.action.cold.running") : t("library.action.cold.title", { build })}</p>
        <p className="text-secondary text-fg-2">{t("library.action.cold.text")}</p>
        {pipelines && (
          <div className="space-y-1 pt-1">
            <div
              role="progressbar"
              aria-valuemin={0}
              aria-valuemax={100}
              aria-valuenow={pipelines.percent}
              aria-label={t("library.action.cold.progressLabel")}
              className="h-2 w-full overflow-hidden rounded-full bg-fill-3"
            >
              <div className="h-full rounded-full bg-accent transition-[width] duration-700" style={{ width: `${pipelines.percent}%` }} />
            </div>
            <p className="text-caption text-fg-3 tabular-nums">
              {pipelines.done
                ? t("library.action.cold.progressDone")
                : t("library.action.cold.progress", { percent: String(pipelines.percent), left: pipelines.queued.toLocaleString(), all: pipelines.peak.toLocaleString() })}
            </p>
          </div>
        )}
      </div>
    </div>
  )
}

export function ActionNote({ project: p }: { project: Project }) {
  const t = useT()
  const job = useJob()!
  const setTab = useStore((s) => s.setTab)
  const alias = useAlias()
  const state = useStore(useShallow((s) => actionState(p, s.snap!, (q) => alias(q).name)))
  const link = (label: React.ReactNode, onClick: () => void) => (
    <button type="button" onClick={onClick} className="cursor-pointer font-medium text-fg-2 underline-offset-2 hover:text-fg hover:underline">
      {label}
    </button>
  )
  let text: React.ReactNode
  switch (state.kind) {
    case "busy":
      text = <>{p.build_job?.stage ?? job.stage} · {link(t("library.note.viewLog"), () => setTab("activity"))}</>
      break
    case "waiting":
      text = state.other ? t("library.note.waitingFor", { name: state.other }) : t("library.note.waitingForJob")
      break
    case "setup":
      text = state.reason
      break
    case "signin":
      text = (
        <>
          {t(`library.note.signIn.${["waiting", "asking", "not_signed_in"].includes(state.state) ? state.state : "off"}` as never)}
          {state.state === "waiting" && <> · {link(<span className="inline-flex items-center gap-1"><ExternalLink className="size-3.5" /> {t("library.note.signIn.get")}</span>, () => void openUrl(MURCHAT_URL))}</>}
        </>
      )
      break
    case "install":
      text = p.kind === "release" ? t("linko.own.installNote") : t("library.note.install")
      break
    case "update":
      text = <Trans k="library.note.update" tags={{ link: (label) => link(label, () => void startPlay(p.repo)) }} />
      break
    case "play":
      text =
        (p.build_job ?? (job.repo === p.repo ? job : null))?.failed ? (
          <>
            {p.build_job?.stage ?? job.stage} · {link(t("library.fix"), () => void run({ type: "fix", repo: p.repo }))} · {link(t("library.note.viewLog"), () => setTab("activity"))}
          </>
        ) : p.activity ? (
          [p.activity.updated_ago, p.activity.last_run ? t("library.note.lastPlayed", { time: p.activity.last_run }) : p.activity.pending].filter(Boolean).join(" · ")
        ) : p.standalone ? (
          t("library.note.standalone")
        ) : p.kind === "release" ? (
          t("linko.own.playNote")
        ) : (
          t("library.note.play")
        )
      break
    case "stop":
      text = (
        <>
          {t("library.note.stop")} · {link(t("library.note.viewLog"), () => setTab("activity"))}
          {p.kind === "release" && <span className="mt-1 block text-fg-2">{t("linko.own.pressEnter")}</span>}
        </>
      )
      break
    case "nothing":
      text = t("library.note.nothing")
      break
  }
  // Going back to the build before the last update: offered next to the update and play notes.
  const restore =
    p.previous_build !== null && (state.kind === "update" || state.kind === "play") ? (
      <p className="text-caption text-fg-3">
        {link(
          p.previous_build ? t("library.note.restoreCommit", { commit: shortCommit(p.previous_build)! }) : t("library.note.restore"),
          () => void run({ type: "rollback", repo: p.repo }),
        )}
      </p>
    ) : null
  return (
    <>
      <p className="text-body text-fg-3">{text}</p>
      {restore}
    </>
  )
}

/** Under Play in the online launcher with online on: the server Play goes to (the one picked last,
 * never picked the RP), and the way to change it: Play does not ask (the owner, 22 Dec 2026). */
export function ServerNote({ project: p }: { project: Project }) {
  const t = useT()
  const shown = useStore((s) => s.snap?.brand.edition === "mp" && !!s.snap?.linko.online)
  const open = useStore((s) => s.open)
  // Never picked in this window: the online mod's own server (0.8.45's last pick), else the RP.
  const [modServer, setModServer] = useState<string | null>(null)
  useEffect(() => {
    if (shown && !localStorage.getItem(LAST_SERVER_NAME)) void run<ModsView>({ type: "mods" }).then((m) => setModServer(m?.multi.server ?? ""))
  }, [shown])
  if (!shown || p.kind !== "release") return null
  const name = localStorage.getItem(LAST_SERVER_NAME) ?? serverName(modServer)
  return (
    <p className="text-secondary text-fg-3">
      {t("library.note.server", { name })}
      {" · "}
      <button type="button" onClick={() => open({ kind: "servers", repo: p.repo, pick: true })} className="cursor-pointer font-medium text-fg-2 underline-offset-2 hover:text-fg hover:underline">
        {t("library.note.changeServer")}
      </button>
    </p>
  )
}

/** A server's name from its address, for the line under Play: ours by name, another as it is. */
function serverName(address: string | null): string {
  if (!address || address.includes("/linkoarts/rp")) return "LinkoArts RP"
  if (address.includes("/linkoarts/online")) return t("library.note.officialServer")
  return address
}

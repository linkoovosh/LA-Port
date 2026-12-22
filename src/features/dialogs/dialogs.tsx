import { AlertTriangle, Check, CheckCircle2, Download, ExternalLink, FileArchive, FolderOpen, Link2, Plus, Search, Star, Trash2 } from "lucide-react"
import { useEffect, useRef, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { Segmented } from "@/components/ui/segmented"
import { Spinner } from "@/components/ui/spinner"
import { firstStartOfBuild, playNow, signIn, startPlay } from "@/features/library/primary-action"
import { ResponsibilityDialog } from "@/features/shared/responsibility"
import { formatBytes, formatList, useT } from "@/i18n"
import { openUrl, pickFile, pickFolder, saveFile } from "@/lib/api"
import { mainGpu } from "@/lib/compat"
import { MURCHAT_URL, NVIDIA_DRIVERS_URL } from "@/lib/links"
import { oldRtx50Driver } from "@/lib/nv-driver"
import { allProjects, run, useAlias, useStore } from "@/lib/store"
import type { PlayChoice, PlayNext, SaveOption, SavesList } from "@/lib/types"
import { cn } from "@/lib/utils"
import { CrashDialog } from "./crash-dialog"
import { InputDialog, PadCheckDialog } from "./input-dialog"
import { NoticeDialog } from "./notice-dialog"
import { ServersDialog } from "./servers-dialog"
import { requestInstall, TrustDialog } from "./trust-dialog"
import { TutorialDialog } from "./tutorial-dialog"

/** Every dialog, opened from the store or by the launcher itself (a failed import, a move). */
export function Dialogs() {
  const dialog = useStore((s) => s.dialog)
  const open = useStore((s) => s.open)
  const ready = useStore((s) => s.snap !== null)
  const close = () => open(null)
  if (!ready) return null
  return (
    <>
      <ImportDialog open={dialog?.kind === "import"} onClose={close} />
      {dialog?.kind === "uninstall" && <UninstallDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "setup" && <SetupDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "first_run" && <FirstRunDialog onClose={close} />}
      {dialog?.kind === "old_driver" && <OldDriverDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "game_version" && <GameVersionDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "murchat_missing" && <MurchatMissingDialog onClose={close} />}
      {dialog?.kind === "cold_start" && <ColdStartDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "trust" && <TrustDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "saves" && <SavesDialog repo={dialog.repo} onClose={close} />}
      {dialog?.kind === "presets" && <PresetsDialog repo={dialog.repo} choice={dialog.choice} onClose={close} />}
      {dialog?.kind === "input" && <InputDialog onClose={close} onPlay={() => void playNow(dialog.repo)} />}
      {dialog?.kind === "servers" && <ServersDialog pick={dialog.pick} onClose={close} onPlay={() => void playNow(dialog.repo, true)} />}
      {dialog?.kind === "pad_check" && <PadCheckDialog onClose={close} />}
      <MoveDialog />
      <ImportErrorDialog />
      <CrashDialog />
      <PendingRemoval />
      <TutorialDialog />
      <NoticeDialog />
    </>
  )
}

function ImportDialog({ open, onClose }: { open: boolean; onClose(): void }) {
  const t = useT()
  const busy = useStore((s) => s.snap!.job.running)
  const [mode, setMode] = useState<"link" | "zip">("link")
  const [link, setLink] = useState("")
  const [error, setError] = useState<string | null>(null)
  useEffect(() => {
    if (open) {
      setLink("")
      setError(null)
    }
  }, [open])
  const acknowledged = useStore((s) => s.snap!.settings.acknowledged)
  const [askImport, setAskImport] = useState(false)
  const add = async () => {
    try {
      const { act } = await import("@/lib/api")
      await act({ type: "add_repo_link", link })
      toast.success(t("dialogs.import.added"))
      onClose()
    } catch (e) {
      setError(String(e))
    }
  }
  // The first repo import asks the player to take responsibility; later ones go straight through.
  const submit = () => (acknowledged.includes("import-repo") ? void add() : setAskImport(true))
  const [zipPath, setZipPath] = useState<string | null>(null)
  const importZip = (path: string) => {
    void run({ type: "import_build_zip", path })
    onClose()
  }
  return (
    <>
    <Dialog
      open={open}
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.import.title")}
      description={t("dialogs.import.description")}
      footer={
        mode === "link" ? (
          <>
            <Button variant="primary" disabled={!link.trim()} onClick={submit}><Plus /> {t("dialogs.import.add")}</Button>
            <Button variant="ghost" onClick={onClose}>{t("common.cancel")}</Button>
          </>
        ) : (
          <>
            <Button
              variant="primary"
              disabled={busy}
              onClick={async () => {
                const path = await pickFile(t("dialogs.import.pickZip"), [{ name: t("dialogs.import.zip"), extensions: ["zip"] }])
                if (!path) return
                // A ZIP holds a program that runs on this PC, so it gets the same warning as a repo.
                if (acknowledged.includes("import-repo")) importZip(path)
                else {
                  setZipPath(path)
                  setAskImport(true)
                }
              }}
            >
              <FileArchive /> {t("dialogs.import.chooseZip")}
            </Button>
            <Button variant="ghost" onClick={onClose}>{t("common.cancel")}</Button>
          </>
        )
      }
    >
      <Segmented
        label={t("dialogs.import.what")}
        className="flex w-full"
        value={mode}
        options={[{ value: "link", label: t("dialogs.import.link") }, { value: "zip", label: t("dialogs.import.zip") }] as const}
        onChange={(v) => setMode(v)}
      />
      {mode === "link" ? (
        <div className="mt-5 space-y-2">
          <label className="relative block">
            <Link2 className="pointer-events-none absolute top-1/2 left-3 size-4 -translate-y-1/2 text-fg-4" />
            <Input
              autoFocus
              value={link}
              onChange={(e) => {
                setLink(e.target.value)
                setError(null)
              }}
              onKeyDown={(e) => e.key === "Enter" && link.trim() && submit()}
              // i18n-ignore: an example address
              placeholder="https://github.com/owner/project"
              aria-label={t("dialogs.import.link")}
              className="h-10 pl-9"
            />
          </label>
          {error && <p className="text-secondary text-bad">{error}</p>}
          <p className="text-caption text-fg-3">{t("dialogs.import.hosts")}</p>
        </div>
      ) : (
        <p className="mt-5 text-body text-fg-2">{t("dialogs.import.zipHint")}</p>
      )}
      <div className="mt-5 flex items-start gap-3 rounded-lg border border-warn/20 bg-warn/8 px-3.5 py-3">
        <AlertTriangle className="mt-0.5 size-4 shrink-0 text-warn" />
        <p className="text-secondary text-fg-2">{t("dialogs.import.trust")}</p>
      </div>
    </Dialog>
    <ResponsibilityDialog
      open={askImport}
      onOpenChange={(open) => {
        setAskImport(open)
        if (!open) setZipPath(null)
      }}
      id="import-repo"
      onAccept={() => {
        const pending = zipPath
        setZipPath(null)
        if (pending) importZip(pending)
        else void add()
      }}
    />
    </>
  )
}

function UninstallDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const snap = useStore((s) => s.snap)!
  const alias = useAlias()
  const setPendingRemoval = useStore((s) => s.setPendingRemoval)
  const p = allProjects(snap).find((q) => q.repo === repo)
  // Its files go (when the launcher installed them), and a build the player added leaves the library
  // once they are gone; LinkoArts build is never deleted here, only reinstalled.
  const files = !!p && p.installed && p.kind !== "local"
  const remove = () => {
    if (files) {
      if (p?.custom) setPendingRemoval(repo)
      void run({ type: "uninstall", repo })
    } else {
      void run({ type: "remove_custom", repo }, t("library.menu.removed"))
    }
    onClose()
  }
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={p ? t("dialogs.uninstall.title", { name: alias(p).name }) : t("dialogs.uninstall.titleUnknown")}
      description={p?.custom ? t("dialogs.uninstall.descriptionAdded") : t("dialogs.uninstall.description")}
      footer={
        <>
          <Button variant="danger-solid" onClick={remove}><Trash2 /> {t("dialogs.uninstall.delete")}</Button>
          <Button variant="ghost" onClick={onClose}>{t("common.cancel")}</Button>
        </>
      }
    />
  )
}

/** A deleted build the player had added: out of the library once its files are gone (or kept, when that failed). */
function PendingRemoval() {
  const repo = useStore((s) => s.pendingRemoval)
  const setPendingRemoval = useStore((s) => s.setPendingRemoval)
  const project = useStore((s) => (repo && s.snap ? (allProjects(s.snap).find((p) => p.repo === repo) ?? null) : null))
  const job = useStore((s) => s.snap?.job ?? null)
  // The uninstall starts a moment after the press: nothing is decided before it was seen running,
  // unless the files are already gone.
  const seenRunning = useRef(false)
  useEffect(() => {
    if (!repo) {
      seenRunning.current = false
      return
    }
    if (!project) return setPendingRemoval(null)
    const running = !!project.build_job?.running || (!!job?.running && job.repo === repo)
    if (running) {
      seenRunning.current = true
      return
    }
    if (!project.installed) void run({ type: "remove_custom", repo })
    else if (!seenRunning.current) return
    setPendingRemoval(null)
  }, [repo, project, job, setPendingRemoval])
  return null
}

function MoveDialog() {
  const t = useT()
  const pending = useStore((s) => s.snap!.pending_move)
  if (!pending) return null
  const answer = (a: "move" | "keep" | "cancel") => void run({ type: "confirm_move", answer: a })
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && answer("cancel")}
      title={t("dialogs.move.title")}
      description={t("dialogs.move.description")}
      footer={
        <>
          <Button variant="primary" onClick={() => answer("move")}>{t("dialogs.move.move")}</Button>
          <Button onClick={() => answer("keep")}>{t("dialogs.move.keep")}</Button>
          <Button variant="ghost" onClick={() => answer("cancel")}>{t("common.cancel")}</Button>
        </>
      }
    >
      <dl className="space-y-2 rounded-lg border border-line bg-fill-1 p-3 font-mono text-caption">
        <div className="flex gap-3"><dt className="w-10 text-fg-3">{t("dialogs.move.from")}</dt><dd className="break-all text-fg-2">{pending[0]}</dd></div>
        <div className="flex gap-3"><dt className="w-10 text-fg-3">{t("dialogs.move.to")}</dt><dd className="break-all text-fg">{pending[1]}</dd></div>
      </dl>
    </Dialog>
  )
}

function ImportErrorDialog() {
  const t = useT()
  const error = useStore((s) => s.snap!.job.import_error)
  if (!error) return null
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && void run({ type: "dismiss_import_error" })}
      title={t("dialogs.importError")}
      description={error}
      footer={<Button variant="primary" onClick={() => void run({ type: "dismiss_import_error" })}>{t("common.ok")}</Button>}
    />
  )
}

/** Everything a project needs before Install or Play, each with its fix, in order. */
/** The game files found: with their version, and said plainly when the build was not checked on it. */
function filesFound(t: ReturnType<typeof useT>, files: { version: string | null; version_ok: boolean; tested: string }) {
  if (!files.version) return t("dialogs.setup.files.found")
  if (files.version_ok) return t("dialogs.setup.files.foundVersion", { version: files.version })
  return t("dialogs.setup.files.wrongVersion", { version: files.version, tested: files.tested })
}

function SetupDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const snap = useStore((s) => s.snap)!
  const alias = useAlias()
  const p = allProjects(snap).find((q) => q.repo === repo)
  if (!p) return null
  const tools = snap.tools
  const toolsBusy = snap.job.running && !snap.job.repo
  // Only a build added from a Git link is built here; LinkoArts build comes ready-made.
  const needTools = !p.installed && p.kind === "git"
  const needFiles = !p.standalone
  const toolsOk = !needTools || !!tools?.ready
  const filesOk = !needFiles || snap.files.ok
  const ready = toolsOk && filesOk
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      eyebrow={alias(p).name}
      title={p.installed ? t("dialogs.setup.titlePlay") : t("dialogs.setup.titleInstall")}
      description={ready ? t("dialogs.setup.ready") : t("dialogs.setup.needed")}
      footer={
        <>
          <Button
            variant="primary"
            disabled={!ready || snap.job.running}
            onClick={() => {
              onClose()
              if (p.installed) void startPlay(p.repo)
              else requestInstall(p)
            }}
          >
            {p.installed ? t("common.play") : t("common.install")}
          </Button>
          <Button variant="ghost" onClick={onClose}>{ready ? t("dialogs.setup.notNow") : t("common.later")}</Button>
        </>
      }
    >
      <ol className="space-y-2">
        {needTools && (
          <Step
            n={1}
            done={toolsOk}
            title={t("dialogs.setup.tools.title")}
            detail={!tools ? t("dialogs.setup.tools.checking") : tools.ready ? t("dialogs.setup.tools.ready") : toolsBusy ? snap.job.stage : t("dialogs.setup.tools.missing", { tools: formatList(tools.missing) })}
          >
            {tools && !tools.ready && (
              <Button size="sm" disabled={snap.job.running} onClick={() => void run({ type: "install_tools" })}>
                {toolsBusy ? <Spinner className="text-on-accent" /> : <Download />} {toolsBusy ? t("dialogs.setup.tools.installing") : t("common.install")}
              </Button>
            )}
          </Step>
        )}
        {needFiles && (
          <Step
            n={needTools ? 2 : 1}
            done={filesOk}
            title={t("dialogs.setup.files.title")}
            detail={snap.files.ok ? filesFound(t, snap.files) : snap.files.unplugged ? t("dialogs.setup.files.unplugged") : snap.files.find_error ?? (snap.files.chosen ? t("dialogs.setup.files.missing", { files: formatList(snap.files.missing) }) : t("dialogs.setup.files.hint"))}
          >
            {!filesOk && (
              <>
                <Button size="sm" variant="ghost" onClick={() => void run({ type: snap.files.searching ? "cancel_find_game_files" : "find_game_files" })}>
                  {snap.files.searching ? <><Spinner /> {t("common.cancel")}</> : <><Search /> {t("common.find")}</>}
                </Button>
                <Button size="sm" onClick={async () => { const d = await pickFolder(t("dialogs.setup.files.pick")); if (d) void run({ type: "set_game_dir", path: d }) }}>
                  <FolderOpen /> {t("common.choose")}
                </Button>
              </>
            )}
          </Step>
        )}
      </ol>
    </Dialog>
  )
}

/** An RTX 50 on an NVIDIA driver older than 621, before Play (once a run): the game hangs with it. */
/**
 * Before a build's first start on this PC (launcher/linko.rs `cold_start`): the game prepares its
 * shaders for minutes with the picture standing. Said before the game covers the window, where a
 * note would not be seen: a player of 0.49.0 closed the game after a minute of it (19 Dec 2026).
 */
function ColdStartDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const build = useStore((s) => s.snap?.linko.installed ?? "")
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.coldStart.title", { build })}
      description={t("dialogs.coldStart.text")}
      footer={
        <>
          <Button variant="ghost" onClick={onClose}>
            {t("dialogs.coldStart.later")}
          </Button>
          <Button
            variant="primary"
            onClick={() => {
              onClose()
              void startPlay(repo, true, true)
            }}
          >
            {t("dialogs.coldStart.play")}
          </Button>
        </>
      }
    />
  )
}

/** «Sign in with MurCHAT» while MurCHAT does not answer on this PC: open it, or get it from its
 * site. Closes by itself once MurCHAT answers (it asks the player, or the link is on). */
function MurchatMissingDialog({ onClose }: { onClose(): void }) {
  const t = useT()
  const state = useStore((s) => s.snap?.murchat?.state ?? "off")
  const [absent, setAbsent] = useState(false)
  useEffect(() => {
    if (state === "asking" || state === "on" || state === "not_signed_in") onClose()
  }, [state, onClose])
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.murchatMissing.title")}
      className="w-[min(600px,calc(100vw-48px))]"
      description={t("dialogs.murchatMissing.text")}
      footer={
        <>
          <Button
            variant="primary"
            onClick={async () => {
              const r = await run<{ opened: boolean }>({ type: "open_murchat" })
              setAbsent(r?.opened === false)
            }}
          >
            <ExternalLink /> {t("dialogs.murchatMissing.open")}
          </Button>
          <Button variant="secondary" onClick={() => void openUrl(MURCHAT_URL)}>
            <Download /> {t("dialogs.murchatMissing.download")}
          </Button>
        </>
      }
    >
      <div className="flex items-center gap-3 rounded-lg border border-line bg-fill-1 px-3 py-2">
        {absent ? <AlertTriangle className="size-4 shrink-0 text-warn" /> : <Spinner />}
        <p className="min-w-0 flex-1 text-secondary text-fg-2">{absent ? t("dialogs.murchatMissing.absent") : t("dialogs.murchatMissing.waiting")}</p>
      </div>
    </Dialog>
  )
}

/** The game's version is not the one the build was checked on: which was found, which is needed. */
function GameVersionDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const files = useStore((s) => s.snap?.files)
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.gameVersion.title")}
      description={t("dialogs.gameVersion.text", { found: files?.version ?? "?", needed: files?.tested ?? "" })}
      footer={
        <>
          <Button
            variant="primary"
            onClick={async () => {
              const dir = await pickFolder(t("dialogs.setup.files.pick"))
              if (dir) await run({ type: "set_game_dir", path: dir })
              onClose()
            }}
          >
            <FolderOpen /> {t("dialogs.gameVersion.choose")}
          </Button>
          <Button
            variant="ghost"
            onClick={() => {
              onClose()
              void startPlay(repo, true)
            }}
          >
            {t("dialogs.oldDriver.playAnyway")}
          </Button>
        </>
      }
    />
  )
}

function OldDriverDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const version = useStore((s) => oldRtx50Driver(s.snap?.system)?.version ?? "")
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.oldDriver.title")}
      description={t("dialogs.oldDriver.text", { version })}
      footer={
        <>
          <Button variant="primary" onClick={() => void openUrl(NVIDIA_DRIVERS_URL)}>
            <ExternalLink /> {t("dialogs.oldDriver.download")}
          </Button>
          <Button
            variant="ghost"
            onClick={() => {
              onClose()
              void startPlay(repo, true)
            }}
          >
            {t("dialogs.oldDriver.playAnyway")}
          </Button>
        </>
      }
    />
  )
}

/** Where the first-run screen keeps that the player saw it through (or played from it). */
export const FIRST_RUN_DONE = "linko.firstRun.v1"

/**
 * A new player's first start (launcher/first_run.rs): the game's folder is the one thing to give,
 * and everything else comes by itself, each step with where it stands. MurCHAT is offered, not
 * asked for: the official server lets players in without an account.
 */
function FirstRunDialog({ onClose }: { onClose(): void }) {
  const [signInAsked, setSignInAsked] = useState(false)
  const t = useT()
  const snap = useStore((s) => s.snap)!
  const p = allProjects(snap).find((q) => q.kind === "release")
  const r = snap.linko.ready
  const working = (what: string) => r.state === "working" && r.what === what
  const failedAt = (what: string) => r.state === "failed" && r.what === what
  const progress = r.total > 0 ? t("dialogs.firstRun.progress", { got: formatBytes(r.got), total: formatBytes(r.total) }) : ""
  const nvidia = (mainGpu(snap.system)?.vendor ?? "NVIDIA") === "NVIDIA"
  const upscalerOff = snap.linko.mode.dlss === "off"
  const filesReady = upscalerOff || (nvidia ? snap.linko.nvidia_ready : snap.linko.amd_ready)
  const passDone = r.state === "ready"
  // The single-player launcher has no online and no RP pack: those steps and the MurCHAT hint are the RP/MP launcher's.
  // (A single-player launcher that keeps the online part has them.)
  const sp = !(snap.brand.online ?? snap.brand.edition !== "sp")
  // The online launcher plays with a MurCHAT account only: signing in is a step of its own, second.
  const mp = snap.brand.edition === "mp"
  const mur = snap.murchat
  const signedIn = mur?.state === "on" && !!mur.me
  const murState = ["waiting", "asking", "not_signed_in"].includes(mur?.state ?? "") ? mur!.state : "off"
  // «Войти» pressed while MurCHAT does not answer on this PC: said plainly what to do, and the
  // launcher waits for it (a new player of 22 Dec 2026 pressed it and saw nothing change).
  const noMurchat = signInAsked && murState === "waiting"
  const signInStep = {
    done: signedIn,
    busy: mur?.state === "asking" || noMurchat,
    title: t("dialogs.firstRun.murchatSignIn.title"),
    detail: signedIn
      ? t("dialogs.firstRun.murchatSignIn.done", { name: `${mur!.me!.name}#${mur!.me!.tag}` })
      : noMurchat
        ? t("library.note.signIn.notRunning")
        : t(`library.note.signIn.${murState}` as never),
    extra: !signedIn && (
      <>
        {murState === "waiting" && (
          <Button size="sm" variant="ghost" onClick={() => void openUrl(MURCHAT_URL)}>
            <ExternalLink /> {t("library.note.signIn.get")}
          </Button>
        )}
        <Button
          size="sm"
          onClick={() => {
            setSignInAsked(true)
            void signIn()
          }}
        >
          {t("library.action.signIn")}
        </Button>
      </>
    ),
  }
  const every: { done: boolean; busy: boolean; title: string; detail: string; extra?: React.ReactNode; online?: boolean; optional?: boolean }[] = [
    {
      done: snap.files.ok,
      busy: snap.files.searching,
      title: t("dialogs.firstRun.game.title"),
      detail: snap.files.ok
        ? filesFound(t, snap.files)
        : snap.files.unplugged
          ? t("dialogs.setup.files.unplugged")
          : (snap.files.find_error ?? (snap.files.chosen ? t("dialogs.setup.files.missing", { files: formatList(snap.files.missing) }) : t("dialogs.firstRun.game.hint"))),
      extra: !snap.files.ok && (
        <>
          <Button size="sm" variant="ghost" onClick={() => void run({ type: snap.files.searching ? "cancel_find_game_files" : "find_game_files" })}>
            {snap.files.searching ? <><Spinner /> {t("common.cancel")}</> : <><Search /> {t("common.find")}</>}
          </Button>
          <Button size="sm" onClick={async () => { const d = await pickFolder(t("dialogs.setup.files.pick")); if (d) void run({ type: "set_game_dir", path: d }) }}>
            <FolderOpen /> {t("dialogs.firstRun.game.pick")}
          </Button>
        </>
      ),
    },
    {
      done: !!snap.linko.installed,
      busy: working("build"),
      title: t("dialogs.firstRun.build.title"),
      detail: snap.linko.installed
        ? (snap.linko.installed ?? "")
        : failedAt("build")
          ? r.error
          : working("build")
            ? snap.job.running
              ? snap.job.stage
              : t("dialogs.firstRun.downloading")
            : t("dialogs.firstRun.waiting"),
    },
    {
      done: snap.linko.defaults_ready,
      busy: working("mod"),
      title: t(sp ? "dialogs.firstRun.mods.titleSp" : "dialogs.firstRun.mods.title"),
      detail: snap.linko.defaults_ready
        ? t("dialogs.firstRun.mods.done")
        : failedAt("mod")
          ? r.error
          : working("mod")
            ? [r.name, progress].filter(Boolean).join(" · ")
            : t("dialogs.firstRun.waiting"),
    },
    {
      online: true,
      done: snap.linko.online,
      busy: false,
      title: t("dialogs.firstRun.online.title"),
      detail: snap.linko.online ? t("dialogs.firstRun.online.done") : t("dialogs.firstRun.online.after"),
    },
    {
      online: true,
      // The server's pack holds Play: without it the server lets no one in (the owner, 22 Dec
      // 2026). The card's files below do not: Play waits for the pass to finish and takes them.
      done: snap.linko.online && (passDone || r.what === "nvidia" || r.what === "amd"),
      busy: working("pack"),
      title: t("dialogs.firstRun.pack.title"),
      detail: failedAt("pack") ? r.error : working("pack") ? [r.name, progress].filter(Boolean).join(" · ") : snap.linko.online && passDone ? t("dialogs.firstRun.pack.done") : t("dialogs.firstRun.waiting"),
    },
    {
      optional: true,
      done: filesReady,
      busy: working("nvidia") || working("amd"),
      title: nvidia ? t("dialogs.firstRun.nvidia") : t("dialogs.firstRun.amd"),
      detail: filesReady
        ? t("dialogs.firstRun.filesDone")
        : failedAt("nvidia") || failedAt("amd")
          ? r.error
          : working("nvidia") || working("amd")
            ? progress
            : t("dialogs.firstRun.waiting"),
    },
  ]
  if (mp) every.splice(1, 0, signInStep)
  // An NVIDIA card without DLSS-G (RTX 20, 30, GTX): frame generation is FSR's, its files a step of their own.
  if (nvidia && snap.linko.fsr_needed) {
    every.push({
      optional: true,
      done: snap.linko.amd_ready,
      busy: working("amd"),
      title: t("dialogs.firstRun.fsrFrames"),
      detail: snap.linko.amd_ready ? t("dialogs.firstRun.filesDone") : failedAt("amd") ? r.error : working("amd") ? progress : t("dialogs.firstRun.waiting"),
    })
  }
  const steps = every.filter((s) => !(sp && s.online))
  const done = steps.filter((s) => s.done).length
  const all = done === steps.length
  // What Play needs from the player's side and the launcher's first: the game, the sign-in, the
  // build, the mods and the RP pack (a new player of 22 Dec 2026 waited on DLSS's files with the
  // rest ready).
  const playable = steps.every((s) => s.done || s.optional)
  const failed = r.state === "failed"
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      eyebrow={t("dialogs.firstRun.eyebrow")}
      title={t("dialogs.firstRun.title")}
      description={all ? t("dialogs.firstRun.ready") : playable ? t("dialogs.firstRun.readyRest") : t("dialogs.firstRun.description", { done: String(done), all: String(steps.length) })}
      className="w-[min(640px,calc(100vw-48px))]"
      footer={
        <>
          <Button
            variant="primary"
            disabled={!playable || !p || snap.job.running}
            onClick={() => {
              localStorage.setItem(FIRST_RUN_DONE, "played")
              onClose()
              if (p) void startPlay(p.repo)
            }}
          >
            {t("common.play")}
          </Button>
          <Button
            variant="ghost"
            onClick={() => {
              if (all) localStorage.setItem(FIRST_RUN_DONE, "closed")
              onClose()
            }}
          >
            {all ? t("common.close") : t("dialogs.firstRun.background")}
          </Button>
        </>
      }
    >
      <ol className="space-y-2">
        {steps.map((s, i) => (
          <Step key={s.title} n={i + 1} done={s.done} busy={s.busy} title={s.title} detail={s.detail}>
            {s.extra}
          </Step>
        ))}
      </ol>
      {failed && (
        <div role="alert" className="mt-3 flex items-center gap-3 rounded-lg border border-warn/40 bg-warn/8 px-3 py-2">
          <AlertTriangle className="size-4 shrink-0 text-warn" />
          <p className="min-w-0 flex-1 text-secondary text-fg-2">{t("dialogs.firstRun.failed")}</p>
          <Button size="sm" variant="secondary" onClick={() => void run({ type: "retry_ready" })}>
            {t("linko.ready.retry")}
          </Button>
        </div>
      )}
      {snap.files.ok && !sp && !mp && (
        <div className="mt-3 flex items-center gap-3 rounded-lg border border-line bg-fill-1 px-3 py-2">
          <p className="min-w-0 flex-1 text-secondary text-fg-2">{t("dialogs.firstRun.murchat")}</p>
          <Button size="sm" variant="ghost" onClick={() => void openUrl(MURCHAT_URL)}>
            <ExternalLink /> {t("dialogs.firstRun.openMurchat")}
          </Button>
        </div>
      )}
    </Dialog>
  )
}

function Step({ n, done, busy = false, title, detail, children }: { n: number; done: boolean; busy?: boolean; title: string; detail: string; children?: React.ReactNode }) {
  return (
    <li className="flex items-center gap-3.5 rounded-lg border border-line bg-fill-1 p-3.5">
      <span className={cn("grid size-7 shrink-0 place-items-center rounded-full text-secondary font-semibold", done ? "bg-ok/15 text-ok" : "bg-fill-3 text-fg-2")}>
        {done ? <Check className="size-4" /> : busy ? <Spinner className="size-4" /> : n}
      </span>
      <div className="min-w-0 flex-1">
        <p className="text-body font-medium text-fg">{title}</p>
        <p className="text-secondary text-fg-3">{detail}</p>
      </div>
      <div className="flex shrink-0 gap-1.5">{children}</div>
    </li>
  )
}

function PresetsDialog({ repo, choice, onClose }: { repo: string; choice: PlayChoice; onClose(): void }) {
  const open = useStore((s) => s.open)
  const t = useT()
  const [picked, setPicked] = useState<number | null>(choice.recommended)
  const rows = [{ title: t("dialogs.presets.current"), detail: t("dialogs.presets.currentDetail") }, ...choice.options]
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("dialogs.presets.title")}
      description={t("dialogs.presets.description")}
      footer={
        <>
          <Button
            variant="primary"
            onClick={async () => {
              const next = await run<PlayNext>({ type: "confirm_preset", repo, index: picked })
              if (!next) return
              if (next.next === "saves") open({ kind: "saves", repo })
              else {
                firstStartOfBuild(repo)
                onClose()
              }
            }}
          >
            {t("common.continue")}
          </Button>
          <Button variant="ghost" onClick={onClose}>{t("common.cancel")}</Button>
        </>
      }
    >
      <div role="radiogroup" className="space-y-1.5">
        {rows.map((r, i) => {
          const index = i === 0 ? null : i - 1
          return <Choice key={i} selected={picked === index} onSelect={() => setPicked(index)} title={r.title} detail={r.detail} />
        })}
      </div>
    </Dialog>
  )
}

function Choice({ selected, onSelect, title, detail, icon }: { selected: boolean; onSelect(): void; title: string; detail?: string; icon?: React.ReactNode }) {
  return (
    <button
      type="button"
      role="radio"
      aria-checked={selected}
      onClick={onSelect}
      className={cn(
        "flex w-full cursor-pointer items-center gap-3 rounded-lg border px-3.5 py-3 text-left transition-colors duration-150",
        selected ? "border-accent/50 bg-accent-soft" : "border-line bg-fill-1 hover:bg-fill-2",
      )}
    >
      <span className={cn("grid size-4 shrink-0 place-items-center rounded-full border", selected ? "border-accent bg-accent" : "border-fg-4")}>
        {selected && <span className="size-1.5 rounded-full bg-white" />}
      </span>
      {icon}
      <span className="min-w-0 flex-1">
        <span className="block truncate text-body font-medium text-fg">{title}</span>
        {detail && <span className="block truncate text-secondary text-fg-3">{detail}</span>}
      </span>
    </button>
  )
}

type SaveTab = "this_build" | "other_builds" | "favorites"

function SavesDialog({ repo, onClose }: { repo: string; onClose(): void }) {
  const t = useT()
  const snap = useStore((s) => s.snap)!
  const screenshot = useStore((s) => s.screenshot)
  const alias = useAlias()
  const p = allProjects(snap).find((q) => q.repo === repo)
  const [list, setList] = useState<SavesList | null>(null)
  const [tab, setTab] = useState<SaveTab>("this_build")
  const [index, setIndex] = useState(0)
  const [naming, setNaming] = useState<string | null>(null)
  const [deleting, setDeleting] = useState(false)
  const load = async (keep?: { tab: SaveTab; title?: string }) => {
    const l = await run<SavesList>({ type: "saves_list", repo })
    if (!l) return
    setList(l)
    if (keep) {
      setTab(keep.tab)
      setIndex(Math.max(0, keep.title ? l[keep.tab].findIndex((o) => o.title === keep.title) : 0))
    } else {
      setIndex(l.has_current ? 0 : 1)
    }
  }
  useEffect(() => {
    void load()
  }, [repo])
  const options: SaveOption[] = list?.[tab] ?? []
  const option = options[index]
  const exportable = option?.path ?? option?.source ?? null
  const label = option?.kind === "continue" ? t("common.continue") : option?.kind === "fresh" ? t("dialogs.saves.fresh") : t("dialogs.saves.copy")
  const empty = tab === "other_builds" ? t("dialogs.saves.emptyOther") : t("dialogs.saves.emptyFavorites")
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      eyebrow={p ? alias(p).name : undefined}
      title={t("dialogs.saves.title")}
      description={t("dialogs.saves.description")}
      className="w-[min(560px,calc(100vw-48px))]"
      footer={
        deleting ? (
          <>
            <Button
              variant="danger-solid"
              onClick={async () => {
                if (exportable) await run({ type: "delete_save", path: exportable }, t("dialogs.saves.deleted"))
                setDeleting(false)
                void load({ tab })
              }}
            >
              <Trash2 /> {t("dialogs.saves.deleteSave")}
            </Button>
            <Button variant="ghost" onClick={() => setDeleting(false)}>{t("dialogs.saves.keep")}</Button>
          </>
        ) : naming != null ? (
          <>
            <Button
              variant="primary"
              disabled={!naming.trim() || !option?.source}
              onClick={async () => {
                const ok = await run({ type: "checkpoint", name: naming, source: option!.source! })
                if (ok !== undefined) {
                  toast.success(t("dialogs.saves.favorited"))
                  setNaming(null)
                  void load({ tab: "favorites", title: naming.trim() })
                }
              }}
            >
              <Star /> {t("dialogs.saves.saveCheckpoint")}
            </Button>
            <Button variant="ghost" onClick={() => setNaming(null)}>{t("common.back")}</Button>
          </>
        ) : (
          <>
            <Button
              variant="primary"
              disabled={!option || !snap.files.ok || snap.job.running}
              onClick={() => {
                if (!option) return
                const choice = option.kind === "copy" ? { kind: "copy" as const, path: option.path! } : { kind: option.kind }
                void run({ type: "start_with_save", repo, choice })
                firstStartOfBuild(repo)
                onClose()
              }}
            >
              {label}
            </Button>
            <Button variant="ghost" onClick={onClose}>{t("common.cancel")}</Button>
            <div className="mr-auto flex gap-1">
              {!screenshot && (
                <Button
                  size="sm"
                  variant="ghost"
                  onClick={async () => {
                    const path = await pickFile(t("dialogs.saves.importZip"), [{ name: t("dialogs.saves.importType"), extensions: ["zip"] }])
                    if (path) {
                      const name = await run<string>({ type: "import_save_zip", path })
                      if (name) {
                        toast.success(t("dialogs.saves.imported", { name }))
                        void load({ tab: "favorites", title: name })
                      }
                    }
                  }}
                >
                  <Download /> {t("common.import")}
                </Button>
              )}
            </div>
          </>
        )
      }
    >
      <Segmented
        label={t("dialogs.saves.tabs.label")}
        className="flex w-full"
        value={tab}
        options={[{ value: "this_build", label: t("dialogs.saves.tabs.thisBuild") }, { value: "other_builds", label: t("dialogs.saves.tabs.otherBuilds") }, { value: "favorites", label: t("dialogs.saves.tabs.favorites") }] as const}
        onChange={(next) => {
          setTab(next)
          setIndex(0)
          setNaming(null)
          setDeleting(false)
        }}
      />
      <div role="radiogroup" className="mt-4 max-h-64 space-y-1.5 overflow-y-auto">
        {!list && <p className="flex items-center gap-2 text-secondary text-fg-3"><Spinner /> {t("dialogs.saves.looking")}</p>}
        {list && options.length === 0 && <p className="py-6 text-center text-secondary text-fg-3">{empty}</p>}
        {options.map((o, i) => (
          <Choice
            key={`${tab}-${i}`}
            selected={i === index}
            onSelect={() => {
              setIndex(i)
              setNaming(null)
              setDeleting(false)
            }}
            title={screenshot && tab !== "this_build" ? t("dialogs.saves.example", { n: String(i + 1).padStart(2, "0") }) : o.title}
            detail={o.detail}
            icon={tab === "favorites" ? <Star className="size-4 shrink-0 text-fg-3" /> : undefined}
          />
        ))}
      </div>
      {naming != null ? (
        <div className="mt-4 space-y-1.5">
          <Input autoFocus value={naming} onChange={(e) => setNaming(e.target.value)} placeholder={t("dialogs.saves.checkpointExample")} aria-label={t("dialogs.saves.checkpointName")} />
          <p className="text-caption text-fg-3">{t("dialogs.saves.checkpointRule")}</p>
        </div>
      ) : deleting ? (
        <p className="mt-4 text-secondary text-fg-2">{t("dialogs.saves.confirmDelete", { name: option?.title ?? "" })}</p>
      ) : (
        option && !screenshot && (
          <div className="mt-3 flex flex-wrap gap-1">
            {option.source && <Button size="sm" variant="ghost" onClick={() => setNaming("")}><Star /> {t("dialogs.saves.favorite")}</Button>}
            {exportable && (
              <Button
                size="sm"
                variant="ghost"
                onClick={async () => {
                  // i18n-ignore: the suggested file name stays as it is
                  const path = await saveFile(t("dialogs.saves.exportTitle"), "LinkoArts Save.zip", [{ name: t("dialogs.saves.exportType"), extensions: ["zip"] }])
                  if (path) void run({ type: "export_save", source: exportable, path }, t("dialogs.saves.exported"))
                }}
              >
                <Download /> {t("common.export")}
              </Button>
            )}
            {exportable && <Button size="sm" variant="ghost" className="text-bad hover:text-bad" onClick={() => setDeleting(true)}><Trash2 /> {t("common.delete")}</Button>}
          </div>
        )
      )}
      {!snap.files.ok && (
        <p className="mt-3 flex items-center gap-2 text-secondary text-warn"><CheckCircle2 className="size-3.5" /> {t("dialogs.saves.needFiles")}</p>
      )}
    </Dialog>
  )
}

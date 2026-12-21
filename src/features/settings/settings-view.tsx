import { Fragment, type ReactNode, useCallback, useEffect, useState } from "react"
import { ExternalLink, FolderOpen, RefreshCw, Search } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Segmented } from "@/components/ui/segmented"
import { Group, Row } from "@/components/ui/group"
import { Input, Textarea } from "@/components/ui/input"
import { Spinner } from "@/components/ui/spinner"
import { Switch } from "@/components/ui/switch"
import { GraphicsGroups } from "@/features/library/generic-graphics-tab"
import { ControllerKeysGroup } from "@/features/settings/controller-keys"
import { LinkoControls } from "@/features/settings/linko-controls"
import { LinkoMfgUnlocker } from "@/features/settings/linko-mfg"
import { LinkoInput } from "@/features/settings/linko-input"
import { LinkoCleanup } from "@/features/settings/linko-cleanup"
import { LanguageSelect } from "@/features/shared/language-select"
import { formatBytes, formatList, Trans, useT } from "@/i18n"
import { openUrl, pickFile, pickFolder } from "@/lib/api"
import { useDraft } from "@/lib/hooks"
import { validProxy } from "@/lib/proxy"
import { pawsUnlocked, setTheme, THEMES, type Theme, themeLabel, useTheme } from "@/lib/theme"
import { playerChoseLook, setWinterMotion, useWinterMotion } from "@/lib/winter"
import { run, useStore } from "@/lib/store"
import type { StorageView } from "@/lib/types"
import { CREDITS } from "./credits"
import { LicencesGroup } from "./licences"

export function SettingsView() {
  const t = useT()
  const snap = useStore((s) => s.snap)!
  const screenshot = useStore((s) => s.screenshot)
  const setScreenshot = useStore((s) => s.setScreenshot)
  const s = snap.settings
  const theme = useTheme()
  const winterMotion = useWinterMotion()
  const looks = [
    ...THEMES.map((look) => ({ value: look.id as string, label: themeLabel(look.id) })),
    ...(pawsUnlocked() || theme === "paws" ? [{ value: "paws", label: themeLabel("paws") }] : []),
  ]
  const [gameDir, setGameDir] = useDraft(s.game_dir, (v) => void run({ type: "set_game_dir", path: v }), 600)
  const [args, setArgs] = useDraft(s.launch_args, (v) => void run({ type: "set_settings", patch: { launch_args: v } }))
  const [env, setEnv] = useDraft(s.extra_env, (v) => void run({ type: "set_settings", patch: { extra_env: v } }))
  const [proxy, setProxy] = useState(s.proxy_url)
  useEffect(() => setProxy(s.proxy_url), [s.proxy_url])
  const proxyValid = !proxy.trim() || validProxy(proxy)
  const busy = snap.job.running || snap.active_builds > 0
  // Builds the player added: only they use the launcher's own graphics, tools and defaults.
  const hasOther = snap.custom.length > 0 || snap.list.items.some((p) => p.kind !== "release")
  const u = snap.updater
  const sections: { id: string; label: string }[] = [
    ...(screenshot
      ? []
      : [
          { id: "game", label: t("settings.sections.game") },
          { id: "controls", label: t("settings.sections.controls") },
          { id: "folders", label: t("settings.sections.folders") },
        ]),
    { id: "launcher", label: t("settings.sections.launcher") },
    ...(!screenshot && hasOther ? [{ id: "other", label: t("settings.sections.otherBuilds") }] : []),
    { id: "about", label: t("settings.sections.about") },
  ]
  return (
    <div className="h-full overflow-y-auto">
      <div data-tauri-drag-region="deep" className="drag h-12" />
      <div className="mx-auto max-w-[760px] space-y-10 px-10 pb-16">
        <header>
          <h1 className="font-display text-page font-bold tracking-[-0.02em] text-fg">{t("settings.title")}</h1>
          <p className="mt-1 text-body text-fg-3">{snap.brand.name} {snap.version}</p>
        </header>

        <SectionNav sections={sections} />

        {!screenshot && (
          <>
            <Section id="game" title={t("settings.sections.game")} description={t("settings.sections.gameHint")}>
                <Group title={t("settings.gameFiles.title")} description={t("settings.gameFiles.description")}>
                  <Row stacked label={t("settings.gameFiles.folder")}>
                    <Input value={gameDir} onChange={(e) => setGameDir(e.target.value)} placeholder={t("settings.gameFiles.placeholder")} className="font-mono text-secondary" aria-label={t("settings.gameFiles.label")} />
                    <Button size="md" onClick={async () => { const d = await pickFolder(t("settings.gameFiles.pickTitle")); if (d) void run({ type: "set_game_dir", path: d }) }}>
                      <FolderOpen /> {t("common.choose")}
                    </Button>
                    <Button size="md" variant="ghost" disabled={snap.files.searching} onClick={() => void run({ type: "find_game_files" })}>
                      {snap.files.searching ? <Spinner /> : <Search />} {snap.files.searching ? t("settings.gameFiles.searching") : t("settings.gameFiles.find")}
                    </Button>
                  </Row>
                  <Row label={t("settings.gameFiles.status")} hint={snap.files.find_error ?? undefined}>
                    <FilesStatus />
                  </Row>
                </Group>
                <Group title={t("settings.upscaling.title")} description={t("settings.upscaling.description")}>
                  <Row
                    label={t("settings.nvidia.title")}
                    hint={s.nvidia.busy ? s.nvidia.status ?? "" : s.nvidia.status ?? (s.nvidia.ready ? t("settings.nvidia.ready") : t("settings.nvidia.missing"))}
                  >
                    <Button size="sm" variant={s.nvidia.ready ? "secondary" : "primary"} disabled={s.nvidia.busy} onClick={() => void run({ type: "get_nvidia_files" })}>
                      {s.nvidia.busy ? <Spinner /> : null} {t("settings.nvidia.get")}
                    </Button>
                  </Row>
                  <Row
                    label={t("settings.amd.title")}
                    hint={s.amd.busy ? (s.amd.status ?? t("settings.amd.fetching", { got: s.amd.got_mb, total: s.amd.total_mb })) : (s.amd.status ?? (s.amd.ready ? t("settings.amd.ready") : t("settings.amd.missing")))}
                  >
                    <Button size="sm" variant={s.amd.ready ? "secondary" : "primary"} disabled={s.amd.busy} onClick={() => void run({ type: "get_amd_files" })}>
                      {s.amd.busy ? <Spinner /> : null} {t("settings.amd.get")}
                    </Button>
                  </Row>
                  <LinkoMfgUnlocker />
                </Group>
                <Group title={t("settings.shaders.title")} description={t("settings.shaders.description")}>
                  <Row label={t("settings.shaders.warm")} hint={t("settings.shaders.warmHint")}>
                    <Switch checked={s.warm_before_play} onCheckedChange={(v) => void run({ type: "set_settings", patch: { warm_before_play: v } })} aria-label={t("settings.shaders.warm")} />
                  </Row>
                </Group>
            </Section>

            <Section id="controls" title={t("settings.sections.controls")} description={t("settings.sections.controlsHint")}>
                <LinkoInput />
                <LinkoControls />
            </Section>

            <Section id="folders" title={t("settings.sections.folders")} description={t("settings.sections.foldersHint")}>
                <Group title={t("settings.storage.title")}>
                  <Row label={t("settings.storage.installFolder")} hint={<span className="font-mono break-all" data-selectable>{s.workspace}</span>}>
                    <Button size="sm" disabled={busy} onClick={async () => { const d = await pickFolder(t("settings.storage.pickTitle")); if (d) void run({ type: "choose_install_dir", path: d }) }}>{t("common.change")}</Button>
                    {s.install_dir_custom && <Button size="sm" variant="ghost" disabled={busy} onClick={() => void run({ type: "use_default_install_dir" })}>{t("settings.storage.useDefault")}</Button>}
                  </Row>
                  <Row label={t("settings.storage.cacheFolder")} hint={<><span className="font-mono break-all" data-selectable>{s.cache_dir}</span><br />{t("settings.storage.cacheHint")}</>}>
                    <Button size="sm" variant="ghost" onClick={() => void run({ type: "open", what: "cache" })} aria-label={t("common.openFolder")}><FolderOpen /></Button>
                    <Button size="sm" disabled={busy} onClick={async () => { const d = await pickFolder(t("settings.storage.cachePickTitle")); if (d) void run({ type: "choose_cache_dir", path: d }) }}>{t("common.change")}</Button>
                    {s.cache_dir_custom && <Button size="sm" variant="ghost" disabled={busy} onClick={() => void run({ type: "use_default_cache_dir" })}>{t("settings.storage.useDefault")}</Button>}
                  </Row>
                  <Row label={t("settings.storage.savesFolder")} hint={<><span className="font-mono break-all" data-selectable>{s.saves_dir}</span><br />{s.saves_shared ? t("settings.storage.savesSharedHint") : t("settings.storage.savesOwnHint")}</>}>
                    <Button size="sm" variant="ghost" onClick={() => void run({ type: "open", what: "saves" })} aria-label={t("common.openFolder")}><FolderOpen /></Button>
                    <Button size="sm" disabled={busy} onClick={async () => { const d = await pickFolder(t("settings.storage.savesPickTitle")); if (d) void run({ type: "choose_saves_dir", path: d }) }}>{t("common.change")}</Button>
                    {s.saves_shared && <Button size="sm" variant="ghost" disabled={busy} onClick={() => void run({ type: "use_default_saves_dir" })}>{t("settings.storage.savesOwn")}</Button>}
                  </Row>
                  <Row label={t("settings.storage.saveProtection")} hint={t("settings.storage.saveProtectionHint")}>
                    <Switch checked={s.save_protection} onCheckedChange={(enabled) => void run({ type: "set_save_protection", enabled })} aria-label={t("settings.storage.saveProtection")} />
                  </Row>
                  <Row label={t("settings.storage.backgrounds")} hint={t("settings.storage.backgroundsHint")}>
                    <Button size="sm" onClick={() => void run({ type: "open", what: "backgrounds" })}><FolderOpen /> {t("common.openFolder")}</Button>
                  </Row>
                </Group>
                <LinkoCleanup />
                <DiskSpace />
            </Section>
          </>
        )}

        <Section id="launcher" title={t("settings.sections.launcher")} description={t("settings.sections.launcherHint")}>
          <Group title={t("settings.appearance.title")} description={t("settings.appearance.description")}>
            <Row label={t("settings.appearance.look")} hint={t("settings.appearance.lookHint")}>
              <Segmented label={t("settings.appearance.look")} size="sm" value={theme} options={looks} onChange={(v) => { playerChoseLook(v); setTheme(v as Theme) }} />
            </Row>
            {theme === "winter" && (
              <Row label={t("settings.appearance.winterMotion")} hint={t("settings.appearance.winterMotionHint")}>
                <Switch checked={winterMotion} onCheckedChange={setWinterMotion} aria-label={t("settings.appearance.winterMotion")} />
              </Row>
            )}
            <LanguageRow />
          </Group>
          <Group title={t("settings.privacy.title")}>
            <Row label={t("settings.privacy.screenshot")} hint={t("settings.privacy.screenshotHint")}>
              <Switch checked={screenshot} onCheckedChange={setScreenshot} aria-label={t("settings.privacy.screenshot")} />
            </Row>
          </Group>
          {screenshot ? (
            <p className="text-body text-fg-3">{t("settings.privacy.othersHidden")}</p>
          ) : (
          <Group title={t("settings.network.title")} description={t("settings.network.description")}>
            <Row stacked label={t("settings.network.proxy")} hint={t("settings.network.hint")}>
              <div className="flex w-full gap-2">
                <Input value={proxy} onChange={(e) => setProxy(e.target.value)} className="font-mono text-secondary" aria-label={t("settings.network.proxy")} />
                <Button size="sm" disabled={!proxyValid || proxy.trim() === s.proxy_url} onClick={() => void run({ type: "set_settings", patch: { proxy_url: proxy.trim() } })}>{t("settings.network.save")}</Button>
              </div>
              {!proxyValid && <p className="text-caption text-bad">{t("settings.network.invalid")}</p>}
            </Row>
          </Group>
          )}
          <Group title={t("settings.updates.title")}>
            <Row
              label={
                u.state === "available"
                  ? t("settings.updates.available", { tag: u.tag ?? "" })
                  : u.state === "downloaded"
                    ? t("settings.updates.ready")
                    : u.state === "checking"
                      ? t("settings.updates.checking")
                      : u.state === "downloading"
                        ? t("settings.updates.downloading")
                        : u.state === "failed"
                          ? t("settings.updates.failed")
                          : t("settings.updates.current")
              }
              hint={u.restart_error ?? u.error ?? t("settings.updates.version", { version: snap.version })}
            >
              {u.state === "available" && <Button size="sm" variant="primary" disabled={busy} onClick={() => void run({ type: "download_update" })}>{t("settings.updates.install")}</Button>}
              {u.state === "downloaded" && <Button size="sm" variant="primary" disabled={busy} onClick={() => void run({ type: "restart_to_update" })}>{t("settings.updates.restart")}</Button>}
              {(u.state === "checking" || u.state === "downloading") && <Spinner />}
              <Button size="sm" variant="ghost" onClick={() => void openUrl(u.releases)}>{t("settings.updates.notes")}</Button>
            </Row>
            <Row label={t("settings.updates.warn")} hint={t("settings.updates.warnHint")}>
              <Switch
                checked={!snap.settings.skip_update_warning}
                onCheckedChange={(v) => void run({ type: "set_update_warning", show: v })}
                aria-label={t("settings.updates.warn")}
              />
            </Row>
          </Group>
        </Section>

        {!screenshot && (
          <>
            {hasOther && (
              <Section id="other" title={t("linko.builds.otherTitle")} description={t("linko.builds.otherDescription")}>
                <Group title={t("settings.tools.title")} description={t("settings.tools.description")}>
                  <Row
                    label={!snap.tools ? t("common.checking") : snap.tools.ready ? t("settings.tools.ready") : t("settings.tools.missing", { tools: formatList(snap.tools.missing) })}
                    hint={snap.tools && !snap.tools.ready ? t("settings.tools.hint") : undefined}
                  >
                    {snap.tools && !snap.tools.ready && <Button size="sm" variant="primary" disabled={busy} onClick={() => void run({ type: "install_tools" })}>{t("settings.tools.install")}</Button>}
                    {snap.tools?.ready && <Dot ok />}
                  </Row>
                </Group>
                <div className="space-y-8">
                  <div className="px-1">
                    <h3 className="text-body font-semibold text-fg">{t("settings.graphics.title")}</h3>
                    <p className="mt-0.5 text-secondary text-fg-3">{t("settings.graphics.description")}</p>
                  </div>
                  <GraphicsGroups graphics={s.graphics} onChange={(graphics) => void run({ type: "set_default_graphics", graphics })} />
                </div>
                <Group title={t("settings.fsr.title")}>
                  <Row label={t("settings.fsr.title")} hint={s.fsr_dll ? (s.fsr_ok ? s.fsr_dll : t("settings.fsr.gone")) : t("settings.fsr.none")}>
                    <div className="flex gap-2">
                      <Button
                        size="sm"
                        onClick={async () => {
                          const path = await pickFile(t("settings.fsr.pickTitle"), [{ name: t("settings.fsr.filter"), extensions: ["dll"] }])
                          if (path) void run({ type: "set_fsr_dll", path })
                        }}
                      >
                        {t("settings.fsr.choose")}
                      </Button>
                      {s.fsr_dll && (
                        <Button size="sm" variant="ghost" onClick={() => void run({ type: "set_fsr_dll", path: null })}>
                          {t("settings.fsr.clear")}
                        </Button>
                      )}
                    </div>
                  </Row>
                </Group>
                <Group title={t("library.tabs.launch")}>
                  <Row label={t("settings.shaders.pipelines")} hint={t("settings.shaders.pipelinesHint")}>
                    <Switch checked={s.warm_pipelines} onCheckedChange={(v) => void run({ type: "set_settings", patch: { warm_pipelines: v } })} aria-label={t("settings.shaders.pipelines")} />
                  </Row>
                  <Row stacked label={t("settings.shaders.args")} hint={t("settings.shaders.argsHint")}>
                    <Input
                      value={args}
                      onChange={(e) => setArgs(e.target.value)}
                      // i18n-ignore: an example command line
                      placeholder="--strict -- -title-argument"
                      className="font-mono text-secondary"
                      aria-label={t("settings.shaders.args")}
                    />
                  </Row>
                  <Row stacked label={t("settings.shaders.switches")} hint={t("settings.shaders.switchesHint")}>
                    <Textarea
                      value={env}
                      onChange={(e) => setEnv(e.target.value)}
                      // i18n-ignore: an environment variable, as it is written
                      placeholder="VICTORY_NAME=value"
                      rows={3}
                      className="font-mono text-secondary"
                      aria-label={t("settings.shaders.switches")}
                    />
                  </Row>
                </Group>
                <ControllerKeysGroup />
              </Section>
            )}
          </>
        )}

        <Section id="about" title={t("settings.sections.about")}>
          <Group title={t("settings.about.title")}>
            <Row label={t("settings.about.by", { name: snap.brand.name, team: snap.brand.team })} hint={t("settings.about.credits")}>
              <Button size="sm" variant="ghost" onClick={() => void openUrl(snap.brand.site)}><ExternalLink /> {snap.brand.site_label}</Button>
            </Row>
            <Row label={t("settings.about.basedOn")} hint={t("settings.about.license")}>
              <Button size="sm" variant="ghost" onClick={() => void openUrl(snap.brand.source)}><ExternalLink /> {t("settings.about.source")}</Button>
            </Row>
            <Row label={t("settings.about.legal")} hint={t("settings.about.legalHint")}>
              <Button size="sm" variant="ghost" onClick={() => useStore.getState().open({ kind: "notice" })}>{t("common.read")}</Button>
            </Row>
          </Group>
          <LicencesGroup />
          <Group title={t("settings.credits.title")} description={t("settings.credits.description")}>
            {CREDITS.map((c) => (
              <Row
                key={c.name}
                label={t("settings.credits.by", { name: c.name, author: c.author })}
                hint={t("settings.credits.licenced", { what: t(`settings.credits.what.${c.what}` as never) as string, licence: c.licence || t("settings.credits.noLicence") })}
              >
                {c.url && (
                  <Button size="sm" variant="ghost" onClick={() => void openUrl(c.url!)}>
                    <ExternalLink /> GitHub
                  </Button>
                )}
              </Row>
            ))}
          </Group>
        </Section>
      </div>
    </div>
  )
}

/** A part of the page: a heading, what is in it, and its groups. */
function Section({ id, title, description, children }: { id: string; title: string; description?: string; children: ReactNode }) {
  return (
    <section id={`settings-${id}`} aria-labelledby={`settings-${id}-title`} className="scroll-mt-16 space-y-6">
      <div className="border-b border-line px-1 pb-2">
        <h2 id={`settings-${id}-title`} className="font-display text-section font-semibold tracking-[-0.01em] text-fg">{title}</h2>
        {description && <p className="mt-0.5 max-w-[68ch] text-secondary text-fg-3">{description}</p>}
      </div>
      {children}
    </section>
  )
}

/** The page's parts as buttons, held at the top: a press scrolls to the part. */
function SectionNav({ sections }: { sections: { id: string; label: string }[] }) {
  const t = useT()
  return (
    <nav aria-label={t("settings.sections.nav")} className="sticky top-0 z-10 -mx-2 flex flex-wrap gap-1.5 bg-bg/90 py-2 pl-2 pr-36 backdrop-blur">
      {sections.map((s) => (
        <button
          key={s.id}
          type="button"
          onClick={() => document.getElementById(`settings-${s.id}`)?.scrollIntoView({ behavior: "smooth", block: "start" })}
          className="cursor-pointer rounded-full border border-line bg-fill-1 px-3 py-1 text-secondary text-fg-2 transition-colors duration-150 hover:bg-fill-2 hover:text-fg"
        >
          {s.label}
        </button>
      ))}
    </nav>
  )
}

function LanguageRow() {
  const t = useT()
  return (
    <Row label={t("settings.language.label")} hint={t("settings.language.hint")}>
      <LanguageSelect />
    </Row>
  )
}

/** What each project takes on disk, and the safe parts to clear. Saves are never offered. */
function DiskSpace() {
  const t = useT()
  const busy = useStore((s) => s.snap!.job.running || s.snap!.active_builds > 0)
  const [view, setView] = useState<StorageView | null>(null)
  const [scanning, setScanning] = useState(false)
  // The button waiting for its second click, as "cache:<slug>" or "previous:<slug>".
  const [armed, setArmed] = useState<string | null>(null)

  const scan = useCallback(async () => {
    setScanning(true)
    const next = await run<StorageView>({ type: "storage_scan" })
    if (next) setView(next)
    setScanning(false)
  }, [])

  useEffect(() => {
    void scan()
  }, [scan])

  const clearDriver = async () => {
    if (armed !== "driver") {
      setArmed("driver")
      return
    }
    setArmed(null)
    const freed = await run<number>({ type: "clear_driver_cache" })
    if (freed != null) toast.success(t("settings.disk.driverCacheCleared", { size: formatBytes(freed) }))
    await scan()
  }

  const clearStale = async () => {
    const freed = await run<number>({ type: "clear_stale_caches" })
    if (freed != null) toast.success(t("settings.disk.driverCacheCleared", { size: formatBytes(freed) }))
    await scan()
  }
  const stale = (view?.stale_driver_bytes ?? 0) + (view?.stale_builds_bytes ?? 0)

  const clear = async (kind: "cache" | "previous", repo: string, key: string) => {
    if (armed !== key) {
      setArmed(key)
      return
    }
    setArmed(null)
    await run(
      kind === "cache" ? { type: "clear_cache", repo } : { type: "clear_previous", repo },
      kind === "cache" ? t("settings.disk.cacheCleared") : t("settings.disk.previousCleared"),
    )
    await scan()
  }

  return (
    <Group title={t("settings.disk.title")} description={t("settings.disk.description")}>
      <Row
        label={view ? t("settings.disk.inUse", { size: formatBytes(view.total_bytes) }) : t("settings.disk.measuring")}
        hint={
          view &&
          (view.free_bytes != null
            ? t("settings.disk.outsideFree", { size: formatBytes(view.other_bytes), free: formatBytes(view.free_bytes) })
            : t("settings.disk.outside", { size: formatBytes(view.other_bytes) }))
        }
      >
        <Button size="sm" variant="ghost" disabled={scanning} onClick={() => void scan()}>
          {scanning ? <Spinner /> : <RefreshCw />} {t("common.refresh")}
        </Button>
      </Row>
      {view && (
        <div className="overflow-x-auto px-4 py-3">
          <table className="w-full min-w-[560px] text-secondary">
            <thead>
              <tr className="text-left text-fg-3">
                <th className="pb-2 font-normal">{t("settings.disk.project")}</th>
                <th className="pb-2 text-right font-normal">{t("settings.disk.sources")}</th>
                <th className="pb-2 text-right font-normal">{t("settings.disk.builds")}</th>
                <th className="pb-2 text-right font-normal">{t("settings.disk.previous")}</th>
                <th className="pb-2 text-right font-normal">{t("settings.disk.cache")}</th>
                <th className="pb-2 text-right font-normal">{t("settings.disk.saves")}</th>
              </tr>
            </thead>
            <tbody>
              {view.projects.map((row) => {
                const cacheKey = `cache:${row.slug}`
                const previousKey = `previous:${row.slug}`
                return (
                  <Fragment key={row.slug}>
                    <tr className="text-fg-2">
                      <td className="py-1.5 text-body text-fg">{row.label}</td>
                      <td className="py-1.5 text-right tabular-nums">{formatBytes(row.sources)}</td>
                      <td className="py-1.5 text-right tabular-nums">{formatBytes(row.builds)}</td>
                      <td className="py-1.5 text-right tabular-nums">{formatBytes(row.previous)}</td>
                      <td className="py-1.5 text-right tabular-nums">{formatBytes(row.cache)}</td>
                      <td className="py-1.5 text-right tabular-nums">{formatBytes(row.saves)}</td>
                    </tr>
                    <tr>
                      <td colSpan={6} className="pb-3">
                        <div className="flex flex-wrap justify-end gap-2">
                          <Button size="sm" variant="ghost" disabled={busy || scanning || row.previous === 0} onClick={() => void clear("previous", row.repo, previousKey)}>
                            {armed === previousKey ? t("common.confirm") : t("settings.disk.clearPrevious")}
                          </Button>
                          <Button size="sm" variant="ghost" disabled={busy || scanning || row.cache === 0} onClick={() => void clear("cache", row.repo, cacheKey)}>
                            {armed === cacheKey ? t("common.confirm") : t("settings.disk.clearCache")}
                          </Button>
                        </div>
                      </td>
                    </tr>
                  </Fragment>
                )
              })}
            </tbody>
          </table>
        </div>
      )}
      {view?.driver_cache_bytes != null && (
        <Row label={t("settings.disk.driverCache", { size: formatBytes(view.driver_cache_bytes) })} hint={t("settings.disk.driverCacheHint")}>
          <Button size="sm" variant="ghost" disabled={busy || scanning || view.driver_cache_bytes === 0} onClick={() => void clearDriver()}>
            {armed === "driver" ? t("common.confirm") : t("settings.disk.clearDriverCache")}
          </Button>
        </Row>
      )}
      {view?.stale_driver_bytes != null && (
        <Row
          label={t("settings.disk.stale", { size: formatBytes(stale) })}
          hint={t("settings.disk.staleHint", { driver: formatBytes(view.stale_driver_bytes ?? 0), builds: formatBytes(view.stale_builds_bytes ?? 0) })}
        >
          <label className="flex items-center gap-2 text-secondary text-fg-2">
            <input type="checkbox" checked={view.autoclean ?? true} onChange={(e) => void run({ type: "set_cache_autoclean", on: e.target.checked }).then(scan)} />
            {t("settings.disk.staleAuto")}
          </label>
          <Button size="sm" variant="ghost" disabled={busy || scanning || stale === 0} onClick={() => void clearStale()}>
            {t("settings.disk.staleClear")}
          </Button>
        </Row>
      )}
      {view?.page_file_bytes != null && (
        <Row label={t("settings.disk.pageFile", { size: formatBytes(view.page_file_bytes) })} hint={t("settings.disk.pageFileHint")} />
      )}
    </Group>
  )
}

function Dot({ ok }: { ok: boolean }) {
  return <span className={ok ? "size-2 rounded-full bg-ok" : "size-2 rounded-full bg-bad"} aria-hidden />
}

function FilesStatus() {
  const t = useT()
  const f = useStore((s) => s.snap!.files)
  if (!f.chosen) return <span className="text-secondary text-fg-3">{t("settings.gameFiles.none")}</span>
  if (f.ok) return <span className="flex items-center gap-2 text-secondary text-ok"><Dot ok /> {t("settings.gameFiles.ok")}</span>
  if (f.unplugged) return <span className="flex items-center gap-2 text-secondary text-bad"><Dot ok={false} /> {t("settings.gameFiles.unplugged")}</span>
  if (f.empty) return <span className="flex items-center gap-2 text-secondary text-bad"><Dot ok={false} /> {t("settings.gameFiles.empty")}</span>
  return (
    <span className="flex max-w-80 flex-wrap items-center justify-end gap-x-2 text-secondary text-bad">
      <Dot ok={false} />
      <Trans k="settings.gameFiles.missing" values={{ files: f.missing.join(", ") }} tags={{ files: (list) => <span className="font-mono text-caption text-fg-2">{list}</span> }} />
    </span>
  )
}

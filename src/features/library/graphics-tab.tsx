import { AlertTriangle, Cpu, Download, Upload } from "lucide-react"
import { useEffect, useMemo, useReducer, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Group, Row } from "@/components/ui/group"
import { Segmented } from "@/components/ui/segmented"
import { Select } from "@/components/ui/select"
import { Switch } from "@/components/ui/switch"
import { useT } from "@/i18n"
import { run, useStore } from "@/lib/store"
import { act, inTauri, pickFile, saveFile } from "@/lib/api"
import { fileName, IMPORTED_KEY, importedSet, keepImported, leftOut, readImported, type F10Plan } from "@/lib/f10-file"
import { withSpec } from "@/lib/compat"
import { LAYOUTS, layoutOf } from "@/lib/linko-keys"
import { cardOf, DETAILS, framegenHere, larpRecommended, mvfgRisky, notesFor, PRESETS, type PresetId, presetOf, recommendedFor, suggestedDetail, suggestedMemory, suggestedPreset, withLarpRecommended, withPreset, withRecommended } from "@/lib/linko-presets"
import type { LinkoMode, Project } from "@/lib/types"
import { cn } from "@/lib/utils"
import { F1Settings, NvHeap, useLarpBuild } from "./f1-settings"

/** The frame caps offered: none, the game's own 30, and 60. */
const CAPS = [0, 30, 60] as const

/**
 * The Mode tab: how LinkoArts build is started. Each control is a switch of the build's own
 * play.ps1, and the launcher sets exactly what that script would (src-tauri/src/launcher/linko.rs).
 */
export function GraphicsTab({ project: _ }: { project: Project }) {
  const t = useT()
  const mode = useStore((s) => s.snap!.linko.mode)
  const ready = useStore((s) => s.snap!.linko.nvidia_ready)
  const nvidia = useStore((s) => s.snap!.settings.nvidia)
  const layout = useStore((s) => layoutOf(s.snap!.settings.linko_keys.controls))
  const setView = useStore((s) => s.setView)
  const set = (patch: Partial<LinkoMode>) => void run({ type: "set_linko_mode", mode: { ...mode, ...patch } })
  const dlssOn = ready && mode.dlss !== "off"
  const dlssHint = {
    off: t("linko.mode.dlss.hintOff"),
    quality: t("linko.mode.dlss.hintQuality"),
    balanced: t("linko.mode.dlss.hintBalanced"),
    performance: t("linko.mode.dlss.hintPerformance"),
  }[mode.dlss]
  const framegenHint = !dlssOn
    ? t("linko.mode.framegen.needsDlss")
    : { off: t("linko.mode.framegen.hintOff"), keys: t("linko.mode.framegen.hintKeys"), on: t("linko.mode.framegen.hintOn") }[mode.framegen]
  const detected = useStore((s) => s.snap?.system ?? null)
  const spec = useStore((s) => s.snap?.settings)
  const fits = suggestedDetail(withSpec(detected, spec))
  const memoryFits = suggestedMemory(withSpec(detected, spec))
  const onNvidia = cardOf(withSpec(detected, spec))?.vendor === "NVIDIA"
  const memoryName = { normal: t("linko.mode.memory.normal"), ram: t("linko.mode.memory.ram"), all: t("linko.mode.memory.all") }
  // A cap set by hand in settings.json is still shown.
  const caps = (CAPS as readonly number[]).includes(mode.fps_cap) ? [...CAPS] : [...CAPS, mode.fps_cap]
  return (
    <div className="max-w-[760px] space-y-8">
      <p className="text-secondary text-fg-3">{t("linko.mode.applies")}</p>
      <F10File mode={mode} />
      <Presets
        mode={mode}
        onPick={(id) => {
          // A set picked: no longer the settings of an imported file; the launcher's sets apply again.
          localStorage.removeItem(IMPORTED_KEY)
          void run({ type: "forget_f10_import" })
          window.dispatchEvent(new Event("linko-f10-changed"))
          void run({ type: "set_linko_mode", mode: withPreset(mode, id) })
        }}
      />
      <div className="px-1">
        <h3 className="text-body font-semibold text-fg">{t("linko.mode.presets.fine")}</h3>
        <p className="mt-0.5 text-secondary text-fg-3">{t("linko.mode.presets.fineHint")}</p>
      </div>
      <Group title={t("linko.mode.dlss.title")} description={t("linko.mode.dlss.description")}>
        {!ready && (
          <div className="flex items-center gap-3 px-4 py-3">
            <AlertTriangle className="size-4 shrink-0 text-warn" />
            <p className="min-w-0 flex-1 text-secondary text-fg-2">
              {nvidia.busy
                ? (nvidia.status ?? t("linko.mode.dlss.fetching", { got: nvidia.got_mb, total: nvidia.total_mb }))
                : (nvidia.status ?? t("linko.mode.dlss.noFiles"))}
            </p>
            <Button size="sm" variant="primary" disabled={nvidia.busy} onClick={() => void run({ type: "get_nvidia_files" })}>
              {t("linko.mode.dlss.getFiles")}
            </Button>
          </div>
        )}
        <Row label={t("linko.mode.dlss.label")} hint={dlssHint}>
          <Segmented
            label={t("linko.mode.dlss.label")}
            value={mode.dlss}
            options={[
              { value: "off", label: t("linko.mode.dlss.off") },
              { value: "quality", label: t("linko.mode.dlss.quality") },
              { value: "balanced", label: t("linko.mode.dlss.balanced") },
              { value: "performance", label: t("linko.mode.dlss.performance") },
            ] as const}
            onChange={(dlss) => set({ dlss })}
          />
        </Row>
        <Row label={t("linko.mode.framegen.label")} hint={framegenHint}>
          <Segmented
            label={t("linko.mode.framegen.label")}
            value={mode.framegen}
            options={[
              { value: "off", label: t("linko.mode.framegen.off") },
              { value: "keys", label: t("linko.mode.framegen.keys") },
              { value: "on", label: t("linko.mode.framegen.on") },
            ] as const}
            onChange={(framegen) => set({ framegen })}
          />
        </Row>
      </Group>
      <Group title={t("linko.mode.detail.title")} description={t("linko.mode.detail.description")}>
        <Row label={t("linko.mode.detail.label")} hint={t(`linko.mode.detail.hints.${mode.detail}`)}>
          <Select
            label={t("linko.mode.detail.label")}
            value={mode.detail}
            options={DETAILS.map((d) => ({
              value: d as string,
              label: d === fits ? t("linko.mode.detail.fits", { name: t(`linko.mode.detail.names.${d}`) }) : t(`linko.mode.detail.names.${d}`),
            }))}
            onChange={(detail) => set({ detail: detail as LinkoMode["detail"] })}
          />
        </Row>
      </Group>
      <Group title={t("linko.mode.memory.title")} description={t("linko.mode.memory.description")}>
        <Row
          stacked
          label={t("linko.mode.memory.label")}
          hint={
            <>
              <span className="block">{t(`linko.mode.memory.hints.${mode.memory}`)}</span>
              {memoryFits && <span className="block text-ok">{t("linko.mode.memory.fits", { name: memoryName[memoryFits] })}</span>}
            </>
          }
        >
          <Segmented
            label={t("linko.mode.memory.label")}
            value={mode.memory}
            options={[
              { value: "normal", label: memoryName.normal },
              { value: "ram", label: memoryName.ram },
              { value: "all", label: memoryName.all },
            ] as const}
            onChange={(memory) => set({ memory })}
          />
        </Row>
      </Group>
      <Group title={t("linko.mode.speed.title")}>
        <Row label={t("linko.mode.speed.lessShadows")} hint={t("linko.mode.speed.lessShadowsHint")}>
          <Switch checked={mode.less_shadows} onCheckedChange={(less_shadows) => set({ less_shadows })} aria-label={t("linko.mode.speed.lessShadows")} />
        </Row>
        <Row label={t("linko.mode.speed.cap")} hint={t("linko.mode.speed.capHint")}>
          <Select
            label={t("linko.mode.speed.cap")}
            value={String(mode.fps_cap)}
            options={caps.map((fps) => ({ value: String(fps), label: fps === 0 ? t("linko.mode.speed.capNone") : t("linko.mode.speed.capValue", { fps: String(fps) }) }))}
            onChange={(value) => set({ fps_cap: Number(value) })}
          />
        </Row>
        <Row label={t("linko.mode.speed.panel")} hint={t("linko.mode.speed.panelHint")}>
          <Switch checked={mode.panel} onCheckedChange={(panel) => set({ panel })} aria-label={t("linko.mode.speed.panel")} />
        </Row>
      </Group>
      <Group title={t("linko.mode.controls.title")}>
        <Row label={t("linko.mode.controls.layout")} hint={t("linko.mode.controls.layoutHint")}>
          <Select
            label={t("linko.mode.controls.layout")}
            value={layout ?? "own"}
            options={[
              ...LAYOUTS.map((l) => ({ value: l.id as string, label: t(`linko.keys.layouts.${l.id}.title`) })),
              ...(layout === null ? [{ value: "own", label: t("linko.mode.controls.layoutOwn") }] : []),
            ]}
            onChange={(id) => {
              const chosen = LAYOUTS.find((l) => l.id === id)
              if (chosen) void run({ type: "set_linko_keys", keys: chosen.keys as Record<string, number> })
            }}
          />
          <Button size="sm" variant="ghost" onClick={() => setView("settings")}>
            {t("linko.mode.controls.layoutMore")}
          </Button>
        </Row>
        <Row label={t("linko.mode.controls.startKey")} hint={t("linko.mode.controls.startKeyHint")}>
          <Switch checked={mode.start_key} onCheckedChange={(start_key) => set({ start_key })} aria-label={t("linko.mode.controls.startKey")} />
        </Row>
        <Row label={t("linko.mode.controls.mouse")} hint={t("linko.mode.controls.mouseHint")}>
          <Switch checked={mode.mouse} onCheckedChange={(mouse) => set({ mouse })} aria-label={t("linko.mode.controls.mouse")} />
        </Row>
      </Group>
      <Group title={t("linko.mode.passes.title")} description={t("linko.mode.passes.description")}>
        <Row label={t("linko.mode.passes.skinning")}>
          <Switch checked={mode.skinning} onCheckedChange={(skinning) => set({ skinning })} aria-label={t("linko.mode.passes.skinning")} />
        </Row>
        <Row label={t("linko.mode.passes.rays")}>
          <Switch checked={mode.rays} onCheckedChange={(rays) => set({ rays })} aria-label={t("linko.mode.passes.rays")} />
        </Row>
      </Group>
      {onNvidia && <NvHeap />}
      <F1Settings />
    </div>
  )
}

/** "8 GB", rounded as Windows shows it; the unknown word when not known. */
function useGb() {
  const t = useT()
  return (gb: number | null | undefined) => (gb == null ? t("linko.mode.presets.unknownSize") : t("linko.mode.presets.gb", { n: String(Math.round(gb)) }))
}

/**
 * The ready-made sets: the player's PC as the launcher found it, what is worth knowing about it,
 * and one card per set with whom it is for, what it does and what to expect. The set that suits
 * the PC is marked; frame generation's set is shut on cards without it.
 */
function Presets({ mode, onPick }: { mode: LinkoMode; onPick(id: PresetId): void }) {
  const t = useT()
  const gb = useGb()
  const detected = useStore((s) => s.snap?.system ?? null)
  const spec = useStore((s) => s.snap?.settings)
  const system = useMemo(() => withSpec(detected, spec), [detected, spec])
  const card = cardOf(system)
  const suggested = suggestedPreset(system)
  const notes = notesFor(system)
  // Settings imported from a file, the choices not changed since: a set of the player's own.
  const [, redraw] = useReducer((n: number) => n + 1, 0)
  useEffect(() => {
    window.addEventListener("linko-f10-changed", redraw)
    return () => window.removeEventListener("linko-f10-changed", redraw)
  }, [])
  const imported = importedSet(readImported(localStorage.getItem(IMPORTED_KEY)), mode)
  const current = imported ? null : presetOf(mode)
  const noFramegen = framegenHere(card) === false
  const recommended = recommendedFor(system)
  // A build on larp: the recommendation is F10 settings (6x frame generation on every RTX card).
  const larp = useLarpBuild()
  const larpSet = larp ? larpRecommended(system) : null
  const larpMode = larpSet ? withLarpRecommended(mode, system) : null
  const applied = larpMode
    ? mode.dlss === larpMode.dlss && mode.framegen === larpMode.framegen
    : recommended != null && current === recommended.preset && mode.detail === recommended.detail
  const apply = async () => {
    if (larpSet && larpMode) {
      for (const [key, value] of Object.entries(larpSet)) await run({ type: "set_linko_menu", var: key, value })
      await run({ type: "set_linko_mode", mode: larpMode })
    } else if (recommended) {
      await run({ type: "set_linko_mode", mode: withRecommended(mode, recommended) })
    }
  }
  const maker = card ? ({ NVIDIA: "NVIDIA", AMD: "AMD", Intel: "Intel" } as Record<string, string>)[card.vendor] ?? t("linko.mode.presets.otherMaker") : null
  const note = (key: (typeof notes)[number]) =>
    ({
      amd: t("linko.mode.presets.notes.amd"),
      noNvidia: t("linko.mode.presets.notes.noNvidia"),
      noRtx: t("linko.mode.presets.notes.noRtx"),
      noFramegen: t("linko.mode.presets.notes.noFramegen"),
      lowVram: t("linko.mode.presets.notes.lowVram"),
      lowRam: t("linko.mode.presets.notes.lowRam", { ram: gb(system?.ram_gb) }),
      smallPageFile: t("linko.mode.presets.notes.smallPageFile", { commit: gb(system?.commit_limit_gb) }),
    })[key]
  const texts = (id: PresetId) =>
    ({
      light: [t("linko.mode.presets.light.title"), t("linko.mode.presets.light.who"), t("linko.mode.presets.light.what"), t("linko.mode.presets.light.expect")],
      balanced: [t("linko.mode.presets.balanced.title"), t("linko.mode.presets.balanced.who"), t("linko.mode.presets.balanced.what"), t("linko.mode.presets.balanced.expect")],
      smooth: [t("linko.mode.presets.smooth.title"), t("linko.mode.presets.smooth.who"), t("linko.mode.presets.smooth.what"), t("linko.mode.presets.smooth.expect")],
      quality: [t("linko.mode.presets.quality.title"), t("linko.mode.presets.quality.who"), t("linko.mode.presets.quality.what"), t("linko.mode.presets.quality.expect")],
      nodlss: [t("linko.mode.presets.nodlss.title"), t("linko.mode.presets.nodlss.who"), t("linko.mode.presets.nodlss.what"), t("linko.mode.presets.nodlss.expect")],
    })[id]
  return (
    <section className="space-y-3">
      <div className="px-1">
        <h3 className="text-body font-semibold text-fg">{t("linko.mode.presets.title")}</h3>
        <p className="mt-0.5 text-secondary text-fg-3">{t("linko.mode.presets.description")}</p>
      </div>
      <div className="flex items-start gap-3 rounded-lg border border-line bg-fill-1 px-4 py-3">
        <Cpu className="mt-0.5 size-4 shrink-0 text-fg-3" />
        <div className="min-w-0 flex-1 space-y-1.5">
          <p className="text-secondary text-fg-2">
            <span className="font-medium text-fg">{t("linko.mode.presets.yourPc")}: </span>
            {t("linko.mode.presets.pcLine", { gpu: card?.name || t("linko.mode.presets.unknownGpu"), vram: gb(card?.vram_gb), ram: gb(system?.ram_gb) })}
          </p>
          {recommended && (
            <div className="flex flex-wrap items-center gap-x-3 gap-y-2 pt-1">
              <p className="min-w-0 flex-1 text-secondary text-fg-2">
                <span className="font-medium text-fg">{t("linko.mode.presets.recommended")}: </span>
                {larpSet
                  ? t("linko.mode.presets.recommendedLarp", { maker: maker ?? "" })
                  : t("linko.mode.presets.recommendedLine", {
                      maker: maker ?? "",
                      preset: texts(recommended.preset)[0],
                      detail: t(`linko.mode.detail.names.${recommended.detail}`),
                    })}
              </p>
              <Button size="sm" variant={applied ? "ghost" : "primary"} disabled={applied} onClick={() => void apply()}>
                {applied ? t("linko.mode.presets.recommendedApplied") : t("linko.mode.presets.recommendedApply")}
              </Button>
            </div>
          )}
          {notes.map((key) => (
            <p key={key} className="flex items-start gap-2 text-secondary text-fg-2">
              <AlertTriangle className="mt-0.5 size-3.5 shrink-0 text-warn" />
              <span>{note(key)}</span>
            </p>
          ))}
        </div>
      </div>
      {current === null && <p className="px-1 text-secondary text-fg-3">{imported ? t("linko.mode.file.own", { file: imported }) : t("linko.mode.presets.own")}</p>}
      <div role="radiogroup" aria-label={t("linko.mode.presets.title")} className="grid gap-2 sm:grid-cols-2">
        {PRESETS.map((preset) => {
          const [title, who, what, expect] = texts(preset.id)
          const selected = current === preset.id
          const shut = preset.framegen && noFramegen
          return (
            <button
              key={preset.id}
              type="button"
              role="radio"
              aria-checked={selected}
              disabled={shut}
              onClick={() => onPick(preset.id)}
              className={cn(
                "flex flex-col gap-2 rounded-lg border px-4 py-3 text-left transition-colors duration-150",
                selected ? "border-accent/50 bg-accent-soft" : "border-line bg-fill-1",
                shut ? "cursor-not-allowed opacity-50" : !selected && "cursor-pointer hover:bg-fill-2",
              )}
            >
              <span className="flex items-center gap-2.5">
                <span className={cn("grid size-4 shrink-0 place-items-center rounded-full border", selected ? "border-accent bg-accent" : "border-fg-4")}>
                  {selected && <span className="size-1.5 rounded-full bg-white" />}
                </span>
                <span className="min-w-0 flex-1 text-body font-medium text-fg">{title}</span>
                {suggested === preset.id && (
                  <span className="shrink-0 rounded-full bg-fill-3 px-2 py-0.5 text-caption font-medium text-ok">{t("linko.mode.presets.suggested")}</span>
                )}
              </span>
              <span className="space-y-1 text-secondary">
                <span className="block text-fg-2"><span className="text-fg-3">{t("linko.mode.presets.who")}: </span>{who}</span>
                <span className="block text-fg-2"><span className="text-fg-3">{t("linko.mode.presets.what")}: </span>{what}</span>
                <span className="block text-fg-3"><span>{t("linko.mode.presets.expect")}: </span>{expect}</span>
                {shut && <span className="block text-warn">{t("linko.mode.presets.unavailable")}</span>}
              </span>
            </button>
          )
        })}
      </div>
    </section>
  )
}

/** The file a browser preview pretends to have picked (there is no file dialog there). */
const MOCK_FILE = "F10 пресет RTX 4060 - баланс.ini"

/**
 * F10's settings to and from a file, as F10's own export writes it (launcher/linko_share.rs): the
 * import shows what it changes before it writes `settings.ini`; the export saves what F10 has now,
 * with a line on this PC. A build on larp only: older builds have no such file.
 */
function F10File({ mode }: { mode: LinkoMode }) {
  const t = useT()
  const larp = useLarpBuild()
  const running = useStore((s) => Boolean(s.snap?.job.running))
  // A game that reads F10's files while it plays (build 0.48.33 and newer) takes an import now.
  const live = useStore((s) => Boolean(s.snap?.f10_sync?.live))
  const detected = useStore((s) => s.snap?.system ?? null)
  const spec = useStore((s) => s.snap?.settings)
  const card = cardOf(withSpec(detected, spec))
  const [pending, setPending] = useState<{ path: string; plan: F10Plan } | null>(null)
  const [busy, setBusy] = useState(false)
  // A whole profile (a ZIP): the parts the player takes of those it has.
  const [parts, setParts] = useState({ settings: true, keys: true, saves: true })
  if (!larp) return null
  const why = (e: unknown) => {
    const code = String(e)
    return code === "not_settings" ? t("linko.mode.file.notSettings") : code === "newer" ? t("linko.mode.file.newer") : code === "not_larp" ? t("linko.mode.file.notLarp") : code
  }
  const look = async (path: string, take: typeof parts) => {
    try {
      setPending({ path, plan: await act<F10Plan>({ type: "linko_settings_import", path, apply: false, ...take }) })
    } catch (e) {
      toast.error(t("linko.mode.file.failed"), { description: why(e) })
    }
  }
  const pick = async () => {
    const path = inTauri ? await pickFile(t("linko.mode.file.import"), [{ name: t("linko.mode.file.filterAny"), extensions: ["ini", "zip"] }]) : MOCK_FILE
    if (!path) return
    const all = { settings: true, keys: true, saves: true }
    setParts(all)
    await look(path, all)
  }
  const tick = (part: keyof typeof parts) => {
    if (!pending) return
    const next = { ...parts, [part]: !parts[part] }
    setParts(next)
    void look(pending.path, next)
  }
  const apply = async () => {
    if (!pending) return
    setBusy(true)
    try {
      const done = await act<F10Plan>({ type: "linko_settings_import", path: pending.path, apply: true, ...parts })
      if (done.changes.length) localStorage.setItem(IMPORTED_KEY, keepImported(pending.path, mode))
      window.dispatchEvent(new Event("linko-f10-changed"))
      toast.success(t("linko.mode.file.applied", { file: fileName(pending.path) }), { description: done.profile?.checkpoint ? t("linko.mode.file.checkpoint", { name: done.profile.checkpoint }) : undefined })
      setPending(null)
    } catch (e) {
      toast.error(t("linko.mode.file.failed"), { description: why(e) })
    } finally {
      setBusy(false)
    }
  }
  const save = async (profile: boolean) => {
    const path = inTauri
      ? await saveFile(
          t(profile ? "linko.mode.file.exportProfile" : "linko.mode.file.export"),
          t(profile ? "linko.mode.file.exportProfileName" : "linko.mode.file.exportName"),
          [profile ? { name: t("linko.mode.file.filterProfile"), extensions: ["zip"] } : { name: t("linko.mode.file.filter"), extensions: ["ini"] }],
        )
      : "mock.ini"
    if (!path) return
    try {
      const made = await act<{ parts: { settings: boolean; keys: boolean; saves: boolean } } | null>({ type: "linko_settings_export", path, profile })
      toast.success(t("linko.mode.file.exported", { file: fileName(path) }), { description: made && !made.parts.saves ? t("linko.mode.file.exportedNoSave") : undefined })
    } catch (e) {
      toast.error(t("linko.mode.file.failed"), { description: why(e) })
    }
  }
  const plan = pending?.plan
  const profile = plan?.profile
  // A profile's other parts are something to apply too, besides F10's changes.
  const more = Boolean(profile && ((profile.title && profile.take.settings) || profile.take.saves))
  const out = plan ? leftOut(plan) : null
  const shown = (v: string | null) => v ?? t("linko.mode.file.default")
  return (
    <>
      <div className="flex flex-wrap items-center gap-3 rounded-lg border border-line bg-fill-1 px-4 py-3">
        <div className="min-w-48 flex-1">
          <p className="text-body font-medium text-fg">{t("linko.mode.file.title")}</p>
          <p className="text-secondary text-fg-3">{t("linko.mode.file.description")}</p>
        </div>
        <div className="flex shrink-0 gap-2">
          <Button size="sm" disabled={running && !live} onClick={() => void pick()}><Download />{t("linko.mode.file.import")}</Button>
          <Button size="sm" variant="ghost" onClick={() => void save(false)}><Upload />{t("linko.mode.file.export")}</Button>
          <Button size="sm" variant="ghost" title={t("linko.mode.file.exportProfileHint")} onClick={() => void save(true)}><Upload />{t("linko.mode.file.exportProfile")}</Button>
        </div>
      </div>
      <Dialog
        open={!!pending}
        onOpenChange={(open) => !open && setPending(null)}
        title={t("linko.mode.file.importTitle")}
        description={pending ? t("linko.mode.file.from", { file: fileName(pending.path) }) : undefined}
        footer={
          <>
            <Button variant="ghost" onClick={() => setPending(null)}>{t("common.cancel")}</Button>
            <Button variant="primary" disabled={busy || (!plan?.changes.length && !more)} onClick={() => void apply()}>{t("linko.mode.file.apply")}</Button>
          </>
        }
      >
        {plan && out && (
          <div className="space-y-3 text-secondary">
            {profile && (
              <div className="space-y-1 rounded-md border border-line bg-fill-1 px-3 py-2">
                <p className="text-fg-2">{t("linko.mode.file.profileParts")}</p>
                {(["settings", "keys", "saves"] as const).map((part) => (
                  <label key={part} className={profile.has[part] ? "flex items-center gap-2 text-fg" : "flex items-center gap-2 text-fg-4"}>
                    <input type="checkbox" checked={profile.has[part] && parts[part]} disabled={!profile.has[part] || busy} onChange={() => tick(part)} />
                    <span>{t(`linko.mode.file.part.${part}`)}{!profile.has[part] && ` ${t("linko.mode.file.partMissing")}`}</span>
                  </label>
                ))}
                {profile.title && profile.take.settings && <p className="text-fg-3">{t("linko.mode.file.profileTitle")}</p>}
                {profile.take.saves && <p className="text-fg-3">{t("linko.mode.file.profileSaves", { name: fileName(pending?.path ?? "").replace(/\.zip$/i, "") })}</p>}
              </div>
            )}
            {plan.changes.length ? (
              <>
                <p className="text-fg-2">{t("linko.mode.file.changes", { count: plan.changes.length })}</p>
                <ul className="max-h-72 space-y-1 overflow-y-auto rounded-md border border-line bg-fill-1 px-3 py-2 font-mono text-caption" aria-label={t("linko.mode.file.changesList")} data-selectable>
                  {plan.changes.map((c) => (
                    <li key={c.key} className="flex flex-wrap gap-x-2">
                      <span className="text-fg">{c.place === "settings" ? c.key : `${c.place}.${c.key}`}</span>
                      <span className="text-fg-4">{shown(c.from)} →</span>
                      <span className="text-accent-fg">{shown(c.to)}</span>
                    </li>
                  ))}
                </ul>
              </>
            ) : (
              <p className="text-fg-2">{t("linko.mode.file.nothing")}</p>
            )}
            {plan.same > 0 && <p className="text-fg-3">{t("linko.mode.file.same", { count: plan.same })}</p>}
            {out.machine > 0 && <p className="text-fg-3">{t("linko.mode.file.machine", { count: out.machine })}</p>}
            {out.invalid > 0 && <p className="text-fg-3">{t("linko.mode.file.invalid", { count: out.invalid, keys: plan.skipped.filter(([, w]) => w === "value").map(([k]) => k.replace(/^settings\./, "")).join(", ") })}</p>}
            {out.unknown > 0 && <p className="text-fg-3">{t("linko.mode.file.unknown", { count: out.unknown })}</p>}
            {out.kept > 0 && <p className="text-fg-3">{t("linko.mode.file.kept", { count: out.kept, keys: plan.kept.join(", ") })}</p>}
            {plan.table.length > 0 && <p className="text-fg-3">{t("linko.mode.file.table", { count: plan.table.length, keys: plan.table.join(", ") })}</p>}
            {plan.yours.length > 0 && <p className="text-fg-3">{t("linko.mode.file.yours", { count: plan.yours.length, keys: plan.yours.join(", ") })}</p>}
            {plan.fixed.length > 0 && <p className="text-warn">{t("linko.mode.file.fixed", { keys: plan.fixed.join(", ") })}</p>}
            {plan.playing && (
              <p className="text-warn">
                {plan.later.length > 0 ? t("linko.mode.file.playing", { count: plan.later.length, keys: plan.later.join(", ") }) : t("linko.mode.file.playingAll")}
              </p>
            )}
            {plan.playing && plan.untested_now.length > 0 && (
              <p className="text-warn">{t("linko.mode.file.untestedNow", { count: plan.untested_now.length, keys: plan.untested_now.join(", ") })}</p>
            )}
            {mvfgRisky(card, plan.frames[0], plan.frames[1]) && <p className="text-warn">{t("linko.mvfg.risk", { generation: plan.frames[1] ?? "" })}</p>}
            <p className="text-fg-3">{t("linko.mode.file.next")}</p>
          </div>
        )}
      </Dialog>
    </>
  )
}

import { AlertTriangle, RotateCcw, Search } from "lucide-react"
import { useCallback, useEffect, useMemo, useState } from "react"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Input } from "@/components/ui/input"
import { Select } from "@/components/ui/select"
import { useLocale, useT } from "@/i18n"
import { act } from "@/lib/api"
import { withSpec } from "@/lib/compat"
import { cardOf, mvfgRisky } from "@/lib/linko-presets"
import { menuHelp, menuText } from "@/lib/menu-text"
import { run, useStore } from "@/lib/store"
import type { LinkoMenuRow, LinkoMenuValue, LinkoMenuView, LinkoNvView } from "@/lib/types"
import { cn } from "@/lib/utils"

/** A select's stand-in for the empty value ("not set"): the list cannot hold an empty one. */
const UNSET = "__unset__"

/** How often the list is read again while the tab is open: F1 in a running game writes the file. */
const REFRESH_MS = 3000

/**
 * The F1 menu's settings on the Mode tab: the rows the build's runner lists (build 0.22 and newer),
 * page by page, each with what it does and what the next start gives it. A change is written to
 * the file F1 saves in, so the game's menu and this list show one value.
 */
export function F1Settings() {
  const t = useT()
  const locale = useLocale()
  const language = locale.startsWith("ru") ? "ru" : "en"
  const running = useStore((s) => Boolean(s.snap?.job.running))
  const live = useStore((s) => Boolean(s.snap?.f10_sync?.live))
  const detected = useStore((s) => s.snap?.system ?? null)
  const spec = useStore((s) => s.snap?.settings)
  const card = cardOf(withSpec(detected, spec))
  const [view, setView] = useState<LinkoMenuView | null>(null)
  const [query, setQuery] = useState("")
  const load = useCallback(async () => {
    try {
      setView(await act<LinkoMenuView>({ type: "linko_menu", language }))
    } catch {
      // Kept as it was; the next look tries again.
    }
  }, [language])
  useEffect(() => {
    void load()
  }, [load])
  useEffect(() => {
    const id = window.setInterval(() => void load(), view?.state === "loading" ? 700 : REFRESH_MS)
    const onFocus = () => void load()
    window.addEventListener("focus", onFocus)
    // An import of F10's settings from a file (graphics-tab.tsx) wrote them.
    window.addEventListener("linko-f10-changed", onFocus)
    return () => {
      window.clearInterval(id)
      window.removeEventListener("focus", onFocus)
      window.removeEventListener("linko-f10-changed", onFocus)
    }
  }, [load, view?.state])
  const set = async (row: LinkoMenuRow, value: string | null) => {
    await run({ type: "set_linko_menu", var: row.var, value })
    await load()
  }
  const pages = useMemo(() => {
    const wanted = query.trim().toLocaleLowerCase()
    const out: { label: string; rows: LinkoMenuRow[] }[] = []
    for (const row of view?.items ?? []) {
      const text = `${row.label} ${row.help.join(" ")} ${row.var}`.toLocaleLowerCase()
      if (wanted && !text.includes(wanted)) continue
      const page = out.find((p) => p.label === row.page_label)
      if (page) page.rows.push(row)
      else out.push({ label: row.page_label, rows: [row] })
    }
    return out
  }, [view, query])
  const changed = Object.values(view?.values ?? {}).filter((v) => v.from === "f1").length
  // MVFG above 2x on an RTX 20 or 30 (lib/linko-presets.ts `mvfgRisky`).
  const generation = view?.values?.frame_generation?.value || null
  const risky = mvfgRisky(card, view?.values?.frame_generator?.value || null, generation)
  // A build on larp: its F10 menu and settings.ini, every change written there.
  const larp = view?.format === "larp-ini"
  return (
    <section className="space-y-3">
      <div className="flex items-end justify-between gap-4 px-1">
        <div>
          <h3 className="text-body font-semibold text-fg">{t(larp ? "linko.mode.f1.titleF10" : "linko.mode.f1.title")}</h3>
          <p className="mt-0.5 text-secondary text-fg-3">{t(larp ? "linko.mode.f1.descriptionF10" : "linko.mode.f1.description")}</p>
        </div>
      </div>
      {!larp && <p className="px-1 text-secondary text-fg-3">{t("linko.mode.f1.restarts")}</p>}
      {view?.state !== "ready" ? (
        <div className="rounded-lg border border-line bg-fill-1 px-4 py-3 text-secondary text-fg-2">
          {view?.state === "not_installed"
            ? t("linko.mode.f1.notInstalled")
            : view?.state === "old_build"
              ? t("linko.mode.f1.oldBuild")
              : t("linko.mode.f1.loading")}
        </div>
      ) : (
        <>
          {running && (
            <p className="flex items-start gap-2 px-1 text-secondary text-fg-2">
              <AlertTriangle className="mt-0.5 size-3.5 shrink-0 text-warn" />
              <span>{t(live ? "linko.mode.f1.runningLive" : "linko.mode.f1.running")}</span>
            </p>
          )}
          {risky && (
            <p className="flex items-start gap-2 px-1 text-secondary text-warn">
              <AlertTriangle className="mt-0.5 size-3.5 shrink-0" />
              <span>{t("linko.mvfg.risk", { generation: generation ?? "" })}</span>
            </p>
          )}
          <div className="flex flex-wrap items-center gap-3 px-1">
            <div className="relative min-w-60 flex-1">
              <Search className="pointer-events-none absolute top-1/2 left-2.5 size-3.5 -translate-y-1/2 text-fg-3" />
              <Input value={query} onChange={(e) => setQuery(e.target.value)} placeholder={t("linko.mode.f1.search")} aria-label={t("linko.mode.f1.search")} className="pl-8" />
            </div>
            <span className="text-secondary text-fg-3">{t("linko.mode.f1.count", { n: String(view.items?.length ?? 0) })}</span>
            <Button size="sm" variant="ghost" disabled={changed === 0} title={t("linko.mode.f1.resetAllHint")} onClick={() => void run({ type: "reset_linko_menu" }).then(load)}>
              <RotateCcw className="size-3.5" />
              {t("linko.mode.f1.resetAll")}
            </Button>
          </div>
          {pages.length === 0 && <p className="px-1 text-secondary text-fg-3">{t("linko.mode.f1.none")}</p>}
          {pages.map((page) => (
            <Group key={page.label} title={menuText(page.label)}>
              {page.rows.map((row) => (
                <F1Row key={row.var} row={row} now={view.values?.[row.var]} onSet={(value) => void set(row, value)} />
              ))}
            </Group>
          ))}
        </>
      )}
    </section>
  )
}

function F1Row({ row, now, onSet }: { row: LinkoMenuRow; now: LinkoMenuValue | undefined; onSet(value: string | null): void }) {
  const t = useT()
  const value = now?.value ?? ""
  const options = row.values.map((v) => ({ value: v.value === "" ? UNSET : v.value, label: menuText(v.label) }))
  // A value the list does not hold (set in Launch options, or by the build's table) is shown as it is.
  if (!row.values.some((v) => v.value === value)) options.push({ value: value === "" ? UNSET : value, label: value })
  const from = now?.from ?? "default"
  const fromText = {
    options: t("linko.mode.f1.from.options"),
    f1: t("linko.mode.f1.from.f1"),
    build: t("linko.mode.f1.from.build"),
    default: t("linko.mode.f1.from.default"),
  }[from]
  return (
    <Row
      label={
        <span className="flex flex-wrap items-center gap-2">
          {menuText(row.label)}
          {row.live && <span className="rounded-full bg-fill-3 px-2 py-0.5 text-caption text-fg-2">{t("linko.mode.f1.live")}</span>}
          {from === "f1" && <span className="rounded-full bg-accent-soft px-2 py-0.5 text-caption text-accent-fg">{t("linko.mode.f1.changed")}</span>}
        </span>
      }
      hint={
        <>
          {row.help.length > 0 && <span className="block">{menuHelp(row.help)}</span>}
          <span className={cn("block", from === "options" ? "text-warn" : "text-fg-4")}>{fromText}</span>
        </>
      }
    >
      {from === "f1" && (
        <Button size="sm" variant="ghost" title={t("linko.mode.f1.resetHint")} onClick={() => onSet(null)}>
          {t("linko.mode.f1.reset")}
        </Button>
      )}
      <Select label={menuText(row.label)} value={value === "" ? UNSET : value} options={options} onChange={(v) => onSet(v === UNSET ? "" : v)} className="max-w-64" />
    </Row>
  )
}

/** Whether the installed build is on larp (its runner lists F10's settings.ini rows). */
export function useLarpBuild(): boolean {
  const locale = useLocale()
  const language = locale.startsWith("ru") ? "ru" : "en"
  const [larp, setLarp] = useState(false)
  useEffect(() => {
    let live = true
    const look = async () => {
      try {
        const view = await act<LinkoMenuView>({ type: "linko_menu", language })
        if (!live) return
        if (view.state === "loading") window.setTimeout(() => void look(), 700)
        else setLarp(view.format === "larp-ini")
      } catch {
        // Not known: as a build of before.
      }
    }
    void look()
    return () => {
      live = false
    }
  }, [language])
  return larp
}

/**
 * NVIDIA's shader heap for the build: what the driver gives the runner now, and buttons that set
 * it to 1 or 2 GB or remove the launcher's profile (Windows asks for administrator rights).
 */
export function NvHeap() {
  const t = useT()
  const [view, setView] = useState<LinkoNvView | null>(null)
  const running = useStore((s) => Boolean(s.snap?.job.running))
  const load = useCallback(async (again: boolean) => {
    try {
      setView(await act<LinkoNvView>({ type: "linko_nv_status", again }))
    } catch {
      // Kept as it was.
    }
  }, [])
  useEffect(() => {
    void load(false)
  }, [load])
  useEffect(() => {
    if (view?.state !== "busy") return
    const id = window.setInterval(() => void load(false), 1000)
    return () => window.clearInterval(id)
  }, [load, view?.state])
  const change = async (mb: number | null) => {
    await run({ type: "set_linko_nv_heap", mb })
    setView({ state: "busy" })
  }
  const busy = view?.state === "busy"
  const now =
    view?.state === "ready"
      ? view.mb != null && view.mb !== 512
        ? t("linko.mode.nv.now", { mb: String(view.mb) })
        : t("linko.mode.nv.nowDriver")
      : busy
        ? t("linko.mode.nv.busy")
        : view?.state === "old_build"
          ? t("linko.mode.nv.oldBuild")
          : view?.state === "failed"
            ? t("linko.mode.nv.failed", { error: view.error ?? "" })
            : t("linko.mode.nv.unknown")
  const note =
    view?.note === "done" ? t("linko.mode.nv.done") : view?.note === "cancelled" ? t("linko.mode.nv.cancelled") : view?.note === "failed" ? t("linko.mode.nv.failed", { error: view.error ?? "" }) : null
  return (
    <Group title={t("linko.mode.nv.title")} description={t("linko.mode.nv.description")}>
      <Row stacked label={now} hint={note ?? undefined}>
        <div className="flex flex-wrap gap-2">
          <Button size="sm" variant="primary" disabled={busy || running || view?.mb === 1024} onClick={() => void change(1024)}>
            {t("linko.mode.nv.set1")}
          </Button>
          <Button size="sm" variant="ghost" disabled={busy || running || view?.mb === 2048} onClick={() => void change(2048)}>
            {t("linko.mode.nv.set2")}
          </Button>
          <Button size="sm" variant="ghost" disabled={busy || running} onClick={() => void change(null)}>
            {t("linko.mode.nv.remove")}
          </Button>
          <Button size="sm" variant="ghost" disabled={busy} onClick={() => void load(true)}>
            {t("linko.mode.nv.check")}
          </Button>
        </div>
      </Row>
    </Group>
  )
}

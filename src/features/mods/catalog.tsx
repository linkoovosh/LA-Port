import { useCallback, useEffect, useMemo, useState } from "react"
import { Download, ExternalLink, ImageOff, RefreshCw, Search, ShieldAlert, Star, Trash2 } from "lucide-react"
import { Button } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { Spinner } from "@/components/ui/spinner"
import { Switch } from "@/components/ui/switch"
import { useT } from "@/i18n"
import { fileSrc, openUrl } from "@/lib/api"
import { run } from "@/lib/store"
import type { PortwatchMod, PortwatchView } from "@/lib/types"
import { cn } from "@/lib/utils"

/** PortWatch's categories, in the order the chips show them (launchers are left out by the launcher). */
const CATEGORIES = ["menus", "multiplayer", "fun", "hooks", "graphics", "fixes", "other"] as const
type Category = (typeof CATEGORIES)[number]
/** The text key of a category ("other" is a plural form's name to the texts' check). */
const label = (c: string) => (c === "other" ? "rest" : c) as Exclude<Category, "other"> | "rest" | "all"

/** The list from PortWatch: asks again while the page is open (installs and pictures arrive in the background). */
export function usePortwatch() {
  const [view, setView] = useState<PortwatchView | null>(null)
  const load = useCallback(async (again = false) => {
    const next = await run<PortwatchView>({ type: "portwatch_mods", again })
    if (next) setView(next)
  }, [])
  useEffect(() => {
    void load()
    const timer = window.setInterval(() => void load(), 3000)
    return () => window.clearInterval(timer)
  }, [load])
  return { view, load }
}

/** A picture kept by the launcher on disk, as the window shows it; a quiet placeholder without one. */
export function ModPicture({ path, alt, className }: { path: string | null | undefined; alt: string; className?: string }) {
  const [src, setSrc] = useState<string | null>(null)
  const [broken, setBroken] = useState(false)
  useEffect(() => {
    let live = true
    setBroken(false)
    if (path) void fileSrc(path).then((s) => live && setSrc(s))
    else setSrc(null)
    return () => {
      live = false
    }
  }, [path])
  return (
    <div className={cn("relative overflow-hidden bg-fill-2", className)}>
      {src && !broken ? (
        <img src={src} alt={alt} loading="lazy" draggable={false} onError={() => setBroken(true)} className="size-full object-cover" />
      ) : (
        <div className="grid size-full place-items-center text-fg-4">
          <ImageOff className="size-6" />
        </div>
      )}
    </div>
  )
}

/** The repository (`owner/name`) of a GitHub address, for matching a card of ours to PortWatch's entry. */
export function repoOf(url: string) {
  const m = /github\.com\/([^/]+\/[^/#?]+)/i.exec(url)
  return m ? m[1].toLowerCase() : null
}

/** Every mod of PortWatch's list but the launchers, as cards with pictures; ours are on their own cards above. */
export function PortwatchCatalog({ view, load }: { view: PortwatchView | null; load: (again?: boolean) => Promise<void> }) {
  const t = useT()
  const [category, setCategory] = useState<Category | "all">("all")
  const [query, setQuery] = useState("")
  const [sort, setSort] = useState<"stars" | "today">("stars")
  const shown = useMemo(() => {
    const q = query.trim().toLowerCase()
    return (view?.mods ?? [])
      .filter((m) => !m.ours)
      .filter((m) => category === "all" || m.category === category)
      .filter((m) => !q || `${m.name} ${m.repo} ${m.lead ?? ""}`.toLowerCase().includes(q))
      .sort((a, b) => (sort === "today" ? b.today - a.today || b.stars - a.stars : b.stars - a.stars))
  }, [view, category, query, sort])
  const counts = useMemo(() => {
    const c: Record<string, number> = {}
    for (const m of view?.mods ?? []) if (!m.ours) c[m.category] = (c[m.category] ?? 0) + 1
    return c
  }, [view])
  const act = async (action: Parameters<typeof run>[0]) => {
    await run(action)
    await load()
  }
  return (
    <section className="space-y-4" aria-label={t("mods.catalog.title")}>
      <header className="space-y-1.5">
        <div className="flex items-center gap-2">
          <h2 className="font-display text-title font-bold tracking-[-0.01em] text-fg">{t("mods.catalog.title")}</h2>
          <Button size="icon-sm" variant="ghost" className="ml-auto" title={t("mods.catalog.refresh")} aria-label={t("mods.catalog.refresh")} disabled={view?.busy} onClick={() => void load(true)}>
            {view?.busy ? <Spinner className="size-3.5" /> : <RefreshCw />}
          </Button>
        </div>
        <p className="text-secondary text-fg-3">{t("mods.catalog.description")}</p>
        <p className="flex gap-2 rounded-lg border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">
          <ShieldAlert className="mt-0.5 size-4 shrink-0 text-warn" />
          <span>{t("mods.catalog.unchecked")}</span>
        </p>
        {view?.error && <p className="text-secondary text-warn">{t("mods.catalog.error", { error: view.error })}</p>}
      </header>

      <div className="flex flex-wrap items-center gap-2">
        <div className="relative min-w-[200px] flex-1">
          <Search className="pointer-events-none absolute top-1/2 left-2.5 size-3.5 -translate-y-1/2 text-fg-4" />
          <Input value={query} onChange={(e) => setQuery(e.target.value)} placeholder={t("mods.catalog.search")} className="pl-8" aria-label={t("mods.catalog.search")} />
        </div>
        <div className="flex rounded-md bg-fill-2 p-0.5 text-caption">
          {(["stars", "today"] as const).map((s) => (
            <button key={s} type="button" onClick={() => setSort(s)} className={cn("cursor-pointer rounded px-2.5 py-1 font-medium transition-colors", sort === s ? "bg-fill-4 text-fg" : "text-fg-3 hover:text-fg")}>
              {t(`mods.catalog.sort.${s}`)}
            </button>
          ))}
        </div>
      </div>
      <div className="flex flex-wrap gap-1.5" role="tablist">
        {(["all", ...CATEGORIES] as const)
          .filter((c) => c === "all" || counts[c])
          .map((c) => (
            <button
              key={c}
              type="button"
              role="tab"
              aria-selected={category === c}
              onClick={() => setCategory(c)}
              className={cn(
                "cursor-pointer rounded-full border px-3 py-1 text-caption font-medium transition-colors",
                category === c ? "border-accent/60 bg-accent/15 text-accent-fg" : "border-line text-fg-2 hover:bg-fill-2 hover:text-fg",
              )}
            >
              {t(`mods.catalog.category.${label(c)}`)}
              {c !== "all" && <span className="ml-1.5 text-fg-4">{counts[c]}</span>}
            </button>
          ))}
      </div>

      {!view ? (
        <div className="flex justify-center py-10">
          <Spinner />
        </div>
      ) : shown.length === 0 ? (
        <p className="py-8 text-center text-secondary text-fg-3">{view.mods.length === 0 ? t("mods.catalog.empty") : t("mods.catalog.none")}</p>
      ) : (
        <ul role="list" className="grid grid-cols-1 gap-3 sm:grid-cols-2">
          {shown.map((m) => (
            <li key={m.repo}>
              <CatalogCard mod={m} act={act} />
            </li>
          ))}
        </ul>
      )}
    </section>
  )
}

function CatalogCard({ mod, act }: { mod: PortwatchMod; act: (a: Parameters<typeof run>[0]) => Promise<void> }) {
  const t = useT()
  const s = mod.state
  const [confirming, setConfirming] = useState(false)
  const update = s?.installed && s.latest && s.latest !== s.installed ? s.latest : null
  const url = `https://github.com/${mod.repo}`
  const larp = mod.works.find((w) => /larp/i.test(w.name))
  return (
    <article className={cn("flex h-full flex-col overflow-hidden rounded-xl border border-line bg-fill-1 transition-colors", s?.enabled && "border-accent/50")}>
      <ModPicture path={mod.picture} alt={mod.name} className="aspect-[16/9] w-full" />
      <div className="flex flex-1 flex-col gap-2 p-3.5">
        <div className="flex items-start gap-2">
          <h3 className="min-w-0 flex-1 text-body leading-snug font-semibold text-fg">{mod.name}</h3>
          <span className="inline-flex shrink-0 items-center gap-1 text-caption text-fg-3" title={t("mods.catalog.stars")}>
            <Star className="size-3.5 fill-current text-warn" /> {mod.stars}
          </span>
        </div>
        <div className="flex flex-wrap items-center gap-1.5 text-caption">
          <span className="rounded-full bg-fill-3 px-2 py-0.5 font-medium text-fg-2">{t(`mods.catalog.category.${label(mod.category)}`)}</span>
          {mod.licence && <span className="text-fg-3">{mod.licence}</span>}
          {mod.release && <span className="text-fg-3">· {mod.release}</span>}
          {mod.today > 0 && <span className="text-ok">+{mod.today}</span>}
        </div>
        {mod.lead && <p className="line-clamp-3 text-secondary text-fg-2">{mod.lead}</p>}
        {larp && <p className="text-caption text-fg-3">{t("mods.catalog.works", { name: larp.name, yes: larp.yes, n: larp.n })}</p>}
        {s?.error && <p className="text-caption text-bad">{s.error}</p>}
        <div className="mt-auto flex flex-wrap items-center gap-1.5 pt-1">
          {s?.busy ? (
            <Button size="sm" disabled>
              <Spinner className="size-3.5" /> {t("mods.card.installing")}
            </Button>
          ) : !s?.installed ? (
            mod.release ? (
              <Button size="sm" variant="primary" onClick={() => void act({ type: "install_mod", id: mod.id })}>
                <Download /> {t("mods.card.install")}
              </Button>
            ) : (
              <span className="text-caption text-fg-3">{t("mods.catalog.noRelease")}</span>
            )
          ) : (
            <>
              <label className="flex items-center gap-2 text-secondary text-fg-2">
                <Switch checked={s.enabled} onCheckedChange={(on) => void act({ type: "set_mod_enabled", id: mod.id, enabled: on })} aria-label={t("mods.card.on")} />
                {t("mods.card.on")}
              </label>
              {update && (
                <Button size="sm" onClick={() => void act({ type: "install_mod", id: mod.id })}>
                  <RefreshCw /> {t("mods.card.update", { tag: update })}
                </Button>
              )}
            </>
          )}
          <Button size="sm" variant="ghost" onClick={() => void openUrl(url)}>
            <ExternalLink /> GitHub
          </Button>
          {s?.installed && !s.busy && (
            confirming ? (
              <span className="ml-auto flex items-center gap-1.5">
                <Button size="sm" variant="danger" onClick={() => void act({ type: "remove_mod", id: mod.id }).then(() => setConfirming(false))}>
                  {t("mods.card.remove")}
                </Button>
                <Button size="sm" variant="ghost" onClick={() => setConfirming(false)}>
                  {t("common.cancel")}
                </Button>
              </span>
            ) : (
              <Button size="icon-sm" variant="ghost" className="ml-auto text-fg-3 hover:text-bad" title={t("mods.card.remove")} aria-label={t("mods.card.remove")} onClick={() => setConfirming(true)}>
                <Trash2 />
              </Button>
            )
          )}
        </div>
      </div>
    </article>
  )
}

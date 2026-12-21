import { useCallback, useEffect, useState } from "react"
import { AlertTriangle, Copy, Download, ExternalLink, Globe, RefreshCw, Trash2, Users } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Input } from "@/components/ui/input"
import { Spinner } from "@/components/ui/spinner"
import { Switch } from "@/components/ui/switch"
import { useT } from "@/i18n"
import { openUrl } from "@/lib/api"
import { run } from "@/lib/store"
import type { ModsView as Mods, ModView } from "@/lib/types"
import { cn } from "@/lib/utils"
import { MurchatPanel, ReportsPanel } from "./murchat-panel"
import { ServerPanel } from "./server-panel"
import { OnlineSetup } from "./online-setup"
import { ModPicture, PortwatchCatalog, repoOf, usePortwatch } from "./catalog"

/** What PortWatch's testers say of each mod on LarpCity (larp), 9 Dec 2026: yes of n. */
const TESTED: Record<string, [number, number]> = {
  kerosene: [7, 8],
  vise: [5, 5],
  modmee: [1, 1],
  "protagonist-swap": [2, 4],
  vicemon: [1, 1],
}

type ItemId = "kerosene-multi" | "kerosene" | "vise" | "modmee" | "protagonist-swap" | "vicemon" | "menyoo" | "meritline"

/** The Mods page: the catalogue the launcher ships, and the Multiplayer panel once it is installed. */
export function ModsView() {
  const t = useT()
  const [mods, setMods] = useState<Mods | null>(null)
  const load = useCallback(async () => {
    const view = await run<Mods>({ type: "mods" })
    if (view) setMods(view)
  }, [])
  // The installs run in the background and the game writes its multiplayer state every second:
  // the page asks again while it is open.
  useEffect(() => {
    void load()
    const timer = window.setInterval(() => void load(), 2000)
    return () => window.clearInterval(timer)
  }, [load])
  const act = async (action: Parameters<typeof run>[0]) => {
    const view = await run<Mods>(action)
    if (view) setMods(view)
  }
  const byId = (id: string) => mods?.mods.find((m) => m.id === id)
  const portwatch = usePortwatch()
  const pictureOf = (source: string) => portwatch.view?.mods.find((p) => p.repo.toLowerCase() === repoOf(source))?.picture ?? null
  // No online panels in the single-player launcher (an older launcher sends no flag: shown).
  const online = Boolean(mods?.murchat) && mods?.online !== false
  return (
    <div className="h-full overflow-y-auto">
      <div data-tauri-drag-region="deep" className="drag h-12" />
      <div className="mx-auto max-w-[860px] space-y-8 px-10 pb-16">
        <header className="space-y-2">
          <h1 className="font-display text-page font-bold tracking-[-0.02em] text-fg">{t("mods.title")}</h1>
          <p className="text-body text-fg-3">{t("mods.intro")}</p>
          <p className="flex gap-2 rounded-lg border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">
            <AlertTriangle className="mt-0.5 size-4 shrink-0 text-warn" />
            <span>
              {t("mods.warning")} {t("mods.f5")}
            </span>
          </p>
          {mods && !mods.build_installed && <p className="text-secondary text-warn">{t("mods.noBuild")}</p>}
        </header>

        {!mods ? (
          <div className="flex justify-center py-10">
            <Spinner />
          </div>
        ) : (
          <>
            {online && <OnlinePanel mods={mods} onChange={setMods} />}
            {online && <ServerPanel mods={mods} onChange={setMods} />}
            {online && <ReportsPanel mods={mods} onChange={setMods} />}
            <div className="space-y-3">
              {mods.mods.map((m) => (
                <ModCard key={m.id} mod={m} picture={pictureOf(m.source)} names={(ids) => ids.map((id) => byId(id)?.name ?? id).join(", ")} act={act} />
              ))}
            </div>
            <PortwatchCatalog view={portwatch.view} load={portwatch.load} />
          </>
        )}
      </div>
    </div>
  )
}

function ModCard({ mod, picture, names, act }: { mod: ModView; picture: string | null; names: (ids: string[]) => string; act: (a: Parameters<typeof run>[0]) => Promise<void> }) {
  const t = useT()
  const id = mod.id as ItemId
  const tested = TESTED[mod.id]
  const [confirming, setConfirming] = useState(false)
  const update = mod.installed && mod.latest && mod.latest !== mod.installed ? mod.latest : null
  const newest = Boolean(mod.installed && mod.latest && mod.latest === mod.installed)
  const unchecked = Boolean(mod.installed && !mod.latest && mod.checked && !mod.busy)
  return (
    <section className={cn("rounded-lg border border-line bg-fill-1 p-4", mod.enabled && "border-accent/40")} aria-label={t(`mods.items.${id}.title`)}>
      <div className="flex items-start gap-4">
        <ModPicture path={picture} alt={mod.name} className="hidden aspect-[16/9] w-44 shrink-0 rounded-lg sm:block" />
        <div className="min-w-0 flex-1 space-y-1">
          <h2 className="flex flex-wrap items-center gap-2 text-body font-semibold text-fg">
            {t(`mods.items.${id}.title`)}
            {mod.network && (
              <span className="inline-flex items-center gap-1 rounded-full bg-fill-3 px-2 py-0.5 text-caption font-medium text-fg-2">
                <Globe className="size-3" /> {t("mods.card.network")}
              </span>
            )}
            {mod.installed && <span className="text-caption font-normal text-fg-3">{t("mods.card.version", { tag: mod.installed })}</span>}
            {newest && <span className="rounded-full bg-ok/15 px-2 py-0.5 text-caption font-medium text-ok">{t("mods.card.newest")}</span>}
            {update && <span className="rounded-full bg-accent/15 px-2 py-0.5 text-caption font-medium text-accent-fg">{t("mods.card.newer", { tag: update })}</span>}
          </h2>
          {mod.author && (
            <p className="text-secondary text-fg-3">
              <button type="button" className="cursor-pointer underline decoration-dotted underline-offset-2 hover:text-fg" onClick={() => void openUrl(mod.author_url ?? mod.source)}>
                {t("mods.card.by", { name: mod.name, author: mod.author })}
              </button>
            </p>
          )}
          <p className="text-secondary text-fg-2">{t(`mods.items.${id}.what`)}</p>
          <p className="text-secondary text-fg-3">{t(`mods.items.${id}.keys`)}</p>
          <p className="text-secondary text-fg-3">{t(`mods.items.${id}.note`)}</p>
          {mod.requires.length > 0 && <p className="text-secondary text-fg-3">{t("mods.card.needs", { names: names(mod.requires) })}</p>}
          {tested && <p className="text-caption text-fg-3">{t("mods.card.tested", { yes: tested[0], n: tested[1] })}</p>}
          {unchecked && <p className="text-caption text-fg-3">{t("mods.card.unchecked")}</p>}
          {mod.error && <p className="text-secondary text-bad">{mod.error}</p>}
        </div>
        {mod.installed && (
          <label className="flex shrink-0 items-center gap-2 text-secondary text-fg-2">
            {t("mods.card.on")}
            <Switch checked={mod.enabled} disabled={mod.busy} onCheckedChange={(on) => void act({ type: "set_mod_enabled", id: mod.id, enabled: on })} aria-label={t("mods.card.on")} />
          </label>
        )}
      </div>
      <div className="mt-3 flex flex-wrap items-center gap-2">
        {mod.busy ? (
          <Button size="sm" disabled>
            <Spinner className="size-3.5" /> {t("mods.card.installing")}
          </Button>
        ) : !mod.installed ? (
          <Button size="sm" variant="primary" onClick={() => void act({ type: "install_mod", id: mod.id })}>
            <Download /> {t("mods.card.install")}
          </Button>
        ) : (
          update && (
            <Button size="sm" onClick={() => void act({ type: "install_mod", id: mod.id })}>
              <RefreshCw /> {t("mods.card.update", { tag: update })}
            </Button>
          )
        )}
        <Button size="sm" variant="ghost" onClick={() => void openUrl(mod.source)}>
          <ExternalLink /> {t("mods.card.source")} ({mod.licence || t("mods.card.noLicence")})
        </Button>
        {mod.installed && !mod.busy && !confirming && (
          <Button size="sm" variant="ghost" className="ml-auto text-bad hover:text-bad" onClick={() => setConfirming(true)}>
            <Trash2 /> {t("mods.card.remove")}
          </Button>
        )}
        {mod.installed && !mod.busy && confirming && (
          <span className="ml-auto flex items-center gap-2 text-secondary text-fg-2">
            {t("mods.card.removeConfirm", { name: mod.name })}
            <Button size="sm" variant="danger" onClick={() => void act({ type: "remove_mod", id: mod.id }).then(() => setConfirming(false))}>
              {t("mods.card.remove")}
            </Button>
            <Button size="sm" variant="ghost" onClick={() => setConfirming(false)}>
              {t("common.cancel")}
            </Button>
          </span>
        )}
      </div>
    </section>
  )
}

/** Kerosene Multi's switch, lobby code and name, and what it is doing while the game runs. */
/** LinkoArts Online, on Kerosene × MurCHAT: one switch for the multiplayer (Kerosene and Kerosene
 * Multi got by itself) and MurCHAT; below it the lobby, the name, MurCHAT's friends and party. */
function OnlinePanel({ mods, onChange }: { mods: Mods; onChange: (view: Mods) => void }) {
  const t = useT()
  const m = mods.murchat
  const on = Boolean(m.online)
  const job = m.online_job ?? ""
  const [setup, setSetup] = useState(false)
  // On: the setup opens, and online goes on only at its Apply. Off: at once.
  const flip = async (next: boolean) => {
    if (next) {
      setSetup(true)
      return
    }
    const view = await run<Mods>({ type: "murchat", what: "online", on: false })
    if (view) onChange(view)
  }
  const multiInstalled = Boolean(mods.mods.find((x) => x.id === "kerosene-multi")?.installed)
  return (
    <Group title={t("mods.online.title")} description={t("mods.online.description")}>
      <Row label={t("mods.online.switch")} hint={job === "installing" ? t("mods.online.installing") : job.startsWith("failed:") ? t("mods.online.failed", { why: job.slice(7) }) : t("mods.online.hint")}>
        <Switch checked={on} onCheckedChange={(next) => void flip(next)} aria-label={t("mods.online.switch")} />
        <OnlineSetup open={setup} onOpenChange={setSetup} mods={mods} onChange={onChange} />
      </Row>
      {on && multiInstalled && <MultiPanel mods={mods} onChange={onChange} bare />}
      {on && <MurchatPanel mods={mods} onChange={onChange} multiReady={on} bare />}
    </Group>
  )
}

function MultiPanel({ mods, onChange, bare = false }: { mods: Mods; onChange: (view: Mods) => void; bare?: boolean }) {
  const t = useT()
  const saved = mods.multi
  const [enabled, setEnabled] = useState(saved.enabled)
  const [code, setCode] = useState(saved.lobby_code)
  const [name, setName] = useState(saved.name)
  const status = saved.status
  const save = async (next: { enabled: boolean; code: string; name: string }) => {
    const view = await run<Mods>({ type: "set_multi", enabled: next.enabled, lobby_code: next.code, name: next.name }, t("mods.multi.saved"))
    if (view) onChange(view)
  }
  const dirty = code !== saved.lobby_code || name !== saved.name
  const stateText = status
    ? ({ off: t("mods.multi.status.off"), connecting: t("mods.multi.status.connecting"), connected: t("mods.multi.status.connected"), error: t("mods.multi.status.error") } as Record<string, string>)[status.state] ?? status.state
    : null
  const Wrap = bare
    ? ({ children }: { children: React.ReactNode }) => <>{children}</>
    : ({ children }: { children: React.ReactNode }) => (
        <Group title={t("mods.multi.title")} description={t("mods.multi.description")}>
          {children}
        </Group>
      )
  return (
    <Wrap>
      {!bare && <Row label={t("mods.multi.enabled")} hint={t("mods.multi.enabledHint")}>
        <Switch
          checked={enabled}
          onCheckedChange={(on) => {
            setEnabled(on)
            void save({ enabled: on, code, name })
          }}
          aria-label={t("mods.multi.enabled")}
        />
      </Row>}
      <Row stacked label={t("mods.multi.code")} hint={saved.public_lobby ? <>{t("mods.multi.codeHint")}<br /><span className="text-fg-2">{t("mods.multi.publicLobby")}</span></> : t("mods.multi.codeHint")}>
        <Input value={code} maxLength={6} onChange={(e) => setCode(e.target.value.toUpperCase().replace(/[^A-Z0-9]/g, ""))} className="w-40 font-mono tracking-[0.2em]" aria-label={t("mods.multi.code")} />
      </Row>
      <Row stacked label={t("mods.multi.name")} hint={t("mods.multi.nameHint")}>
        <Input value={name} maxLength={20} onChange={(e) => setName(e.target.value.replace(/[^A-Za-z0-9_.-]/g, ""))} className="w-60" aria-label={t("mods.multi.name")} />
        <Button size="md" variant={dirty ? "primary" : "secondary"} disabled={!dirty} onClick={() => void save({ enabled, code, name })}>
          {t("mods.multi.save")}
        </Button>
      </Row>
      <Row stacked label={t("mods.multi.status.title")} hint={status ? undefined : t("mods.multi.status.none")}>
        {status && (
          <div className="flex w-full flex-wrap items-center gap-x-4 gap-y-2 text-secondary text-fg-2">
            <span className={cn("font-medium", status.state === "connected" ? "text-ok" : status.state === "error" ? "text-bad" : "text-fg")}>
              {stateText}
              {status.role && ` · ${status.role === "host" ? t("mods.multi.status.host") : t("mods.multi.status.client")}`}
            </span>
            {status.code && (
              <span className="inline-flex items-center gap-2">
                <span className="rounded-md bg-fill-3 px-2 py-0.5 font-mono text-body tracking-[0.2em] text-fg">{status.code}</span>
                <Button
                  size="icon-sm"
                  variant="ghost"
                  title={t("mods.multi.status.copy")}
                  aria-label={t("mods.multi.status.copy")}
                  onClick={() => void navigator.clipboard.writeText(status.code).then(() => toast.success(t("mods.multi.status.copied")))}
                >
                  <Copy />
                </Button>
              </span>
            )}
            {status.state === "connected" && (
              <span className="inline-flex items-center gap-1">
                <Users className="size-3.5" /> {t("mods.multi.status.players", { n: status.players })}
              </span>
            )}
            {status.state === "connected" && <span>{t("mods.multi.status.ping", { ms: status.ping })}</span>}
            {status.node && <span className="text-fg-3">{status.node}</span>}
            {status.note && <span className="w-full text-fg-3">{status.note}</span>}
          </div>
        )}
      </Row>
      <div className="px-4 py-3 text-secondary text-fg-3">{t("mods.multi.how")}</div>
    </Wrap>
  )
}

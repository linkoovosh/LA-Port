import { useCallback, useEffect, useState, type ReactNode } from "react"
import { AlertTriangle, Coins, Plane, RefreshCw, MapPin, Navigation, Palette, CarFront, Save, ShoppingBag, Users, Wallet } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Group } from "@/components/ui/group"
import { Spinner } from "@/components/ui/spinner"
import { useT } from "@/i18n"
import { run, useStore } from "@/lib/store"
import type { OnlinePageView, OnlineServerCard } from "@/lib/types"
import { cn } from "@/lib/utils"
import { StencilIcon } from "@/components/ui/stencil-icon"
import { AccountPanel } from "@/features/mods/account-panel"

/** The things the page knows by id: a picture and a name of its own (others show the server's name). */
const ITEMS = {
  character_edit: Palette,
  spawn_car: CarFront,
  spawn_air: Plane,
  teleport_place: MapPin,
  teleport_waypoint: Navigation,
} as const

type ItemId = keyof typeof ITEMS

/**
 * The Online page (src-tauri/src/launcher/online.rs): LinkoArts' own server, whether it works
 * and who is on it, the account there with its Mur-token balance and «Top up» in MurCHAT, the
 * prices of what it sells, how to play there, and the online mod it lets in.
 */
export function OnlineView() {
  const t = useT()
  const [view, setView] = useState<OnlinePageView | null>(null)
  // A single-player launcher that keeps the online part says it is here only until the online launcher is out.
  const kept = useStore((s) => s.snap?.brand.online_kept) ?? false
  const ask = useCallback(async (refresh: boolean) => {
    const next = await run<OnlinePageView>({ type: "online_page", refresh })
    if (next) setView(next)
  }, [])
  // `/status` is asked in the background (again every 15 s); the balance changes as the game and
  // the account panel see it: the page asks again while it is open.
  useEffect(() => {
    void ask(true)
    const timer = window.setInterval(() => void ask(false), 2500)
    return () => window.clearInterval(timer)
  }, [ask])

  return (
    <div className="h-full overflow-y-auto">
      <div data-tauri-drag-region="deep" className="drag h-12" />
      <div className="mx-auto max-w-[860px] space-y-8 px-10 pb-16">
        <header className="space-y-2">
          <h1 className="font-display text-page font-bold tracking-[-0.02em] text-fg">{t("online.title")}</h1>
          <p className="text-body text-fg-3">{t("online.intro")}</p>
          {kept && <p className="rounded-md border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">{t("linko.edition.keptNote")}</p>}
        </header>
        {!view ? (
          <div className="flex justify-center py-10">
            <Spinner />
          </div>
        ) : (
          <>
            <div className="grid gap-4 md:grid-cols-[3fr_2fr]">
              <ServerCard server={view.server} label={t("online.server.label")} onRefresh={() => void ask(true)} />
              <BalanceCard view={view} />
            </div>
            <ServerCard rp server={view.rp_server} label={t("online.rp.label")} hint={t("online.rp.description")} onRefresh={() => void ask(true)} />
            <ModNote view={view} />
            <Group title={t("online.account.title")} description={t("online.account.description")}>
              <div className="px-4 py-3">
                <AccountPanel address={view.server.address} onChange={() => void ask(false)} />
              </div>
            </Group>
            <Prices view={view} />
            <HowToPlay />
          </>
        )}
      </div>
    </div>
  )
}

/** One of LinkoArts' servers: whether it answers, who is on it, whether the game plays there. */
function ServerCard({ server, label, hint, rp, onRefresh }: { server: OnlineServerCard; label: string; hint?: string; rp?: boolean; onRefresh: () => void }) {
  const t = useT()
  const s = server.status
  const up = s.state === "up"
  const fill = up && s.players != null && s.max ? Math.min(100, Math.round((s.players / s.max) * 100)) : 0
  return (
    <section aria-label={label} className={cn("space-y-3 rounded-lg border border-line bg-fill-1 p-4", rp && "border-l-4 border-l-accent")}>
      <div className="flex items-start justify-between gap-3">
        {/* The style guide's marks: a handshake for multiplayer, the RP server's two roles (state and crime). */}
        <span className="mt-0.5 flex shrink-0 gap-1 text-accent">
          {rp ? (
            <>
              <StencilIcon name="crest" className="size-8" />
              <StencilIcon name="skull" className="size-8" />
            </>
          ) : (
            <StencilIcon name="hand" className="size-8" />
          )}
        </span>
        <div className="min-w-0 flex-1">
          <p className="text-caption font-medium tracking-[0.02em] text-fg-3 uppercase">{label}</p>
          <h2 className="truncate text-section font-semibold text-fg">{server.name}</h2>
          {hint && <p className="text-secondary text-fg-2">{hint}</p>}
        </div>
        <span
          className={cn(
            "inline-flex shrink-0 items-center gap-1.5 rounded-full px-2.5 py-1 text-caption font-medium",
            up ? "bg-ok/15 text-ok" : s.state === "down" ? "bg-bad/15 text-bad" : "bg-fill-3 text-fg-2",
          )}
        >
          <span className={cn("size-2 rounded-full", up ? "bg-ok" : s.state === "down" ? "bg-bad" : "bg-fg-3")} />
          {up ? t("online.server.up") : s.state === "down" ? t("online.server.down") : t("online.server.checking")}
        </span>
      </div>
      {up && s.players != null && s.max != null ? (
        <div className="space-y-1.5">
          <p className="flex items-center gap-2 text-body text-fg-2">
            <Users className="size-4 text-fg-3" />
            {t("online.server.players", { players: String(s.players), max: String(s.max) })}
          </p>
          <div className="h-1.5 overflow-hidden rounded-full bg-fill-3" role="presentation">
            <div className="h-full rounded-full bg-ok/80" style={{ width: `${fill}%` }} />
          </div>
        </div>
      ) : (
        s.state === "down" && <p className="text-secondary text-fg-3">{t("online.server.downHint")}</p>
      )}
      <div className="flex flex-wrap items-center gap-2 text-secondary">
        <span className={cn("flex-1", server.chosen ? "text-ok" : "text-fg-3")}>{server.chosen ? t("online.server.chosen") : t("online.server.choose")}</span>
        <Button size="sm" variant="ghost" disabled={s.checking} onClick={onRefresh}>
          {s.checking ? <Spinner /> : <RefreshCw />} {t("online.server.refresh")}
        </Button>
      </div>
    </section>
  )
}

function BalanceCard({ view }: { view: OnlinePageView }) {
  const t = useT()
  const account = view.account?.account ?? null
  const tokens = account?.mur_tokens ?? null
  const topUp = async () => {
    const opened = await run<{ opened: "murchat" | "site" }>({ type: "online_top_up" })
    if (opened) toast.success(opened.opened === "murchat" ? t("online.balance.openedMurchat") : t("online.balance.openedSite"))
  }
  return (
    <section aria-label={t("online.balance.title")} className="flex flex-col gap-3 rounded-lg border border-line bg-fill-1 p-4">
      <p className="flex items-center gap-2 text-caption font-medium tracking-[0.02em] text-fg-3 uppercase">
        <Wallet className="size-3.5" /> {t("online.balance.title")}
      </p>
      {tokens != null ? (
        <div className="space-y-1">
          <p className="flex items-baseline gap-2" aria-label={t("online.balance.tokens", { count: tokens })}>
            <span className="font-display text-[34px] leading-none font-bold text-fg tabular-nums">{tokens}</span>
            <span className="text-section leading-none text-accent-fg">{t("online.token")}</span>
          </p>
          {account?.money != null && <p className="text-secondary text-fg-3 tabular-nums">{t("online.balance.money", { money: account.money.toLocaleString() })}</p>}
        </div>
      ) : (
        <p className="text-secondary text-fg-2">{account?.via === "password" ? t("online.balance.password") : t("online.balance.signIn")}</p>
      )}
      <div className="mt-auto space-y-2">
        <Button variant="primary" className="w-full" onClick={() => void topUp()}>
          <Coins /> {t("online.balance.topUp")}
        </Button>
        <p className="text-caption text-fg-3">{t("online.balance.topUpHint")}</p>
      </div>
    </section>
  )
}

function ModNote({ view }: { view: OnlinePageView }) {
  const t = useT()
  const setView = useStore((s) => s.setView)
  const m = view.mod
  const text = m.old ? t("online.mod.old", { tag: m.installed ?? "" }) : !m.installed ? t("online.mod.none") : t("online.mod.note")
  return (
    <div className={cn("flex items-start gap-3 rounded-lg border px-3 py-2.5 text-secondary", m.old ? "border-warn/50 bg-warn/10 text-fg" : "border-line bg-fill-1 text-fg-2")}>
      <AlertTriangle className={cn("mt-0.5 size-4 shrink-0", m.old ? "text-warn" : "text-fg-3")} />
      <div className="min-w-0 flex-1">
        <p>{text}</p>
        {m.installed && !m.old && <p className="text-caption text-fg-3">{t("online.mod.version", { tag: m.installed })}</p>}
      </div>
      {!m.installed && (
        <Button size="sm" variant="secondary" onClick={() => setView("mods")}>
          {t("online.mod.toMods")}
        </Button>
      )}
    </div>
  )
}

function Prices({ view }: { view: OnlinePageView }) {
  const t = useT()
  return (
    <Group title={t("online.prices.title")} description={t("online.prices.description")}>
      {view.prices.map((item) => {
        const known = item.id in ITEMS
        const Icon = known ? ITEMS[item.id as ItemId] : ShoppingBag
        return (
          <div key={item.id} className="flex items-center gap-3 px-4 py-2.5">
            <Icon className="size-4 shrink-0 text-fg-3" />
            <span className="min-w-0 flex-1 text-body text-fg">{known ? t(`online.prices.items.${item.id as ItemId}`) : item.title || item.id}</span>
            <span className="shrink-0 rounded-full bg-accent-soft px-2.5 py-0.5 text-secondary font-semibold text-accent-fg tabular-nums">{t("online.prices.price", { price: String(item.price) })}</span>
          </div>
        )
      })}
      {!view.prices_from_server && <p className="px-4 py-2.5 text-caption text-fg-3">{t("online.prices.planned")}</p>}
    </Group>
  )
}

function Key({ children }: { children: ReactNode }) {
  return <kbd className="inline-flex min-w-12 shrink-0 justify-center rounded-md border border-line bg-fill-4 px-2 py-1 font-mono text-secondary font-semibold text-fg">{children}</kbd>
}

function HowToPlay() {
  const t = useT()
  const rows: [ReactNode, string][] = [
    [<Key key="home">{t("online.how.keys.home")}</Key>, t("online.how.home")],
    [<Key key="f2">{t("online.how.keys.f2")}</Key>, t("online.how.f2")],
    [<Key key="f5">{t("online.how.keys.f5")}</Key>, t("online.how.f5")],
    [<ShoppingBag key="buy" className="mx-4 size-4 shrink-0 text-fg-3" />, t("online.how.buy")],
    [<Save key="saves" className="mx-4 size-4 shrink-0 text-fg-3" />, t("online.how.saves")],
  ]
  return (
    <Group title={t("online.how.title")}>
      {rows.map(([key, text], i) => (
        <div key={i} className="flex items-center gap-4 px-4 py-2.5">
          <span className="flex w-14 justify-center">{key}</span>
          <span className="text-body text-fg-2">{text}</span>
        </div>
      ))}
    </Group>
  )
}

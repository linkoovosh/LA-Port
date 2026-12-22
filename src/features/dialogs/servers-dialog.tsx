import { useCallback, useEffect, useState } from "react"
import { AlertTriangle, Globe, Plus, RefreshCw, Server, Trash2, User, UserRound, Users } from "lucide-react"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { Spinner } from "@/components/ui/spinner"
import { useT } from "@/i18n"
import { run } from "@/lib/store"
import type { ModsView, OnlineServer, PackStatus } from "@/lib/types"
import { cn } from "@/lib/utils"
import { AccountPanel } from "@/features/mods/account-panel"

/** The server the player last went to from this window (its address and name), kept for the next Play. */
export const LAST_SERVER = "linko.servers.last"
export const LAST_SERVER_NAME = "linko.servers.lastName"

/**
 * At Play with online on: where to play. The LinkoArts servers (this PC's own while it runs, then
 * the player's list) with who is on each, the shared ROCKNITE servers, or single player.
 * Picking one writes the server and its code into the online mod's settings, then plays.
 */
export function ServersDialog({ pick = false, onClose, onPlay }: { pick?: boolean; onClose(): void; onPlay(): void }) {
  const t = useT()
  const [list, setList] = useState<OnlineServer[] | null>(null)
  const [mods, setMods] = useState<ModsView | null>(null)
  const [adding, setAdding] = useState(false)
  const [form, setForm] = useState({ name: "", address: "", code: "" })
  const [busy, setBusy] = useState(false)
  // The server whose account panel is open.
  const [open, setOpen] = useState<string | null>(null)
  // Programs in the build our server would not let in, and the pick that waits on them.
  const [foreign, setForeign] = useState<{ files: string[]; pick: { server: string; code: string; online: boolean; ours?: boolean } } | null>(null)
  // The RP pack of the server picked: made ready before the game starts there (rp_pack.rs).
  const [pack, setPack] = useState<(PackStatus & { pick: { server: string; code: string; online: boolean; ours?: boolean } }) | null>(null)
  // The list again without the spinner (a sign-in or out changed a row's account).
  // At Play the server is not asked for (the owner, 22 Dec 2026): the one picked last, never
  // picked the RP, is joined at once, the window showing only that and its pack; one that does
  // not answer or is full is said at once. `pick`: opened to change the server, nothing joined.
  const [auto, setAuto] = useState<{ row: OnlineServer; going: true } | { row: OnlineServer; why: "offline" | "full" } | "off" | null>(pick ? "off" : null)
  const reload = useCallback(async () => {
    const servers = await run<{ servers: OnlineServer[] }>({ type: "online_servers" })
    if (servers) setList(servers.servers)
  }, [])
  const load = useCallback(async () => {
    setList(null)
    const [servers, view] = await Promise.all([run<{ servers: OnlineServer[] }>({ type: "online_servers" }), run<ModsView>({ type: "mods" })])
    setList(servers?.servers ?? [])
    if (view) setMods(view)
  }, [])
  useEffect(() => {
    void load()
  }, [load])
  const name = mods?.multi.name ?? ""
  /** The pack of `server` in the build (or none named): true; not ready: false, and why is shown. */
  const packReady = async (pick: { server: string; code: string; online: boolean; ours?: boolean }) => {
    let status = await run<PackStatus>({ type: "prepare_pack", server: pick.server })
    for (;;) {
      if (!status) return false
      setPack({ ...status, pick })
      if (status.state === "none" || status.state === "ready") return true
      if (status.state === "failed") return false
      await new Promise((r) => window.setTimeout(r, 400))
      status = await run<PackStatus>({ type: "pack_status", server: pick.server })
    }
  }
  const go = async (pick: { server: string; code: string; online: boolean; ours?: boolean }, kept = false) => {
    if (!kept) setAuto("off")
    setBusy(true)
    setForeign(null)
    setPack(null)
    // Our servers let in only the allowed mods: programs put in by hand are asked to go aside.
    if (pick.online && pick.ours) {
      const found = await run<{ files: string[] }>({ type: "foreign_mods", server: pick.server })
      if (found && found.files.length > 0) {
        setForeign({ files: found.files, pick })
        setAuto("off")
        setBusy(false)
        return
      }
    }
    if (pick.online && pick.server && !(await packReady(pick))) {
      setAuto("off")
      setBusy(false)
      return
    }
    // On a LinkoArts server each player makes their own character: the editor (Modmee, F5 in the
    // game) is installed or switched on, and the clothes chosen in it reach everyone.
    if (pick.online && pick.server) {
      const editor = mods?.mods.find((m) => m.id === "modmee")
      if (editor && !editor.installed && !editor.busy) await run({ type: "install_mod", id: "modmee" })
      else if (editor?.installed && !editor.enabled) await run({ type: "set_mod_enabled", id: "modmee", enabled: true })
    }
    await run({ type: "set_multi_server", server: pick.server })
    await run({ type: "set_multi", enabled: pick.online, lobby_code: pick.code, name })
    if (pick.online && pick.server) {
      localStorage.setItem(LAST_SERVER, pick.server)
      localStorage.setItem(LAST_SERVER_NAME, list?.find((s) => s.address === pick.server)?.name ?? pick.server)
    } else {
      localStorage.removeItem(LAST_SERVER)
      localStorage.removeItem(LAST_SERVER_NAME)
    }
    setBusy(false)
    onClose()
    onPlay()
  }
  // Once the list came: the kept server, else the RP; joined after a countdown when it answers and
  // has room, else said why.
  useEffect(() => {
    if (list === null || auto !== null) return
    // Kept by this window, else the online mod's own server (a player of 0.8.45 and older picked
    // it at each Play; the last pick is there), else the RP.
    const last = localStorage.getItem(LAST_SERVER) || mods?.multi.server || ""
    const row = (last ? list.find((s) => s.address === last) : undefined) ?? list.find((s) => s.rp)
    if (!row) return setAuto("off")
    if (!row.online) return setAuto({ row, why: "offline" })
    if (row.max != null && (row.players ?? 0) >= row.max) return setAuto({ row, why: "full" })
    setAuto({ row, going: true })
    void go({ server: row.address, code: row.code, online: true, ours: row.official || row.rp }, true)
    // `go` is the render's own; it runs once, when the list came.
  }, [list, auto, mods])
  const add = async () => {
    const view = await run<{ servers: OnlineServer[] }>({ type: "add_online_server", name: form.name, address: form.address, code: form.code })
    if (view) {
      setList(view.servers)
      setAdding(false)
      setForm({ name: "", address: "", code: "" })
    }
  }
  const remove = async (address: string) => {
    const view = await run<{ servers: OnlineServer[] }>({ type: "remove_online_server", address })
    if (view) setList(view.servers)
  }
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && onClose()}
      title={t("linko.servers.title")}
      description={t("linko.servers.description")}
      className="w-[min(640px,calc(100vw-48px))]"
      footer={
        <>
          <Button variant="secondary" disabled={busy} onClick={() => void go({ server: "", code: mods?.multi.lobby_code ?? "", online: false })}>
            <User /> {t("linko.servers.single")}
          </Button>
          <Button
            variant="ghost"
            className="mr-auto"
            onClick={() => {
              // Asked again: the kept server is looked at again too (it may answer now).
              setAuto(null)
              void load()
            }}
          >
            <RefreshCw /> {t("linko.servers.refresh")}
          </Button>
        </>
      }
    >
      <div className="space-y-2">
        {auto && auto !== "off" && (
          <div className={cn("flex items-center gap-3 rounded-lg border px-3 py-2", "going" in auto ? "border-accent/50 bg-accent/8" : "border-warn/40 bg-warn/8")}>
            {"going" in auto ? <Spinner /> : <AlertTriangle className="size-4 shrink-0 text-warn" />}
            <p className="min-w-0 flex-1 text-secondary text-fg">
              {"going" in auto
                ? t("linko.servers.auto.going", { name: auto.row.own ? t("linko.servers.own") : auto.row.name })
                : auto.why === "offline"
                  ? t("linko.servers.auto.offline", { name: auto.row.name })
                  : t("linko.servers.auto.full", { name: auto.row.name, players: String(auto.row.players ?? 0), max: String(auto.row.max ?? 0) })}
            </p>
          </div>
        )}
        {foreign && (
          <div className="space-y-2 rounded-lg border border-warn/40 bg-warn/8 px-3 py-2">
            <p className="text-secondary font-medium text-fg">{t("linko.servers.foreign.title")}</p>
            <ul className="list-disc pl-5 font-mono text-caption text-fg-2" data-selectable>
              {foreign.files.map((f) => (
                <li key={f}>{f}</li>
              ))}
            </ul>
            <p className="text-secondary text-fg-2">{t("linko.servers.foreign.ask")}</p>
            <div className="flex flex-wrap gap-2">
              <Button
                size="sm"
                variant="primary"
                disabled={busy}
                onClick={async () => {
                  const pick = foreign.pick
                  if (await run({ type: "put_foreign_mods_aside", server: pick.server })) await go(pick)
                }}
              >
                {t("linko.servers.foreign.move")}
              </Button>
              <Button size="sm" variant="ghost" disabled={busy} onClick={() => setForeign(null)}>
                {t("linko.servers.foreign.cancel")}
              </Button>
            </div>
          </div>
        )}
        {pack && (pack.state === "checking" || pack.state === "downloading") && (
          <div className="space-y-1.5 rounded-lg border border-accent/40 bg-fill-1 px-3 py-2">
            <p className="text-secondary text-fg">
              {pack.state === "checking"
                ? t("linko.servers.pack.checking")
                : t("linko.servers.pack.downloading", { done: (pack.got / 1048576).toFixed(1), total: (pack.total / 1048576).toFixed(1) })}
            </p>
            <div className="h-1.5 overflow-hidden rounded-full bg-fill-3">
              <div className="h-full rounded-full bg-accent transition-[width]" style={{ width: `${pack.total ? Math.min(100, (pack.got / pack.total) * 100) : 0}%` }} />
            </div>
          </div>
        )}
        {pack?.state === "failed" && (
          <div className="space-y-2 rounded-lg border border-bad/40 bg-bad/8 px-3 py-2">
            <p className="flex items-start gap-2 text-secondary text-fg">
              <AlertTriangle className="mt-0.5 size-4 shrink-0 text-bad" />
              <span>{t("linko.servers.pack.failed")}</span>
            </p>
            {pack.error && <p className="break-words text-caption text-fg-2" data-selectable>{pack.error}</p>}
            <Button size="sm" variant="secondary" disabled={busy} onClick={() => void go(pack.pick)}>
              <RefreshCw /> {t("linko.servers.pack.retry")}
            </Button>
          </div>
        )}
        <p className="rounded-lg border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">{t("linko.servers.editor")}</p>
        {list === null ? (
          <div className="flex justify-center py-6">
            <Spinner />
          </div>
        ) : (
          list.map((s) => (
            <div key={s.address} className={cn("rounded-lg border border-line bg-fill-1", (s.own || s.official || s.rp) && "border-accent/50")}>
            <div className="flex items-center gap-3 px-3 py-2.5">
              <Server className={cn("size-5 shrink-0", s.online ? "text-ok" : "text-fg-4")} />
              <div className="min-w-0 flex-1">
                <p className="truncate text-body font-medium text-fg">{s.own ? t("linko.servers.own") : s.name}</p>
                {s.rp && <p className="truncate text-caption text-fg-2">{t("linko.servers.rpHint")}</p>}
                <p className="truncate font-mono text-caption text-fg-3">
                  {s.address}
                  {s.code ? ` · ${s.code}` : ""}
                </p>
                {(s.official || s.rp) && <p className="text-caption text-fg-2">{t("linko.servers.locked")}</p>}
                {s.account && (
                  <p className="truncate text-caption text-accent">
                    {t("mods.account.signedIn", { name: s.account.name })}
                    {s.account.mur_tokens != null ? ` · ${t("mods.account.balance", { tokens: String(s.account.mur_tokens) })}` : ""}
                  </p>
                )}
              </div>
              <span className={cn("inline-flex shrink-0 items-center gap-1 text-caption", s.online ? "text-fg-2" : "text-fg-4")}>
                <Users className="size-3.5" />
                {s.online ? `${s.players ?? 0}/${s.max ?? 30}` : t("linko.servers.offline")}
              </span>
              <Button
                size="sm"
                variant="primary"
                disabled={busy}
                onClick={() => {
                  // A server that does not answer or is full: said at once, nothing started.
                  if (!s.online) return setAuto({ row: s, why: "offline" })
                  if (s.max != null && (s.players ?? 0) >= s.max) return setAuto({ row: s, why: "full" })
                  void go({ server: s.address, code: s.code, online: true, ours: s.official || s.rp })
                }}
              >
                {t("linko.servers.join")}
              </Button>
              {!s.own && (
                <Button size="sm" variant={open === s.address ? "secondary" : "ghost"} disabled={!s.online && open !== s.address} onClick={() => setOpen(open === s.address ? null : s.address)}>
                  <UserRound /> {open === s.address ? t("mods.account.hide") : t("mods.account.show")}
                </Button>
              )}
              {!s.own && !s.official && !s.rp && (
                <Button size="icon-sm" variant="ghost" className="text-fg-3 hover:text-bad" title={t("linko.servers.remove")} aria-label={t("linko.servers.remove")} onClick={() => void remove(s.address)}>
                  <Trash2 />
                </Button>
              )}
            </div>
            {open === s.address && (
              <div className="border-t border-line px-3 py-3">
                <AccountPanel address={s.address} onChange={() => void reload()} />
              </div>
            )}
            </div>
          ))
        )}
        <div className="flex items-center gap-3 rounded-lg border border-line px-3 py-2.5">
          <Globe className="size-5 shrink-0 text-fg-3" />
          <div className="min-w-0 flex-1">
            <p className="text-body font-medium text-fg">{t("linko.servers.shared")}</p>
            <p className="text-caption text-fg-3">{t("linko.servers.sharedHint")}</p>
          </div>
          <Button size="sm" disabled={busy} onClick={() => void go({ server: "", code: mods?.multi.lobby_code ?? "", online: true })}>
            {t("linko.servers.join")}
          </Button>
        </div>
        {adding ? (
          <div className="grid grid-cols-[1fr_1fr_110px_auto] items-center gap-2 rounded-lg border border-dashed border-line px-3 py-2.5">
            <Input value={form.name} onChange={(e) => setForm({ ...form, name: e.target.value })} placeholder={t("linko.servers.name")} aria-label={t("linko.servers.name")} />
            <Input value={form.address} onChange={(e) => setForm({ ...form, address: e.target.value.trim() })} placeholder="95.12.34.56:7790" className="font-mono" aria-label={t("linko.servers.address")} />
            <Input value={form.code} maxLength={6} onChange={(e) => setForm({ ...form, code: e.target.value.toUpperCase().replace(/[^A-Z0-9]/g, "") })} placeholder={t("linko.servers.code")} className="font-mono tracking-[0.15em]" aria-label={t("linko.servers.code")} />
            <Button size="sm" variant="primary" disabled={!form.address} onClick={() => void add()}>
              {t("linko.servers.save")}
            </Button>
          </div>
        ) : (
          <Button variant="ghost" size="sm" onClick={() => setAdding(true)}>
            <Plus /> {t("linko.servers.add")}
          </Button>
        )}
      </div>
    </Dialog>
  )
}

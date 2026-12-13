import { useCallback, useEffect, useState } from "react"
import { Copy, Play, Server } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Input } from "@/components/ui/input"
import { Switch } from "@/components/ui/switch"
import { useT } from "@/i18n"
import { run } from "@/lib/store"
import type { HostView, ModsView } from "@/lib/types"
import { AccountPanel } from "./account-panel"

/** A lobby code: 6 letters and digits. */
const cleanCode = (v: string) => v.toUpperCase().replace(/[^A-Z0-9]/g, "").slice(0, 6)

function randomCode() {
  const letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
  return Array.from({ length: 6 }, () => letters[Math.floor(Math.random() * letters.length)]).join("")
}

/**
 * LinkoArts Online's own server (launcher/host.rs): the player who hosts turns it on here and up to
 * 30 friends join by this PC's address and the code, the host with or without the game; and the
 * server address every player's game joins (`set_multi_server`).
 */
export function ServerPanel({ mods, onChange }: { mods: ModsView; onChange: (view: ModsView) => void }) {
  const t = useT()
  const [host, setHost] = useState<HostView | null>(null)
  const [code, setCode] = useState(() => mods.multi.lobby_code || randomCode())
  const [server, setServer] = useState(mods.multi.server ?? "")
  const load = useCallback(async () => {
    const view = await run<HostView>({ type: "host_status" })
    if (view) setHost(view)
  }, [])
  useEffect(() => {
    void load()
    const timer = window.setInterval(() => void load(), 2000)
    return () => window.clearInterval(timer)
  }, [load])
  const flip = async (on: boolean) => {
    const view = await run<HostView>({ type: "host_server", on, code, port: host?.port ?? 7790 })
    if (view) setHost(view)
  }
  const saveServer = async (address: string) => {
    const view = await run<ModsView>({ type: "set_multi_server", server: address }, t("mods.server.saved"))
    if (view) onChange(view)
  }
  // The host plays on their own server: this PC's address and the server's code.
  const playHere = async () => {
    if (!host?.running || !host.code) return
    await run({ type: "set_multi_server", server: `127.0.0.1:${host.port}` })
    const view = await run<ModsView>({ type: "set_multi", enabled: true, lobby_code: host.code, name: mods.multi.name }, t("mods.server.playHereDone"))
    if (view) onChange(view)
    setServer(`127.0.0.1:${host.port}`)
  }
  const copy = (text: string) => void navigator.clipboard.writeText(text).then(() => toast.success(t("mods.server.copied")))
  const local = host?.local?.[0]
  return (
    <>
      <Group title={t("mods.server.joinTitle")} description={t("mods.server.joinDescription")}>
        <Row stacked label={t("mods.server.address")} hint={t("mods.server.addressHint")}>
          <Input value={server} onChange={(e) => setServer(e.target.value.trim())} placeholder="95.12.34.56:7790" className="w-60 font-mono" aria-label={t("mods.server.address")} />
          <Button size="md" variant={server !== (mods.multi.server ?? "") ? "primary" : "secondary"} disabled={server === (mods.multi.server ?? "")} onClick={() => void saveServer(server)}>
            {t("mods.multi.save")}
          </Button>
          {mods.multi.server && (
            <Button size="md" variant="ghost" onClick={() => { setServer(""); void saveServer("") }}>
              {t("mods.server.shared")}
            </Button>
          )}
        </Row>
      </Group>

      {mods.multi.account_server && (
        <Group title={t("mods.account.title")} description={t("mods.account.description")}>
          <div className="px-4 py-3">
            <AccountPanel address={mods.multi.account_server} />
          </div>
        </Group>
      )}

      <Group title={t("mods.server.hostTitle")} description={t("mods.server.hostDescription")}>
        <Row label={t("mods.server.run")} hint={host?.running ? t("mods.server.running", { players: host.players, max: host.max, port: String(host.port) }) : t("mods.server.runHint")}>
          <Switch checked={Boolean(host?.running)} onCheckedChange={(on) => void flip(on)} aria-label={t("mods.server.run")} />
        </Row>
        <Row stacked label={t("mods.server.code")} hint={t("mods.server.codeHint")}>
          <Input value={host?.running ? (host.code ?? code) : code} disabled={host?.running} maxLength={6} onChange={(e) => setCode(cleanCode(e.target.value))} className="w-40 font-mono tracking-[0.2em]" aria-label={t("mods.server.code")} />
          {host?.running && host.code && (
            <Button size="icon-sm" variant="ghost" title={t("mods.server.copy")} aria-label={t("mods.server.copy")} onClick={() => copy(host.code!)}>
              <Copy />
            </Button>
          )}
        </Row>
        {host?.running && (
          <Row stacked label={t("mods.server.friends")} hint={t("mods.server.friendsHint", { port: String(host.port) })}>
            <div className="flex w-full flex-wrap items-center gap-2 text-secondary text-fg-2">
              {local && (
                <span className="inline-flex items-center gap-1.5">
                  <Server className="size-3.5 text-fg-3" />
                  {t("mods.server.home")} <span className="font-mono text-fg">{local}:{host.port}</span>
                  <Button size="icon-sm" variant="ghost" title={t("mods.server.copy")} aria-label={t("mods.server.copy")} onClick={() => copy(`${local}:${host.port}`)}>
                    <Copy />
                  </Button>
                </span>
              )}
              <Button size="sm" variant="primary" onClick={() => void playHere()}>
                <Play /> {t("mods.server.playHere")}
              </Button>
            </div>
          </Row>
        )}
        <div className="px-4 py-3 text-secondary text-fg-3">{t("mods.server.how")}</div>
      </Group>
    </>
  )
}

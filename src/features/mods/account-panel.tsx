import { useCallback, useEffect, useRef, useState } from "react"
import { LogOut, RefreshCw, ShieldCheck, UserRound } from "lucide-react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Input } from "@/components/ui/input"
import { Spinner } from "@/components/ui/spinner"
import { useT } from "@/i18n"
import { run } from "@/lib/store"
import type { OnlineAccountView } from "@/lib/types"
import { cn } from "@/lib/utils"

/**
 * A LinkoArts server's account (src-tauri/src/launcher/accounts.rs): who the player is signed in
 * as there, the Mur-token balance, the server's message of the day and rules, «Sign out»; and,
 * when not signed in, the form for a name and a password (players without MurCHAT). The official
 * server signs in with MurCHAT by itself at Play. The password goes only to the server: the
 * launcher keeps the server's token, never the password.
 */
export function AccountPanel({ address, onChange }: { address: string; onChange?: () => void }) {
  const t = useT()
  const [view, setView] = useState<OnlineAccountView | null>(null)
  const [form, setForm] = useState({ name: "", password: "" })
  // A sign-in under way: when it ends signed in, the player is told.
  const signing = useRef(false)
  const ask = useCallback(
    async (refresh: boolean) => {
      const next = await run<OnlineAccountView>({ type: "online_account", address, refresh })
      if (next) setView(next)
    },
    [address],
  )
  useEffect(() => {
    setView(null)
    void ask(true)
  }, [ask])
  // The server is asked in the background: asked again until it answered.
  useEffect(() => {
    if (!view) return
    if (view.busy) {
      const timer = window.setTimeout(() => void ask(false), 600)
      return () => window.clearTimeout(timer)
    }
    if (signing.current) {
      signing.current = false
      if (view.account) {
        toast.success(t("mods.account.done"))
        onChange?.()
      }
    }
  }, [view, ask, t, onChange])
  const signIn = async (register: boolean) => {
    signing.current = true
    const next = await run<OnlineAccountView>({ type: "online_sign_in", address, name: form.name, password: form.password, register })
    setForm((f) => ({ ...f, password: "" }))
    if (next) setView(next)
    else signing.current = false
  }
  const signOut = async () => {
    const next = await run<OnlineAccountView>({ type: "online_sign_out", address }, t("mods.account.signedOut"))
    if (next) setView(next)
    onChange?.()
  }

  if (!view) {
    return (
      <div className="flex items-center gap-2 py-2 text-secondary text-fg-3">
        <Spinner /> {t("mods.account.loading")}
      </div>
    )
  }
  const server = view.server
  const noAccounts = view.own || server?.accounts === "off"
  const account = view.account
  const canSubmit = !view.busy && form.name.trim().length >= 2 && form.password.length > 0
  return (
    <div className="space-y-3">
      {server?.motd && (
        <div className="rounded-lg border border-line bg-fill-2 px-3 py-2">
          <p className="text-caption text-fg-3">{server.name ? `${t("mods.account.motd")} · ${server.name}` : t("mods.account.motd")}</p>
          <p className="mt-1 whitespace-pre-line text-secondary text-fg">{server.motd}</p>
        </div>
      )}
      {server && server.rules.length > 0 && (
        <div className="px-1">
          <p className="text-caption text-fg-3">{t("mods.account.rules")}</p>
          <ul className="mt-1 list-disc space-y-0.5 pl-5 text-secondary text-fg-2">
            {server.rules.map((rule, i) => (
              <li key={i}>{rule}</li>
            ))}
          </ul>
        </div>
      )}

      {account ? (
        <div className="flex flex-wrap items-center gap-3 rounded-lg border border-accent/40 bg-fill-1 px-3 py-2.5">
          <UserRound className="size-5 shrink-0 text-accent" />
          <div className="min-w-0 flex-1">
            <p className="text-body font-medium text-fg">
              {t("mods.account.signedIn", { name: account.name })}
              {account.role === "admin" && (
                <span className="ml-2 inline-flex items-center gap-1 rounded bg-accent/15 px-1.5 py-0.5 text-caption text-accent">
                  <ShieldCheck className="size-3" />
                  {t("mods.account.admin")}
                </span>
              )}
            </p>
            <p className="text-caption text-fg-3">
              {[
                account.via === "password" ? t("mods.account.viaPassword") : account.via === "game" ? t("mods.account.viaGame") : null,
                account.mur_tokens != null ? t("mods.account.balance", { tokens: String(account.mur_tokens) }) : view.official ? t("mods.account.noBalance") : null,
                account.money != null ? t("mods.account.money", { money: String(account.money) }) : null,
              ]
                .filter(Boolean)
                .join(" · ")}
            </p>
          </div>
          <Button size="sm" variant="secondary" onClick={() => void signOut()}>
            <LogOut /> {t("mods.account.signOut")}
          </Button>
        </div>
      ) : noAccounts ? (
        <p className="px-1 text-secondary text-fg-3">{t("mods.account.noAccounts")}</p>
      ) : (
        <div className="space-y-2">
          {server?.accounts === "required" && <p className="px-1 text-secondary text-fg-2">{t("mods.account.required")}</p>}
          {view.murchat.used && (
            <p className="rounded-lg border border-line bg-fill-1 px-3 py-2 text-secondary text-fg-2">{view.murchat.connected ? t("mods.account.murchatOn") : t("mods.account.murchatOff")}</p>
          )}
          <form
            className="grid grid-cols-[1fr_1fr] items-center gap-2"
            onSubmit={(e) => {
              e.preventDefault()
              if (canSubmit) void signIn(false)
            }}
          >
            <Input value={form.name} maxLength={20} autoComplete="username" onChange={(e) => setForm({ ...form, name: e.target.value.trim() })} placeholder={t("mods.account.name")} aria-label={t("mods.account.name")} />
            <Input type="password" value={form.password} maxLength={128} autoComplete="current-password" onChange={(e) => setForm({ ...form, password: e.target.value })} placeholder={t("mods.account.password")} aria-label={t("mods.account.password")} />
            <div className="col-span-2 flex flex-wrap items-center gap-2">
              <Button type="submit" size="sm" variant="primary" disabled={!canSubmit}>
                {view.busy && signing.current ? <Spinner /> : null}
                {t("mods.account.signIn")}
              </Button>
              <Button type="button" size="sm" variant="secondary" disabled={!canSubmit} onClick={() => void signIn(true)}>
                {t("mods.account.register")}
              </Button>
            </div>
          </form>
          <p className="px-1 text-caption text-fg-4">{t("mods.account.registerHint")}</p>
        </div>
      )}

      {view.murchat.problem && <p className="px-1 text-secondary text-warn">{view.murchat.problem}</p>}
      {view.error && <p className="px-1 text-secondary text-bad">{view.error}</p>}
      <div className={cn("flex items-center gap-2 px-1 text-caption text-fg-4")}>
        {view.busy ? <Spinner /> : null}
        {view.busy ? t("mods.account.loading") : view.reachable === false ? t("mods.account.unreachable") : null}
        <Button size="sm" variant="ghost" className="ml-auto" disabled={view.busy} onClick={() => void ask(true)}>
          <RefreshCw /> {t("mods.account.refresh")}
        </Button>
      </div>
    </div>
  )
}

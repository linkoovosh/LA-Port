import { Check, MessageCircle, Package, UserRound, Users } from "lucide-react"
import { useEffect, useRef, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Input } from "@/components/ui/input"
import { Segmented } from "@/components/ui/segmented"
import { Spinner } from "@/components/ui/spinner"
import { useT } from "@/i18n"
import { signIn } from "@/features/library/primary-action"
import { run } from "@/lib/store"
import type { ModsView as Mods } from "@/lib/types"
import { cn } from "@/lib/utils"

const NAME = /^[A-Za-z0-9_.-]{2,20}$/
const CODE = /^[A-Z0-9]{6}$/

/** Whether Kerosene and Kerosene Multi are installed and switched on in the launcher. */
export function modsReady(mods: Mods): boolean {
  const one = (id: string) => mods.mods.find((m) => m.id === id)
  return ["kerosene", "kerosene-multi"].every((id) => Boolean(one(id)?.installed && one(id)?.enabled))
}

/**
 * LinkoArts Online's setup: the switch opens it, and online goes on only at Apply, which lights
 * up once every step is done — the mods there, MurCHAT connected, a name, a lobby (a new one, or
 * a friend's code). Until then the game starts as before, without the multiplayer.
 */
export function OnlineSetup({ open, onOpenChange, mods, onChange }: { open: boolean; onOpenChange(open: boolean): void; mods: Mods; onChange(view: Mods): void }) {
  const t = useT()
  const m = mods.murchat
  const [name, setName] = useState(mods.multi.name)
  const [typed, setTyped] = useState(false)
  const [mode, setMode] = useState<"new" | "code">(mods.multi.lobby_code ? "code" : "new")
  const [code, setCode] = useState(mods.multi.lobby_code)
  const [busy, setBusy] = useState(false)
  // Opened again: from what is saved. The name follows MurCHAT's nick until the player types one.
  const wasOpen = useRef(false)
  useEffect(() => {
    if (open && !wasOpen.current) {
      setName(mods.multi.name)
      setTyped(false)
      setMode(mods.multi.lobby_code ? "code" : "new")
      setCode(mods.multi.lobby_code)
    }
    wasOpen.current = open
  }, [open, mods.multi.name, mods.multi.lobby_code])
  useEffect(() => {
    if (!typed) setName(mods.multi.name)
  }, [mods.multi.name, typed])

  const job = m.online_job ?? ""
  const installing = job === "installing"
  const modsOk = modsReady(mods)
  const chatOk = !!m.signed_in
  const who = m.me ?? m.web?.me ?? null
  const nameOk = NAME.test(name)
  const lobbyOk = mode === "new" || CODE.test(code)
  const all = modsOk && chatOk && nameOk && lobbyOk
  const act = async (what: "online_prepare" | "connect") => {
    // Sign in: the MurCHAT app when it runs, else the window to sign in through the browser.
    if (what === "connect") return void signIn()
    const view = await run<Mods>({ type: "murchat", what })
    if (view) onChange(view)
  }
  const apply = async () => {
    setBusy(true)
    try {
      // A name typed here stays: MurCHAT's nick no longer replaces it.
      if (typed && m.use_nick) await run({ type: "murchat", what: "nick", on: false })
      const saved = await run<Mods>({ type: "set_multi", enabled: false, lobby_code: mode === "new" ? "" : code, name })
      if (!saved) return
      const view = await run<Mods>({ type: "murchat", what: "online", on: true })
      if (view) onChange(view)
      toast.success(t("mods.setup.done"))
      onOpenChange(false)
    } finally {
      setBusy(false)
    }
  }
  const chatText = (t(`mods.murchat.state.${m.state}` as never) as string) || m.state
  return (
    <Dialog
      open={open}
      onOpenChange={onOpenChange}
      eyebrow={t("mods.setup.eyebrow")}
      title={t("mods.online.title")}
      description={t("mods.setup.description")}
      className="w-[min(600px,calc(100vw-48px))]"
      footer={
        <>
          <Button variant="primary" disabled={!all || busy} onClick={() => void apply()}>
            {busy ? <Spinner className="size-4" /> : <Check className="size-4" />} {t("mods.setup.apply")}
          </Button>
          <Button onClick={() => onOpenChange(false)}>{t("mods.setup.cancel")}</Button>
          <span className={cn("mr-auto text-secondary", all ? "text-ok" : "text-fg-3")}>{all ? t("mods.setup.allSet") : t("mods.setup.left", { n: [modsOk, chatOk, nameOk, lobbyOk].filter((x) => !x).length })}</span>
        </>
      }
    >
      <ol className="flex flex-col gap-3">
        <Step n={1} icon={<Package />} done={modsOk} title={t("mods.setup.mods")} hint={installing ? t("mods.online.installing") : job.startsWith("failed:") ? t("mods.online.failed", { why: job.slice(7) }) : modsOk ? t("mods.setup.modsOk") : t("mods.setup.modsHint")}>
          {!modsOk && (
            <Button size="sm" variant="primary" disabled={installing} onClick={() => void act("online_prepare")}>
              {installing ? <Spinner className="size-3.5" /> : null} {installing ? t("mods.setup.installing") : t("mods.setup.install")}
            </Button>
          )}
        </Step>
        <Step n={2} icon={<MessageCircle />} done={chatOk} title={t("mods.setup.murchat")} hint={chatOk && who ? t("mods.murchat.me", { name: `${who.name}#${who.tag}` }) : m.wanted ? chatText : t("mods.setup.murchatHint")}>
          {!chatOk && (
            <Button size="sm" variant="primary" disabled={m.wanted && m.state === "asking"} onClick={() => void act("connect")}>
              <MessageCircle className="size-3.5" /> {m.wanted ? t("mods.setup.again") : t("mods.murchat.connect")}
            </Button>
          )}
        </Step>
        <Step n={3} icon={<UserRound />} done={nameOk} title={t("mods.setup.name")} hint={t("mods.setup.nameHint")}>
          <Input
            value={name}
            maxLength={20}
            placeholder={t("mods.setup.namePlaceholder")}
            onChange={(e) => {
              setTyped(true)
              setName(e.target.value.replace(/[^A-Za-z0-9_.-]/g, ""))
            }}
            className="w-56"
            aria-label={t("mods.setup.name")}
          />
        </Step>
        <Step n={4} icon={<Users />} done={lobbyOk} title={t("mods.setup.lobby")} hint={mode === "new" ? t("mods.setup.lobbyNew") : t("mods.setup.lobbyCode")}>
          <div className="flex flex-wrap items-center gap-2">
            <Segmented
              size="sm"
              label={t("mods.setup.lobby")}
              value={mode}
              onChange={(v) => setMode(v === "code" ? "code" : "new")}
              options={[
                { value: "new", label: t("mods.setup.new") },
                { value: "code", label: t("mods.setup.byCode") },
              ]}
            />
            {mode === "code" && (
              <Input value={code} maxLength={6} placeholder="ABC123" onChange={(e) => setCode(e.target.value.toUpperCase().replace(/[^A-Z0-9]/g, ""))} className="w-32 font-mono tracking-[0.2em]" aria-label={t("mods.multi.code")} />
            )}
          </div>
        </Step>
      </ol>
    </Dialog>
  )
}

function Step({ n, icon, done, title, hint, children }: { n: number; icon: React.ReactNode; done: boolean; title: string; hint?: React.ReactNode; children?: React.ReactNode }) {
  return (
    <li className={cn("flex items-start gap-3 rounded-lg border px-4 py-3 transition-colors", done ? "border-[rgb(34_197_94/0.35)] bg-[rgb(34_197_94/0.06)]" : "border-line-2 bg-fill-1")}>
      <span className={cn("mt-0.5 grid size-7 shrink-0 place-items-center rounded-full text-secondary font-semibold [&_svg]:size-4", done ? "bg-ok text-black" : "bg-fill-2 text-fg-2")}>{done ? <Check /> : n}</span>
      <div className="min-w-0 flex-1">
        <p className="flex items-center gap-2 text-body font-semibold text-fg">
          <span className="text-fg-3 [&_svg]:size-4">{icon}</span>
          {title}
        </p>
        {hint && <p className="mt-0.5 text-secondary text-fg-3">{hint}</p>}
        {children && <div className="mt-2.5">{children}</div>}
      </div>
    </li>
  )
}

import { Globe } from "lucide-react"
import { useCallback, useEffect, useState } from "react"
import { OnlineSetup } from "@/features/mods/online-setup"
import { Switch } from "@/components/ui/switch"
import { Tooltip } from "@/components/ui/tooltip"
import { useT } from "@/i18n"
import { act as send } from "@/lib/api"
import { run, useStore } from "@/lib/store"
import type { ModsView as Mods } from "@/lib/types"
import { cn } from "@/lib/utils"

/**
 * LinkoArts Online beside Play: the same one switch as Mods → LinkoArts Online (the multiplayer,
 * Kerosene with it, and MurCHAT), and one line of where it stands. Its name opens the Mods page.
 */
export function OnlineChip() {
  const t = useT()
  // Not in a single-player launcher, unless it keeps the online part.
  const sp = useStore((s) => !(s.snap?.brand.online ?? s.snap?.brand.edition !== "sp"))
  const [mods, setMods] = useState<Mods | null>(null)
  const [setup, setSetup] = useState(false)
  // Quietly: a refusal here is not worth a toast every two seconds.
  const load = useCallback(async () => {
    try {
      setMods(await send<Mods>({ type: "mods" }))
    } catch {
      /* the Mods page shows what is wrong */
    }
  }, [])
  useEffect(() => {
    void load()
    const timer = window.setInterval(() => void load(), 2000)
    return () => window.clearInterval(timer)
  }, [load])
  const m = mods?.murchat
  // The single-player launcher has no online switch.
  if (sp || !mods || !m) return null
  const job = m.online_job ?? ""
  const installing = job === "installing"
  const on = Boolean(m.online)
  const status = mods.multi.status
  const line = installing
    ? t("library.online.installing")
    : job.startsWith("failed:")
      ? t("library.online.failed")
      : !on
        ? t("library.online.off")
        : m.state !== "on"
          ? // MurCHAT is not needed for the plain online: only its refusals are said as they are.
            ["revoked", "denied", "error"].includes(m.state)
            ? t("library.online.murchat", { state: (t(`mods.murchat.state.${m.state}` as never) as string) || m.state })
            : t("library.online.murchatOptional")
          : status?.state === "connected" && status.code
            ? t("library.online.lobby", { code: status.code, players: status.players })
            : status?.state === "connecting"
              ? t("library.online.connecting")
              : t("library.online.ready")
  const good = on && m.state === "on" && status?.state === "connected"
  const bad = job.startsWith("failed:") || ["revoked", "denied", "error"].includes(m.state)
  // i18n-ignore: the name of the service
  const name = "LinkoArts Online"
  // On: the setup opens, and online goes on only at its Apply. Off: at once.
  const flip = async (next: boolean) => {
    if (next) {
      setSetup(true)
      return
    }
    const view = await run<Mods>({ type: "murchat", what: "online", on: false })
    if (view) setMods(view)
  }
  return (
    <div className="flex h-12 items-center gap-3 rounded-xl border border-line-2 bg-[rgb(0_0_0/0.28)] py-1.5 pr-3 pl-3.5 backdrop-blur-md">
      <Globe className={cn("size-5 shrink-0", good ? "text-ok" : on ? "text-accent" : "text-fg-3")} />
      <Tooltip label={t("library.online.open")}>
        <button type="button" className="flex min-w-0 flex-col items-start text-left leading-tight" onClick={() => setSetup(true)}>
          <span className="text-body font-semibold text-fg">{name}</span>
          <span className={cn("max-w-[260px] truncate text-caption", good ? "text-ok" : bad ? "text-bad" : "text-fg-3")}>{line}</span>
        </button>
      </Tooltip>
      <Switch checked={on} onCheckedChange={(next) => void flip(next)} aria-label={name} />
      <OnlineSetup open={setup} onOpenChange={setSetup} mods={mods} onChange={setMods} />
    </div>
  )
}

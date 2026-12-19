import { Check, ChevronLeft, ChevronRight, CircleDashed, Heart, MessageCircle } from "lucide-react"
import { useEffect, useState } from "react"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { useT } from "@/i18n"
import { inTauri, openUrl } from "@/lib/api"
import { COMMUNITY_URL, SUPPORT_URL } from "@/lib/links"
import { allProjects, run, useStore } from "@/lib/store"
import { cn } from "@/lib/utils"

/** The steps, in order (texts under `linko.tutorial.steps.<id>`). */
const STEPS = ["welcome", "game", "nvidia", "pagefile", "mode", "shaders", "ingame", "crash", "community"] as const
type Step = (typeof STEPS)[number]

/** Kept in the window's own storage: the tutorial was shown once (its version, so a new one can be shown again). */
const SEEN_KEY = "linkoarts.tutorial.seen"
const VERSION = "1"

function seen(): boolean {
  try {
    return localStorage.getItem(SEEN_KEY) === VERSION
  } catch {
    return true
  }
}

function markSeen() {
  try {
    localStorage.setItem(SEEN_KEY, VERSION)
  } catch {
    // Without storage it shows again next time; nothing breaks.
  }
}

/** A state line under a step: done (green) or still to do. */
function State({ done, text }: { done: boolean; text: string }) {
  return (
    <p className={cn("flex items-center gap-2 rounded-md px-3 py-2 text-secondary", done ? "bg-ok/10 text-ok" : "bg-fill-2 text-fg-2")}>
      {done ? <Check className="size-4 shrink-0" /> : <CircleDashed className="size-4 shrink-0" />}
      {text}
    </p>
  )
}

/**
 * The first start's tutorial: from where the game is to what happens at the first Play, a step at a
 * time, with the launcher's own state beside the steps it can see and buttons to where each is done.
 * Shown once after the notice is agreed to; the Overview's guide opens it again.
 */
export function TutorialDialog() {
  const t = useT()
  const dialog = useStore((s) => s.dialog)
  const open = useStore((s) => s.open)
  const setView = useStore((s) => s.setView)
  const setTab = useStore((s) => s.setTab)
  const accepted = useStore((s) => s.snap?.notice_accepted ?? false)
  const files = useStore((s) => s.snap?.files.ok ?? false)
  const nvidia = useStore((s) => s.snap?.linko.nvidia_ready ?? false)
  const repo = useStore((s) => (s.snap ? (allProjects(s.snap).find((p) => p.kind === "release")?.repo ?? null) : null))
  const [step, setStep] = useState(0)
  const [auto, setAuto] = useState(false)
  // The first start: once the notice is agreed to and nothing else is asked. In the browser preview only
  // when its address asks for it (`?firstrun`), so the other screens can be shown.
  useEffect(() => {
    const wanted = inTauri || new URLSearchParams(location.search).has("firstrun")
    if (wanted && accepted && dialog === null && !seen()) setAuto(true)
  }, [accepted, dialog])
  // Shown by itself only while no other window is open: a new player's first-run screen opens a moment
  // after the notice, and the tutorial over it hid its steps (MurCHAT's sign-in among them); it comes
  // once that screen is closed.
  const shown = (auto && dialog === null) || dialog?.kind === "tutorial"
  useEffect(() => {
    if (shown) setStep(0)
  }, [shown])
  if (!shown) return null
  const close = () => {
    markSeen()
    setAuto(false)
    if (dialog?.kind === "tutorial") open(null)
  }
  const goTo = (where: "settings" | "graphics" | "overview") => {
    markSeen()
    setAuto(false)
    open(null)
    if (where === "settings") setView("settings")
    else {
      if (repo) void run({ type: "select", repo })
      setView("library")
      setTab(where)
    }
  }
  const id: Step = STEPS[step]
  const last = step === STEPS.length - 1
  const k = `linko.tutorial.steps.${id}` as const
  return (
    <Dialog
      open
      onOpenChange={(o) => !o && close()}
      eyebrow={t("linko.tutorial.progress", { step: step + 1, count: STEPS.length })}
      title={t(`${k}.title`)}
      className="w-[min(600px,calc(100vw-48px))]"
      footer={
        <>
          {last ? (
            <Button variant="primary" onClick={close}>{t("linko.tutorial.done")}</Button>
          ) : (
            <Button variant="primary" onClick={() => setStep(step + 1)}>
              {t("linko.tutorial.next")} <ChevronRight className="size-4" />
            </Button>
          )}
          {step > 0 && (
            <Button variant="ghost" onClick={() => setStep(step - 1)}>
              <ChevronLeft className="size-4" /> {t("linko.tutorial.back")}
            </Button>
          )}
          {!last && (
            <Button variant="ghost" className="mr-auto" onClick={close}>{t("linko.tutorial.skip")}</Button>
          )}
        </>
      }
    >
      <div className="space-y-4">
        <div className="flex gap-1.5" aria-hidden>
          {STEPS.map((s, i) => (
            <span key={s} className={cn("h-1 flex-1 rounded-full", i <= step ? "bg-accent" : "bg-fill-3")} />
          ))}
        </div>
        <p className="whitespace-pre-line text-body text-fg-2" data-selectable>{t(`${k}.text`)}</p>
        {id === "game" && <State done={files} text={files ? t("linko.tutorial.state.gameFound") : t("linko.tutorial.state.gameMissing")} />}
        {id === "nvidia" && <State done={nvidia} text={nvidia ? t("linko.tutorial.state.nvidiaReady") : t("linko.tutorial.state.nvidiaMissing")} />}
        {(id === "game" || id === "nvidia") && (
          <Button size="sm" onClick={() => goTo("settings")}>{t("linko.tutorial.openSettings")}</Button>
        )}
        {id === "mode" && <Button size="sm" onClick={() => goTo("graphics")}>{t("linko.tutorial.openMode")}</Button>}
        {id === "pagefile" && (
          <Button size="sm" variant="ghost" onClick={() => goTo("overview")}>{t("linko.tutorial.openGuide")}</Button>
        )}
        {id === "community" && (
          <div className="flex flex-wrap gap-2">
            <Button size="sm" onClick={() => void openUrl(COMMUNITY_URL)}>
              <MessageCircle className="size-4" /> {t("linko.links.community")}
            </Button>
            <Button size="sm" variant="ghost" onClick={() => void openUrl(SUPPORT_URL)}>
              <Heart className="size-4" /> {t("linko.links.support")}
            </Button>
          </div>
        )}
      </div>
    </Dialog>
  )
}

import { AppWindow, Copy, ExternalLink, Globe, KeyRound } from "lucide-react"
import { useEffect, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Spinner } from "@/components/ui/spinner"
import { useT } from "@/i18n"
import { openUrl } from "@/lib/api"
import { MURCHAT_URL } from "@/lib/links"
import { run, useStore } from "@/lib/store"

/**
 * Signing in to MurCHAT without the MurCHAT app (src-tauri/src/launcher/murchat_web.rs): the
 * browser opens MurCHAT's page, the player signs in there and allows the launcher; or, with the
 * browser on another device, types the short code the launcher shows. A running MurCHAT app
 * still signs in by itself, as before.
 */
export function MurchatSignInDialog({ onClose }: { onClose(): void }) {
  const t = useT()
  const mur = useStore((s) => s.snap?.murchat)
  const web = mur?.web
  const stage = web?.stage ?? "off"
  const [starting, setStarting] = useState(false)
  // «Open MurCHAT» found no MurCHAT for PC here: said under the buttons.
  const [absent, setAbsent] = useState(false)

  // Signed in (through the browser or the MurCHAT app): the window has done its work.
  useEffect(() => {
    if (mur?.signed_in) onClose()
  }, [mur?.signed_in, onClose])

  const step = async (what: "browser" | "code" | "cancel") => {
    setStarting(true)
    try {
      await run({ type: "murchat_web", what })
    } finally {
      setStarting(false)
    }
  }
  const close = () => {
    if (stage === "browser" || stage === "code") void run({ type: "murchat_web", what: "cancel" })
    onClose()
  }
  const failed = stage === "failed"
  const reason = (error: string) =>
    error === "denied"
      ? t("dialogs.murchatSignIn.denied")
      : error === "expired"
        ? t("dialogs.murchatSignIn.expired")
        : error === "revoked"
          ? t("dialogs.murchatSignIn.revoked")
          : error === "unavailable"
            ? t("dialogs.murchatSignIn.unavailable")
            : t("dialogs.murchatSignIn.failed", { error })

  return (
    <Dialog
      open
      onOpenChange={(o) => !o && close()}
      title={t("dialogs.murchatSignIn.title")}
      description={t("dialogs.murchatSignIn.description")}
      footer={<Button variant="ghost" onClick={close}>{t("common.cancel")}</Button>}
    >
      <div className="space-y-4">
        {stage === "browser" || stage === "checking" ? (
          <div className="flex items-center gap-3 rounded-lg border border-line bg-fill-1 px-4 py-3 text-body text-fg-2">
            <Spinner /> {stage === "checking" ? t("dialogs.murchatSignIn.checking") : t("dialogs.murchatSignIn.waiting")}
          </div>
        ) : stage === "code" && web?.user_code ? (
          <div className="space-y-2 rounded-lg border border-line bg-fill-1 px-4 py-3">
            <p className="text-secondary text-fg-3">{t("dialogs.murchatSignIn.codeHint")}</p>
            <div className="flex items-center gap-3">
              <span className="font-mono text-[28px] font-semibold tracking-[0.12em] text-fg" data-selectable>{web.user_code}</span>
              <Button size="sm" variant="ghost" onClick={() => { void navigator.clipboard.writeText(web.user_code ?? ""); toast.success(t("dialogs.murchatSignIn.copied")) }}>
                <Copy /> {t("dialogs.murchatSignIn.copy")}
              </Button>
            </div>
            {web.verify_url && (
              <div className="flex flex-wrap items-center gap-2">
                <p className="min-w-0 flex-1 break-all text-secondary text-fg-2" data-selectable>
                  {t("dialogs.murchatSignIn.codePage", { url: web.verify_url })}
                </p>
                <Button size="sm" variant="ghost" onClick={() => void openUrl(web.verify_url ?? "")}>
                  <ExternalLink /> {t("dialogs.murchatSignIn.openPage")}
                </Button>
              </div>
            )}
            <p className="flex items-center gap-2 text-secondary text-fg-3"><Spinner /> {t("dialogs.murchatSignIn.codeWaiting")}</p>
          </div>
        ) : (
          <>
            {failed && web?.error && (
              <p className="rounded-lg border border-warn/30 bg-warn/8 px-3 py-2 text-secondary text-fg">{reason(web.error)}</p>
            )}
            <Button variant="primary" className="w-full" disabled={starting} onClick={() => void step("browser")}>
              {starting ? <Spinner /> : <Globe />} {t("dialogs.murchatSignIn.browser")}
            </Button>
            <p className="text-secondary text-fg-3">{t("dialogs.murchatSignIn.browserHint")}</p>
            <div className="flex flex-wrap items-center gap-2">
              <Button size="sm" variant="ghost" disabled={starting} onClick={() => void step("code")}>
                <KeyRound /> {t("dialogs.murchatSignIn.code")}
              </Button>
              {/* MurCHAT for PC: opened when it is installed (murchat://), else got from its
                  official site (the owner, 22 Dec 2026). */}
              <Button
                size="sm"
                variant="ghost"
                onClick={async () => {
                  const r = await run<{ opened: boolean }>({ type: "open_murchat" })
                  setAbsent(r?.opened === false)
                }}
              >
                <AppWindow /> {t("dialogs.murchatMissing.open")}
              </Button>
              <Button size="sm" variant="ghost" onClick={() => void openUrl(MURCHAT_URL)}>
                <ExternalLink /> {t("dialogs.murchatMissing.download")}
              </Button>
            </div>
            <p className="text-caption text-fg-3">{absent ? t("dialogs.murchatMissing.absent") : t("dialogs.murchatSignIn.app")}</p>
          </>
        )}
      </div>
    </Dialog>
  )
}

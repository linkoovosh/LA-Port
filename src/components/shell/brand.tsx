import { PawPrint } from "lucide-react"
import { useRef } from "react"
import { toast } from "sonner"
import { t } from "@/i18n"
import { pawsUnlocked, unlockPaws, useEdition, useTheme } from "@/lib/theme"

/** The LinkoArts mark (the yellow mask with the star, the owner's of 21 Dec 2026) and the name: "LinkoArts" in the title's face, "Launcher" beside it in the accent's colour ("Online" in the online launcher: brand.rs). */
export function Brand() {
  const theme = useTheme()
  const online = useEdition() === "mp"
  const clicks = useRef(0)
  // Seven clicks on the logo unlock a hidden look. Nothing else happens.
  const onLogo = () => {
    clicks.current += 1
    if (clicks.current < 7 || pawsUnlocked()) return
    unlockPaws()
    toast.success(t("shell.unlocked"))
  }
  return (
    <div className="flex items-center gap-2">
      <img
        src="/logo.png"
        alt=""
        onClick={onLogo}
        data-tauri-drag-region="false"
        className="size-6 rounded-[6px] [-webkit-app-region:no-drag]"
        draggable={false}
      />
      <span className="flex items-baseline leading-none">
        {/* i18n-ignore: the name "LinkoArts Launcher", in two styles */}
        <span className="font-display text-[17px] font-extrabold tracking-[-0.02em] text-fg">LinkoArts</span>
        {/* i18n-ignore: the name "LinkoArts Launcher" (or "LinkoArts Online"), in two styles */}
        <span className="ml-1.5 font-display text-[17px] font-semibold tracking-[-0.01em] text-accent-fg">{online ? "Online" : "Launcher"}</span>
      </span>
      {theme === "paws" && <PawPrint aria-hidden className="ml-1 size-3.5 text-accent-fg" />}
    </div>
  )
}

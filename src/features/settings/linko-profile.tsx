import { useCallback, useEffect, useState } from "react"
import { Segmented } from "@/components/ui/segmented"
import { useT } from "@/i18n"
import { act } from "@/lib/api"

export type KeyProfile = "classic" | "modern" | "custom"

/** The key layout the build's `controls.ini` names; null: none named yet (the build's default). */
export function useKeyProfile(onPicked?: () => void) {
  const [profile, setProfile] = useState<KeyProfile | null>(null)
  const [error, setError] = useState<string | null>(null)
  const load = useCallback(async () => {
    try {
      setProfile((await act<{ profile: KeyProfile | null }>({ type: "linko_profile" })).profile)
    } catch {
      // Kept as it was.
    }
  }, [])
  useEffect(() => {
    void load()
  }, [load])
  const pick = async (next: "classic" | "modern") => {
    setError(null)
    try {
      setProfile((await act<{ profile: KeyProfile | null }>({ type: "set_linko_profile", profile: next })).profile)
      onPicked?.()
    } catch (e) {
      setError(String(e))
    }
  }
  return { profile, pick, error }
}

/**
 * The keyboard layout of a build on larp: Classic PC (larp's default from build 0.33) or
 * Modern PC (the layout of 0.30-0.32). Written as F10 writes a pick; F10 can change it too.
 */
export function KeyProfilePick({ className, onPicked }: { className?: string; onPicked?: () => void }) {
  const t = useT()
  const { profile, pick, error } = useKeyProfile(onPicked)
  const hint =
    error ??
    (profile === "custom"
      ? t("linko.input.profile.custom")
      : profile === "classic"
        ? t("linko.input.profile.classicHint")
        : profile === "modern"
          ? t("linko.input.profile.modernHint")
          : t("linko.input.profile.none"))
  return (
    <div className={className}>
      <Segmented<"classic" | "modern">
        size="sm"
        label={t("linko.input.profile.label")}
        value={profile === "classic" || profile === "modern" ? profile : null}
        onChange={(v) => void pick(v)}
        options={[
          { value: "classic", label: t("linko.input.profile.classic") },
          { value: "modern", label: t("linko.input.profile.modern") },
        ]}
      />
      <p className="mt-1.5 text-caption text-fg-3">{hint}</p>
    </div>
  )
}

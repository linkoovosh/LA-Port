import { RotateCcw } from "lucide-react"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Switch } from "@/components/ui/switch"
import { useT } from "@/i18n"
import { run, useStore } from "@/lib/store"

/**
 * «Recommended for weak and mid-range PCs» (the owner's word of 21 Dec 2026): each lever of session
 * 1's measurement of 21 Dec 2026 (build 0.49.10, RTX 4060, the city reached by teleport, standing,
 * one run each, ±2–3 fps) as a switch of its own, off unless the player turns it on, its caption the
 * measured figure against the base (DLSS performance, scale 0.5: 46.0 fps). Nothing is turned on by
 * itself. The variables go in as the player's own lines («Ваши параметры»), so they are seen there
 * and taken out the same way; frame generation is the Mode's own setting.
 *
 * `LARP_SEND_AS_PREPARED_PARTS` is 2 or 3 in the build (sendprep.rs clamps it): the 4 measured
 * acted as 3, so 3 is set.
 */
const LEVERS = [
  { id: "parts", lines: ["LARP_SEND_AS_PREPARED_PARTS=3", "LARP_SEND_AS_PREPARED_MIN_WEIGHT=128"], fps: "48,5", best: true },
  { id: "dlssE", lines: ["LARP_DLSS_PRESET=E"], fps: "44,2", best: false },
  { id: "earlyCopy", lines: ["LARP_EARLY_COPY_KB=256"], fps: "41,7", best: false },
] as const

/** Frame generation's own (with it, 37,8 own frames; the deferred lists with it, 36,6). */
const DEFER_FG = "LARP_DEFER_LISTS_FG_GATE=0"

const name = (line: string) => line.slice(0, line.indexOf("=") + 1)

export function LaunchPresets({ switches, setSwitches }: { switches: string; setSwitches: (v: string) => void }) {
  const t = useT()
  const mode = useStore((s) => s.snap?.linko?.mode)
  const gpus = useStore((s) => s.snap?.system?.gpus ?? [])
  const fsrNeeded = useStore((s) => s.snap?.linko?.fsr_needed ?? true)
  // DLSS frame generation: NVIDIA cards with it (RTX 40 and 50), as the launcher tells them apart.
  const dlssFg = gpus.some((g) => g.vendor === "NVIDIA") && !fsrNeeded
  const lines = switches.split(/\r?\n/).filter((l) => l.trim() !== "")
  const has = (line: string) => lines.some((l) => l.trim().startsWith(name(line)))
  const withLines = (add: readonly string[], remove: readonly string[]) => {
    const names = [...add, ...remove].map(name)
    const kept = lines.filter((l) => !names.some((n) => l.trim().startsWith(n)))
    setSwitches([...kept, ...add].join("\n"))
  }
  const fgOn = mode?.framegen === "on"
  const setFg = (on: boolean) => mode && void run({ type: "set_linko_mode", mode: { ...mode, framegen: on ? "on" : "off" } })
  const anyOn = LEVERS.some((l) => has(l.lines[0])) || has(DEFER_FG) || (dlssFg && fgOn)
  const reset = () => {
    withLines([], [...LEVERS.flatMap((l) => l.lines), DEFER_FG])
    if (dlssFg && fgOn) setFg(false)
  }
  return (
    <Group title={t("linko.presets.title")} description={t("linko.presets.description")}>
      {LEVERS.map((lever) => (
        <Row
          key={lever.id}
          label={
            <span className="flex flex-wrap items-center gap-2">
              {t(`linko.presets.${lever.id}.label`)}
              {lever.best && <span className="rounded-full bg-ok/15 px-2 py-0.5 text-caption font-medium text-ok">{t("linko.presets.best")}</span>}
            </span>
          }
          hint={`${t(`linko.presets.${lever.id}.what`)} ${t("linko.presets.measured", { fps: lever.fps })}`}
        >
          <Switch checked={has(lever.lines[0])} onCheckedChange={(on) => withLines(on ? lever.lines : [], lever.lines)} aria-label={t(`linko.presets.${lever.id}.label`)} />
        </Row>
      ))}
      <Row label={t("linko.presets.fg.label")} hint={dlssFg ? `${t("linko.presets.fg.what")} ${t("linko.presets.fgMeasured")}` : t("linko.presets.fg.noCard")}>
        <Switch checked={dlssFg && fgOn} disabled={!dlssFg || !mode} onCheckedChange={setFg} aria-label={t("linko.presets.fg.label")} />
      </Row>
      <Row label={t("linko.presets.deferFg.label")} hint={`${t("linko.presets.deferFg.what")} ${t("linko.presets.deferMeasured")}`}>
        <Switch checked={has(DEFER_FG)} disabled={!dlssFg} onCheckedChange={(on) => withLines(on ? [DEFER_FG] : [], [DEFER_FG])} aria-label={t("linko.presets.deferFg.label")} />
      </Row>
      <Row label={t("linko.presets.reset")} hint={t("linko.presets.resetHint")}>
        <Button size="sm" variant="ghost" disabled={!anyOn} onClick={reset}>
          <RotateCcw /> {t("linko.presets.resetButton")}
        </Button>
      </Row>
    </Group>
  )
}

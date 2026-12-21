import { Plus } from "lucide-react"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Input, Textarea } from "@/components/ui/input"
import { useT } from "@/i18n"
import { useDraft } from "@/lib/hooks"
import { run } from "@/lib/store"
import type { Project } from "@/lib/types"
import { LaunchPresets } from "./launch-presets"
import { lineFates } from "./player-switches"

/**
 * The switches the reference lists, with an example line each: only ones the build on larp reads
 * (its docs/environment-variables.md), by its own `LARP_` names (the launcher passes them as
 * `VICTORY_`, which the build copies back to `LARP_`). Their texts are `linko.params.items.<id>`.
 */
const PARAMS = [
  { id: "audio_lock", line: "LARP_AUDIO_LOCK=1" },
  { id: "skip_intro", line: "LARP_SKIP_INTRO=1" },
  { id: "preload_threads", line: "LARP_PRELOAD_THREADS=medium" },
  { id: "no_tearing", line: "LARP_NO_TEARING=1" },
  { id: "hdr", line: "LARP_HDR=1" },
  { id: "sharpening", line: "LARP_SHARPENING=0.3" },
  { id: "stall", line: "LARP_STALL_S=10" },
] as const

/**
 * Launch options: the player's own additions to a start. The build's measured settings are set
 * first (the Mode tab chooses among them); what is written here is added last and wins, as the
 * `-More` of the build's own play.ps1 does. Below them, what each switch worth knowing does.
 */
export function LaunchTab({ project: p }: { project: Project }) {
  const t = useT()
  const l = p.launch
  const [args, setArgs] = useDraft(l.args ?? "", (v) => void run({ type: "set_project_args", repo: p.repo, value: v.trim() ? v : null }))
  const [switches, setSwitches] = useDraft(l.switches ?? "", (v) => void run({ type: "set_project_switches", repo: p.repo, value: v.trim() ? v : null }))
  // A switch's line put in place of a line of the same name, else added at the end.
  const add = (line: string) => {
    const name = line.slice(0, line.indexOf("=") + 1)
    const lines = switches.split(/\r?\n/).filter((l) => l.trim() !== "" && !l.trim().startsWith(name))
    setSwitches([...lines, line].join("\n"))
  }
  return (
    <div className="max-w-[760px] space-y-8">
      <LaunchPresets switches={switches} setSwitches={setSwitches} />
      <Group title={t("library.launch.switches")} description={t("linko.own.switchesHint")}>
        <Row stacked label={t("linko.own.yourSwitches")}>
          <div className="w-full">
            <Textarea
              value={switches}
              onChange={(e) => setSwitches(e.target.value)}
              // i18n-ignore: an environment variable, as it is written
              placeholder="LARP_NAME=value"
              className="font-mono text-secondary"
              rows={4}
              aria-label={t("library.launch.switchesLabel")}
            />
            {/* How the launcher reads what is written: lines it passes under another name, and lines it skips. */}
            {lineFates(switches).map((fate, index) => (
              <p
                key={`${index}:${fate.line}`}
                className={`mt-1.5 break-words font-mono text-caption ${fate.kind === "skipped" ? "text-warn" : "text-fg-3"}`}
              >
                {fate.kind === "skipped"
                  ? t("linko.own.skippedLine", { line: fate.line })
                  : t("linko.own.renamedLine", { line: fate.line, name: fate.name })}
              </p>
            ))}
          </div>
        </Row>
      </Group>
      <Group title={t("library.launch.args")} description={t("linko.own.argsHint")}>
        <Row stacked label={t("linko.own.yourArgs")}>
          <Input
            value={args}
            onChange={(e) => setArgs(e.target.value)}
            // i18n-ignore: an example command line
            placeholder="-- -title-argument"
            className="font-mono text-secondary"
            aria-label={t("library.launch.argsLabel")}
          />
        </Row>
      </Group>
      <section className="space-y-3">
        <div className="px-1">
          <h3 className="text-body font-semibold text-fg">{t("linko.params.title")}</h3>
          <p className="mt-0.5 text-secondary text-fg-3">{t("linko.params.description")}</p>
        </div>
        <div className="space-y-1.5 rounded-lg border border-line bg-fill-1 px-4 py-3 text-secondary text-fg-2">
          <p className="font-medium text-fg">{t("linko.params.syntax")}</p>
          <p>{t("linko.params.syntaxLines.one")}</p>
          <p>{t("linko.params.syntaxLines.wins")}</p>
          <p>{t("linko.params.syntaxLines.empty")}</p>
          <p>{t("linko.params.syntaxLines.prefix")}</p>
          <p>{t("linko.params.syntaxLines.args")}</p>
        </div>
        <div className="divide-y divide-line overflow-hidden rounded-lg border border-line bg-fill-1">
          {PARAMS.map((param) => (
            <div key={param.id} className="space-y-1.5 px-4 py-3">
              <div className="flex flex-wrap items-center justify-between gap-2">
                <code className="font-mono text-secondary text-fg">{param.line}</code>
                <Button size="sm" variant="ghost" onClick={() => add(param.line)}>
                  <Plus className="size-3.5" />
                  {t("linko.params.add")}
                </Button>
              </div>
              <p className="text-secondary text-fg-2">{t(`linko.params.items.${param.id}.what`)}</p>
              <p className="text-secondary text-fg-3">
                <span className="text-fg-2">{t("linko.params.values")}: </span>
                {t(`linko.params.items.${param.id}.values`)}
              </p>
              <p className="text-secondary text-fg-3">
                <span className="text-fg-2">{t("linko.params.hardware")}: </span>
                {t(`linko.params.items.${param.id}.hardware`)}
              </p>
            </div>
          ))}
        </div>
      </section>
    </div>
  )
}

import { AlertTriangle, Check, Keyboard, Puzzle, RotateCcw } from "lucide-react"
import { type ReactNode, useCallback, useEffect, useMemo, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Spinner } from "@/components/ui/spinner"
import { Switch } from "@/components/ui/switch"
import { KeyProfilePick } from "@/features/settings/linko-profile"
import { formatList, useT } from "@/i18n"
import { act } from "@/lib/api"
import { type Clash, clashes, clashesOf, GAME_GROUPS, type GameGroup, labelOf } from "@/lib/keymap"
import { keyName, keyOfEvent } from "@/lib/linko-keys"
import { useStore } from "@/lib/store"
import type { Action, KeyBinding, Keymap, KeyMode } from "@/lib/types"
import { cn } from "@/lib/utils"

const ESCAPE = 27

/** Keys a press here may not choose: Windows' own, and the ones that leave the window. */
function refusedKey(key: number): boolean {
  return key === 0x5b || key === 0x5c || key === 0x5d || key === 0x2c || key === 0x90 || key === 0x91 || key === 0
}

/**
 * The Keys page («Раскладка»): the game's controls (controls.ini), the keys of our mods and of the
 * build, VISE's scripts and the nitro, with every key two of them use at the same time.
 */
export function KeysView() {
  const t = useT()
  const setView = useStore((s) => s.setView)
  const [map, setMap] = useState<Keymap | null>(null)
  const [error, setError] = useState<string | null>(null)
  const [capturing, setCapturing] = useState<string | null>(null)
  const [refused, setRefused] = useState<string | null>(null)

  const load = useCallback(async () => {
    try {
      setMap(await act<Keymap>({ type: "keymap" }))
      setError(null)
    } catch (e) {
      setError(String(e))
    }
  }, [])
  useEffect(() => {
    void load()
  }, [load])

  const send = useCallback(async (action: Action) => {
    try {
      setMap(await act<Keymap>(action))
    } catch (e) {
      toast.error(String(e))
    }
  }, [])

  // While a binding waits for its key, the next press is the choice; Esc cancels.
  useEffect(() => {
    if (capturing === null) return
    const onKey = (event: KeyboardEvent) => {
      event.preventDefault()
      event.stopPropagation()
      const id = capturing
      setCapturing(null)
      ;(document.activeElement as HTMLElement | null)?.blur()
      if (event.keyCode === ESCAPE && event.code === "Escape") return
      const key = keyOfEvent(event.code, event.keyCode)
      if (refusedKey(key)) {
        setRefused(id)
        return
      }
      setRefused(null)
      if (id.startsWith("game.")) void send({ type: "set_game_key", control: id.slice(5), key })
      else if (id.startsWith("mod.")) void send({ type: "set_mod_key", id: id.slice(4), key })
      else if (id === "nitro") void send({ type: "set_nitro", key })
    }
    window.addEventListener("keydown", onKey, true)
    return () => window.removeEventListener("keydown", onKey, true)
  }, [capturing, send])

  const all = useMemo(() => (map ? clashes(map.bindings) : []), [map])

  const keyText = (key: number): string => {
    const words: Record<number, string> = {
      0x01: t("keys.key.mouse1"), 0x02: t("keys.key.mouse2"), 0x04: t("keys.key.mouse3"),
      0x05: t("keys.key.mouse4"), 0x06: t("keys.key.mouse5"),
      0x10: t("keys.key.shift"), 0x11: t("keys.key.ctrl"), 0x12: t("keys.key.alt"),
      0x20: t("keys.key.space"), 0xa0: t("keys.key.lshift"), 0xa1: t("keys.key.rshift"),
      0xa2: t("keys.key.lctrl"), 0xa3: t("keys.key.rctrl"), 0xa4: t("keys.key.lalt"), 0xa5: t("keys.key.ralt"),
    }
    if (words[key]) return words[key]
    const name = keyName(key)
    if ("text" in name) return name.text
    return t("keys.key.unknown", { code: `0x${key.toString(16).padStart(2, "0")}` })
  }
  const keysText = (keys: number[]) => (keys.length ? keys.map(keyText).join(", ") : t("keys.none"))
  const label = (b: KeyBinding): string => {
    const l = labelOf(b.id)
    if (!l) return b.id
    return "game" in l ? t(`keys.labels.game.${l.game}`) : t(`keys.labels.other.${l.other}`)
  }
  const modeText = (m: KeyMode) => t(`keys.modes.${m}`)
  const owner = (source: string) => {
    const known = ["game", "kerosene", "kerosene-multi", "build", "rp", "vise", "modmee", "script", "nitro"] as const
    const k = known.find((s) => s === source)
    return k ? t(`keys.owners.${k}`) : source
  }

  if (!map) {
    return (
      <div className="h-full overflow-y-auto">
        <div data-tauri-drag-region="deep" className="drag h-12" />
        <div className="mx-auto max-w-[760px] px-10">
          <h1 className="font-display text-page font-bold tracking-[-0.02em] text-fg">{t("keys.title")}</h1>
          <p className="mt-3 flex items-center gap-2 text-body text-fg-3">
            {error ? t("keys.failed", { error }) : <><Spinner /> {t("keys.loading")}</>}
          </p>
        </div>
      </div>
    )
  }

  /** One binding's row: its keys, who else is on them, and a way to change it. */
  const bindingRow = (b: KeyBinding, hint?: string, extra?: ReactNode) => {
    const others = clashesOf(b.id, all)
    const parts = [
      hint ?? "",
      b.when !== "any" ? t(`keys.when.${b.when}`) : "",
      b.source !== "game" ? t("keys.clashes.where", { modes: formatList(b.modes.map(modeText)) }) : "",
      refused === b.id ? t("keys.refused") : "",
    ].filter(Boolean)
    return (
      <Row
        key={b.id}
        label={
          <span className="flex items-center gap-2">
            {label(b)}
            {!b.on && <span className="rounded bg-fill-2 px-1.5 py-0.5 text-caption text-fg-3">{t("keys.off")}</span>}
          </span>
        }
        hint={
          <>
            {parts.join(" · ")}
            {others.length > 0 && (
              <span className="mt-0.5 flex items-start gap-1.5 text-warn">
                <AlertTriangle className="mt-0.5 size-3.5 shrink-0" />
                {t("keys.clashes.with", { names: formatList(others.map((o) => `${label(o)} (${owner(o.source)})`)) })}
              </span>
            )}
          </>
        }
      >
        <span className={cn("min-w-20 text-right font-mono text-secondary", others.length > 0 ? "text-warn" : "text-fg-2")}>{keysText(b.keys)}</span>
        {b.change ? (
          <Button size="sm" variant={capturing === b.id ? "primary" : "ghost"} onClick={() => setCapturing(capturing === b.id ? null : b.id)}>
            <Keyboard /> {capturing === b.id ? t("keys.press") : t("keys.change")}
          </Button>
        ) : (
          <span className="w-28 text-right text-caption text-fg-4">{t("keys.fixed")}</span>
        )}
        {extra}
      </Row>
    )
  }

  const game = map.bindings.filter((b) => b.source === "game")
  const mods = map.bindings.filter((b) => !["game", "script", "nitro"].includes(b.source))
  const scripts = map.bindings.filter((b) => b.source === "script")
  const nitro = map.bindings.find((b) => b.id === "nitro")
  const groupTitle = (g: GameGroup) => t(`keys.game.groups.${g}`)

  return (
    <div className="h-full overflow-y-auto">
      <div data-tauri-drag-region="deep" className="drag h-12" />
      <div className="mx-auto max-w-[760px] space-y-10 px-10 pb-16">
        <header>
          <h1 className="font-display text-page font-bold tracking-[-0.02em] text-fg">{t("keys.title")}</h1>
          <p className="mt-1 text-body text-fg-3">{t("keys.intro")}</p>
        </header>

        <ClashList clashes={all} label={label} owner={owner} keyText={keyText} modeText={modeText} />

        <Group title={t("keys.nitro.title")} description={t("keys.nitro.description")}>
          <Row label={t("keys.nitro.switch")} hint={t("keys.nitro.switchHint")}>
            <Switch checked={map.nitro.on} onCheckedChange={(on) => void send({ type: "set_nitro", on })} aria-label={t("keys.nitro.switch")} />
          </Row>
          {nitro &&
            bindingRow(
              nitro,
              t("keys.nitro.keyHint"),
              map.nitro.key !== map.nitro.default_key && (
                <Button size="sm" variant="ghost" onClick={() => void send({ type: "set_nitro", key: map.nitro.default_key })}>
                  <RotateCcw /> {t("keys.nitro.reset")}
                </Button>
              ),
            )}
          {!map.nitro.vise && (
            <Row label={<span className="text-warn">{t("keys.nitro.needsVise")}</span>}>
              <Button size="sm" onClick={() => setView("mods")}>
                <Puzzle /> {t("keys.nitro.toMods")}
              </Button>
            </Row>
          )}
          {map.nitro.vise && <Row label={<span className="text-secondary text-fg-3">{t("keys.nitro.hornBoost")}</span>} />}
        </Group>

        <section className="space-y-6">
          <div className="px-1">
            <h2 className="font-display text-section font-semibold text-fg">{t("keys.game.title")}</h2>
            <p className="mt-0.5 text-secondary text-fg-3">{t("keys.game.description")}</p>
            <p className="mt-2 text-secondary text-fg-2">{t("keys.game.now", { layout: t(`keys.game.layout.${map.layout}`) })}</p>
            <KeyProfilePick className="mt-2" onPicked={() => void load()} />
          </div>
          {GAME_GROUPS.map((g) => {
            const rows = game.filter((b) => b.group === g)
            if (rows.length === 0) return null
            return (
              <Group key={g} title={groupTitle(g)}>
                {rows.map((b) => bindingRow(b))}
              </Group>
            )
          })}
        </section>

        <Group title={t("keys.mods.title")} description={t("keys.mods.description")}>
          {mods.map((b) => bindingRow(b, owner(b.source)))}
        </Group>

        {scripts.length > 0 && (
          <Group title={t("keys.scripts.title")} description={t("keys.scripts.description")}>
            {scripts.map((b) => bindingRow(b))}
          </Group>
        )}
      </div>
    </div>
  )
}

/** Every key two bindings use at the same time, or that there is none. */
function ClashList({
  clashes: list,
  label,
  owner,
  keyText,
  modeText,
}: {
  clashes: Clash[]
  label: (b: KeyBinding) => string
  owner: (source: string) => string
  keyText: (key: number) => string
  modeText: (m: KeyMode) => string
}) {
  const t = useT()
  if (list.length === 0) {
    return (
      <p className="flex items-center gap-2 rounded-lg border border-line bg-fill-1 px-4 py-3 text-body text-fg-2">
        <Check className="size-4 text-ok" /> {t("keys.clashes.none")}
      </p>
    )
  }
  return (
    <section className="space-y-2 rounded-lg border border-warn/30 bg-warn/8 px-4 py-3">
      <h2 className="flex items-center gap-2 text-body font-semibold text-fg">
        <AlertTriangle className="size-4 text-warn" /> {t("keys.clashes.title")}
      </h2>
      <p className="text-secondary text-fg-3">{t("keys.clashes.description")}</p>
      <ul className="space-y-1.5">
        {list.map((c) => (
          <li key={`${c.a.id}|${c.b.id}|${c.key}`} className="text-secondary text-fg">
            {t("keys.clashes.pair", {
              key: keyText(c.key),
              a: `${label(c.a)} (${owner(c.a.source)})`,
              b: `${label(c.b)} (${owner(c.b.source)})`,
            })}
            <span className="text-fg-3"> · {t("keys.clashes.where", { modes: formatList(c.modes.map(modeText)) })}</span>
          </li>
        ))}
      </ul>
    </section>
  )
}

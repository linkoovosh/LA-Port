import { AlertTriangle, Check, History, Keyboard, Puzzle, RotateCcw, Save, Undo2 } from "lucide-react"
import { type ReactNode, useCallback, useEffect, useMemo, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Group, Row } from "@/components/ui/group"
import { Segmented } from "@/components/ui/segmented"
import { Spinner } from "@/components/ui/spinner"
import { Switch } from "@/components/ui/switch"
import { formatList, useT } from "@/i18n"
import { act } from "@/lib/api"
import { type Clash, clashes, clashesOf, GAME_GROUPS, type GameGroup, labelOf, withEdit } from "@/lib/keymap"
import { keyName, keyOfEvent } from "@/lib/linko-keys"
import { useStore } from "@/lib/store"
import type { KeyBinding, KeyEdit, Keymap, KeyMode, LayoutCopy } from "@/lib/types"
import { cn } from "@/lib/utils"

const ESCAPE = 27

/** Keys a press here may not choose: Windows' own, and the ones that leave the window. */
function refusedKey(key: number): boolean {
  return key === 0x5b || key === 0x5c || key === 0x5d || key === 0x2c || key === 0x90 || key === 0x91 || key === 0
}

/**
 * The Keys page («Раскладка»): the game's controls (controls.ini), the keys of our mods and of the
 * build, VISE's scripts and the online mod's nitro, with every key two of them use at the same time. Changes
 * are held until Save (the page shows them through `keymap_preview`); a save keeps a copy of the
 * layout first, and a kept copy can be brought back.
 */
export function KeysView() {
  const t = useT()
  const setView = useStore((s) => s.setView)
  const [map, setMap] = useState<Keymap | null>(null)
  const [error, setError] = useState<string | null>(null)
  const [capturing, setCapturing] = useState<string | null>(null)
  const [refused, setRefused] = useState<string | null>(null)
  const [edits, setEdits] = useState<KeyEdit[]>([])
  const [busy, setBusy] = useState(false)

  const load = useCallback(async () => {
    try {
      setMap(await act<Keymap>({ type: "keymap" }))
      setEdits([])
      setError(null)
    } catch (e) {
      setError(String(e))
    }
  }, [])
  useEffect(() => {
    void load()
  }, [load])
  // controls.ini changed in the game (F10's Apply) or elsewhere in the launcher: read again, the
  // changes held here kept over it.
  useEffect(() => {
    const again = () => {
      if (!edits.length) return void load()
      void act<Keymap>({ type: "keymap_preview", edits }).then(setMap, () => undefined)
    }
    window.addEventListener("linko-f10-changed", again)
    return () => window.removeEventListener("linko-f10-changed", again)
  }, [edits, load])

  // A change is held: the page shows it, nothing is written until Save.
  const change = useCallback(async (edit: KeyEdit) => {
    const next = withEdit(edits, edit)
    try {
      setMap(await act<Keymap>({ type: "keymap_preview", edits: next }))
      setEdits(next)
    } catch (e) {
      toast.error(String(e))
    }
  }, [edits])

  const save = async () => {
    setBusy(true)
    try {
      setMap(await act<Keymap>({ type: "save_keys", edits }))
      setEdits([])
      toast.success(t("keys.draft.saved"))
    } catch (e) {
      toast.error(t("keys.draft.failed", { error: String(e) }))
    } finally {
      setBusy(false)
    }
  }
  const cancel = async () => {
    await load()
    toast(t("keys.draft.cancelled"))
  }
  const restore = async (copy: LayoutCopy) => {
    setBusy(true)
    try {
      setMap(await act<Keymap>({ type: "restore_keys", name: copy.name }))
      setEdits([])
      toast.success(t("keys.copies.restored"))
    } catch (e) {
      toast.error(String(e))
    } finally {
      setBusy(false)
    }
  }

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
      if (id.startsWith("game.")) void change({ kind: "game", control: id.slice(5), key })
      else if (id.startsWith("mod.")) void change({ kind: "mod", id: id.slice(4), key })
      else if (id === "nitro") void change({ kind: "nitro", key })
    }
    window.addEventListener("keydown", onKey, true)
    return () => window.removeEventListener("keydown", onKey, true)
  }, [capturing, change])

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

        {edits.length > 0 && (
          <section className="sticky top-2 z-10 flex items-center gap-3 rounded-lg border border-accent/40 bg-bg/95 px-4 py-3 shadow-lg backdrop-blur">
            <div className="min-w-0 flex-1">
              <p className="text-body font-semibold text-fg">{t("keys.draft.title", { count: String(edits.length) })}</p>
              <p className="text-secondary text-fg-3">{t("keys.draft.hint")}</p>
            </div>
            <Button size="sm" variant="ghost" disabled={busy} onClick={() => void cancel()}>
              <Undo2 /> {t("keys.draft.cancel")}
            </Button>
            <Button size="sm" variant="primary" disabled={busy} onClick={() => void save()}>
              <Save /> {t("keys.draft.save")}
            </Button>
          </section>
        )}

        <ClashList clashes={all} label={label} owner={owner} keyText={keyText} modeText={modeText} />

        <Group title={t("keys.nitro.title")} description={t("keys.nitro.description")}>
          <Row label={t("keys.nitro.switch")} hint={t("keys.nitro.switchHint")}>
            <Switch checked={map.nitro.on} onCheckedChange={(on) => void change({ kind: "nitro", on })} aria-label={t("keys.nitro.switch")} />
          </Row>
          {nitro &&
            bindingRow(
              nitro,
              t("keys.nitro.keyHint"),
              map.nitro.key !== map.nitro.default_key && (
                <Button size="sm" variant="ghost" onClick={() => void change({ kind: "nitro", key: map.nitro.default_key })}>
                  <RotateCcw /> {t("keys.nitro.reset")}
                </Button>
              ),
            )}
          {!map.nitro.multi && (
            <Row label={<span className="text-warn">{t("keys.nitro.needsVise")}</span>}>
              <Button size="sm" onClick={() => setView("mods")}>
                <Puzzle /> {t("keys.nitro.toMods")}
              </Button>
            </Row>
          )}
          {map.nitro.multi && <Row label={<span className="text-secondary text-fg-3">{t("keys.nitro.hornBoost")}</span>} />}
        </Group>

        <section className="space-y-6">
          <div className="px-1">
            <h2 className="font-display text-section font-semibold text-fg">{t("keys.game.title")}</h2>
            <p className="mt-0.5 text-secondary text-fg-3">{t("keys.game.description")}</p>
            <p className="mt-2 text-secondary text-fg-2">{t("keys.game.now", { layout: t(`keys.game.layout.${map.layout}`) })}</p>
            <Segmented<"classic" | "modern">
              className="mt-2"
              size="sm"
              label={t("linko.input.profile.label")}
              value={map.layout === "custom" ? null : map.layout}
              onChange={(profile) => void change({ kind: "profile", profile })}
              options={[
                { value: "classic", label: t("linko.input.profile.classic") },
                { value: "modern", label: t("linko.input.profile.modern") },
              ]}
            />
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

        <Group title={t("keys.copies.title")} description={t("keys.copies.description")}>
          {map.copies.length === 0 && <Row label={<span className="text-secondary text-fg-3">{t("keys.copies.none")}</span>} />}
          {map.copies.map((c) => {
            const date = new Date(c.at * 1000).toLocaleString()
            return (
              <Row
                key={c.name}
                label={c.kind === "reset" ? t("keys.copies.reset", { build: c.build ?? "", date }) : t("keys.copies.saved", { date })}
                hint={edits.length > 0 ? t("keys.copies.saveFirst") : t(`keys.game.layout.${c.layout}`)}
              >
                <Button size="sm" variant="ghost" disabled={busy || edits.length > 0} onClick={() => void restore(c)}>
                  <History /> {t("keys.copies.restore")}
                </Button>
              </Row>
            )
          })}
        </Group>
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

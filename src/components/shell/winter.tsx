import { useEffect, useRef, useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { t } from "@/i18n"
import { useStore } from "@/lib/store"
import { pawsUnlocked, setTheme, THEMES, type Theme, themeLabel, useTheme } from "@/lib/theme"
import { flakeCount, planWinter, readWinter, weakPc, winterMoves, writeWinter, useWinterMotion } from "@/lib/winter"

/**
 * The winter look's decorations (src/lib/winter.ts): snow over the window, a garland under its top edge and a tree
 * in the bottom right corner; the snow caps on panels are CSS (`snow-cap`, src/styles.css). None of them takes a
 * click. While the game runs, the snow is not drawn at all and nothing blinks.
 */

/** Whether the game (or its shader preparation, which runs it) is running now. */
const useGameRunning = () => useStore((s) => !!s.snap?.job.running && (s.snap.job.stage_kind === "playing" || s.snap.job.stage_kind === "warming"))

/** Whether the window is in view and in focus, updated as that changes. */
function useWindowActive() {
  const read = () => ({ visible: !document.hidden, focused: document.hasFocus() })
  const [active, setActive] = useState(read)
  useEffect(() => {
    const update = () => setActive(read())
    document.addEventListener("visibilitychange", update)
    window.addEventListener("focus", update)
    window.addEventListener("blur", update)
    return () => {
      document.removeEventListener("visibilitychange", update)
      window.removeEventListener("focus", update)
      window.removeEventListener("blur", update)
    }
  }, [])
  return active
}

function useReducedMotion() {
  const query = typeof window === "undefined" ? null : window.matchMedia?.("(prefers-reduced-motion: reduce)")
  const [reduced, setReduced] = useState(!!query?.matches)
  useEffect(() => {
    if (!query) return
    const update = () => setReduced(query.matches)
    query.addEventListener("change", update)
    return () => query.removeEventListener("change", update)
  }, [query])
  return reduced
}

/** The look chosen before winter, if it can be shown here (the hidden one only once unlocked). */
function knownLook(previous: string): Theme {
  if (previous === "paws" && pawsUnlocked()) return "paws"
  return THEMES.some((look) => look.id === previous) ? (previous as Theme) : "dark"
}

let planned = false

/** Winter on at the season's first start (with the offer), the look before back after it, and the decorations. */
export function WinterHost() {
  const theme = useTheme()
  const playing = useGameRunning()
  const reducedMotion = useReducedMotion()
  const motion = useWinterMotion()
  const { visible, focused } = useWindowActive()
  const moves = winterMoves({ playing, reducedMotion, motion, visible, focused })

  useEffect(() => {
    if (planned) return
    planned = true
    const step = planWinter(theme, readWinter(), new Date())
    if (step.kind === "note") writeWinter(step.record)
    if (step.kind === "apply") {
      writeWinter(step.record)
      setTheme("winter")
      const previous = knownLook(step.record.previous)
      const back = () => {
        writeWinter({ ...step.record, state: "player" })
        setTheme(previous)
      }
      toast.custom((id) => <WinterOffer look={themeLabel(previous)} onKeep={() => toast.dismiss(id)} onBack={() => { back(); toast.dismiss(id) }} />, { duration: Infinity })
    }
    if (step.kind === "restore") {
      writeWinter(step.record)
      const previous = knownLook(step.record.previous)
      setTheme(previous)
      toast(t("shell.winter.over", { look: themeLabel(previous) }))
    }
    // The plan is made once, at the start, with the look of that moment.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [])

  // Nothing blinks while it should not move (CSS reads this).
  useEffect(() => {
    document.documentElement.toggleAttribute("data-winter-still", !moves)
  }, [moves])

  if (theme !== "winter") return null
  return (
    <>
      <WinterTree />
      {/* While the game runs, no snow at all: no canvas, no timer. */}
      {!playing && !reducedMotion && motion && <WinterSnow frozen={!moves} />}
    </>
  )
}

/** The offer at the season's first start: keep winter or go back to the look before. */
function WinterOffer({ look, onKeep, onBack }: { look: string; onKeep: () => void; onBack: () => void }) {
  return (
    <div className="glass w-[356px] rounded-lg p-4" role="dialog" aria-label={t("shell.winter.on")}>
      <p className="text-body font-semibold text-fg">{t("shell.winter.on")}</p>
      <p className="mt-1 text-secondary text-fg-2">{t("shell.winter.onHint", { look })}</p>
      <div className="mt-3 flex justify-end gap-2">
        <Button size="sm" variant="ghost" onClick={onBack}>{t("shell.winter.back")}</Button>
        <Button size="sm" variant="primary" onClick={onKeep}>{t("shell.winter.keep")}</Button>
      </div>
    </div>
  )
}

/**
 * Snow in three depths (the far flakes small and slow), at 30 frames a second: a timer of 28 ms, then the next
 * screen frame. Frozen (window hidden or out of focus) the loop stops where it is.
 */
export function WinterSnow({ frozen }: { frozen: boolean }) {
  const ref = useRef<HTMLCanvasElement>(null)
  const frozenRef = useRef(frozen)
  const kickRef = useRef<() => void>(() => undefined)
  useEffect(() => {
    frozenRef.current = frozen
    kickRef.current()
  }, [frozen])
  useEffect(() => {
    const canvas = ref.current
    const ctx = canvas?.getContext("2d")
    if (!canvas || !ctx) return
    const dpr = Math.min(2, window.devicePixelRatio || 1)
    const low = weakPc()
    let w = 0
    let h = 0
    let raf = 0
    let timer = 0
    type Flake = { x: number; y: number; r: number; s: number; a: number; d: number; o: number }
    const flakes: Flake[] = []
    const make = (anywhere: boolean): Flake => {
      const depth = Math.random()
      return { x: Math.random() * w, y: anywhere ? Math.random() * h : -8 * dpr, r: (0.7 + depth * depth * 2.4) * dpr, s: (0.3 + depth * 0.9) * dpr, a: Math.random() * 6.28, d: 0.006 + Math.random() * 0.014, o: 0.22 + depth * 0.6 }
    }
    const size = () => {
      w = canvas.width = Math.round(window.innerWidth * dpr)
      h = canvas.height = Math.round(window.innerHeight * dpr)
      const n = flakeCount(window.innerWidth, window.innerHeight, low)
      while (flakes.length < n) flakes.push(make(true))
      flakes.length = n
    }
    size()
    const draw = () => {
      ctx.clearRect(0, 0, w, h)
      ctx.fillStyle = "#eef6ff"
      for (let i = 0; i < flakes.length; i++) {
        const f = flakes[i]
        f.y += f.s
        f.a += f.d
        f.x += Math.sin(f.a) * 0.4 * dpr
        if (f.y > h + 10) {
          flakes[i] = make(false)
          continue
        }
        ctx.globalAlpha = f.o
        ctx.beginPath()
        ctx.arc(f.x, f.y, f.r, 0, 6.283)
        ctx.fill()
      }
    }
    const frame = () => {
      raf = 0
      if (frozenRef.current) return
      draw()
      timer = window.setTimeout(() => {
        timer = 0
        raf = requestAnimationFrame(frame)
      }, 28)
    }
    const kick = () => {
      if (!raf && !timer && !frozenRef.current) raf = requestAnimationFrame(frame)
    }
    kickRef.current = kick
    window.addEventListener("resize", size)
    // One still picture even when it starts frozen (a window out of focus): snow lies where it is.
    draw()
    kick()
    return () => {
      kickRef.current = () => undefined
      cancelAnimationFrame(raf)
      clearTimeout(timer)
      window.removeEventListener("resize", size)
    }
  }, [])
  return <canvas ref={ref} className="winter-snow" aria-hidden="true" />
}

/** The garland under the window's top edge: two groups of bulbs blinking in turn. */
export function WinterGarland() {
  const theme = useTheme()
  if (theme !== "winter") return null
  return (
    <div className="winter-garland" aria-hidden="true">
      <span className="winter-garland-wire" />
      <span className="winter-garland-a winter-blink" />
      <span className="winter-garland-b winter-blink" />
    </div>
  )
}

const BULBS = ["#ff4d5e", "#ffd84d", "#5ad1ff", "#c77dff", "#ff9a3d", "#6dff9a"]

/** A tree in the bottom right corner, behind the window's contents; its lights blink at 10 steps a second. */
function WinterTree() {
  const lights = Array.from({ length: 22 }, (_, i) => {
    const along = 0.1 + (i / 22) * 0.82
    const y = 60 + along * 280
    const x = 160 + Math.sin(i * 2.4) * (14 + along * 100) * 0.86
    const colour = BULBS[i % BULBS.length]
    return (
      <span
        key={i}
        className="winter-light winter-blink"
        style={{ left: `${((x / 320) * 100).toFixed(2)}%`, top: `${((y / 420) * 100).toFixed(2)}%`, background: colour, color: colour, animationDelay: `${(Math.round(((i * 0.37) % 2.4) * 10) / 10).toFixed(1)}s` }}
      />
    )
  })
  const tiers = [
    [60, 44],
    [112, 70],
    [172, 98],
    [236, 124],
    [300, 150],
  ]
  return (
    <div className="winter-tree" aria-hidden="true">
      <svg viewBox="0 0 320 420" className="size-full">
        <defs>
          <linearGradient id="winterTree" x1="0" y1="0" x2="1" y2="0">
            <stop offset="0" stopColor="#0b3326" />
            <stop offset=".55" stopColor="#16573f" />
            <stop offset="1" stopColor="#22755a" />
          </linearGradient>
        </defs>
        <ellipse cx="160" cy="398" rx="150" ry="16" fill="#eef6ff" opacity=".18" />
        {tiers.map(([y, half], i) => (
          <g key={i}>
            <path d={`M160 ${y - 58} L${160 + half} ${y + 18} Q160 ${y + 34} ${160 - half} ${y + 18} Z`} fill="url(#winterTree)" />
            <path d={`M${160 - half + 6} ${y + 17} Q160 ${y + 31} ${160 + half - 6} ${y + 17}`} fill="none" stroke="#eef6ff" strokeWidth="5" strokeLinecap="round" opacity=".85" />
          </g>
        ))}
        <rect x="148" y="330" width="24" height="44" rx="3" fill="#5a3622" />
        <path d="M160 -4 l7 15 16 2 -12 11 3 16 -14 -8 -14 8 3 -16 -12 -11 16 -2z" fill="#ffd84d" stroke="#fff3b0" strokeWidth="1.5" />
      </svg>
      {lights}
    </div>
  )
}

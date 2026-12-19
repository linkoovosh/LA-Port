import { useId } from "react"
import { cn } from "@/lib/utils"

/**
 * LinkoArts' own stencil icons (the style guide's `ui-style-icons`, the same shapes the build's
 * menus draw): a filled shape with slits the ground shows through, in the text's colour.
 * `shape` is what is filled, `slits` what is cut out of it, both on a 24 × 24 grid.
 */
const ICONS = {
  /** Multiplayer: a handshake. */
  hand: {
    shape: "M2 12.6l4.2-4.2c1-1 2.6-1 3.6 0L11.4 10l3.2-3.2c1-1 2.6-1 3.6 0L22 10.6l-7.8 7.8c-1.6 1.6-4 1.6-5.6 0z",
    slits: "M7.7 12.9l.9-.9 2.8 2.8-.9.9zM10.1 11.3l.9-.9 3 3-.9.9zM12.5 9.9l.9-.9 3 3-.9.9z",
  },
  /** The RP server's "State" role. */
  crest: {
    shape: "M12 1.5l9 3.2v6.6c0 5.6-3.8 9.6-9 11.2-5.2-1.6-9-5.6-9-11.2V4.7z",
    slits: "M12 6l1.4 3.1 3.3.3-2.5 2.2.8 3.3L12 13.2l-3 1.7.8-3.3-2.5-2.2 3.3-.3zM11.3 1.5h1.4v3.2h-1.4z",
  },
  /** The RP server's "Crime" role. */
  skull: {
    shape: "M12 2C6.8 2 3 5.6 3 10.4c0 2.8 1.3 4.8 3.2 6V20a1 1 0 0 0 1 1h9.6a1 1 0 0 0 1-1v-3.6c1.9-1.2 3.2-3.2 3.2-6C21 5.6 17.2 2 12 2z",
    slits:
      "M6 11a2.4 2.4 0 1 0 4.8 0a2.4 2.4 0 1 0-4.8 0zM13.2 11a2.4 2.4 0 1 0 4.8 0a2.4 2.4 0 1 0-4.8 0zM12 13.4l1.4 2.6h-2.8zM9.4 17.6h1.2v3.6H9.4zM13.4 17.6h1.2v3.6h-1.2z",
  },
} as const

export type StencilIconName = keyof typeof ICONS

export function StencilIcon({ name, className }: { name: StencilIconName; className?: string }) {
  const id = useId()
  const icon = ICONS[name]
  return (
    <svg viewBox="0 0 24 24" aria-hidden className={cn("size-6 shrink-0", className)}>
      <mask id={id} maskUnits="userSpaceOnUse" x="0" y="0" width="24" height="24">
        <rect width="24" height="24" fill="black" />
        <path d={icon.shape} fill="white" />
        <path d={icon.slits} fill="black" />
      </mask>
      <rect width="24" height="24" fill="currentColor" mask={`url(#${id})`} />
    </svg>
  )
}

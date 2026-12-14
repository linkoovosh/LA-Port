import { Check, ChevronsUpDown } from "lucide-react"
import { Select as S } from "radix-ui"
import { cn } from "@/lib/utils"

interface Props<T extends string> {
  value: T
  options: readonly { value: T; label: string }[]
  onChange(value: T): void
  label: string
  className?: string
  placeholder?: string
}

/** Room kept between an open list and the window's edges; the top keeps clear of the title bar (h-10). */
export const COLLISION_PADDING = { top: 48, right: 8, bottom: 8, left: 8 }

export function Select<T extends string>({ value, options, onChange, label, className, placeholder }: Props<T>) {
  return (
    <S.Root value={value} onValueChange={(v) => onChange(v as T)}>
      <S.Trigger
        aria-label={label}
        className={cn(
          "inline-flex h-8 min-w-40 cursor-pointer items-center justify-between gap-2 rounded-md border border-line bg-fill-1 px-3 text-secondary text-fg transition-colors hover:border-line-2 hover:bg-fill-2 focus-visible:outline-none focus-visible:ring-2 focus-visible:ring-accent/30",
          className,
        )}
      >
        <S.Value placeholder={placeholder} />
        <S.Icon>
          <ChevronsUpDown className="size-3.5 text-fg-3" />
        </S.Icon>
      </S.Trigger>
      <S.Portal>
        {/* A long list (the build's releases) is held inside the window: as tall as the room on the
            side it opens to (Radix opens it where there is more), kept off the title bar, and
            scrolled in the list itself, which shows its scroll bar (styles.css). */}
        <S.Content
          position="popper"
          sideOffset={6}
          collisionPadding={COLLISION_PADDING}
          className="glass z-50 max-h-[var(--radix-select-content-available-height)] min-w-[var(--radix-select-trigger-width)] overflow-hidden rounded-lg p-1"
        >
          <S.Viewport className="overscroll-contain">
            {options.map((o) => (
              <S.Item
                key={o.value}
                value={o.value}
                className="relative flex h-8 cursor-pointer select-none items-center rounded-md pr-8 pl-3 text-secondary text-fg-2 outline-none data-[highlighted]:bg-fill-3 data-[highlighted]:text-fg data-[state=checked]:text-fg"
              >
                <S.ItemText>{o.label}</S.ItemText>
                <S.ItemIndicator className="absolute right-2.5">
                  <Check className="size-3.5 text-accent-fg" />
                </S.ItemIndicator>
              </S.Item>
            ))}
          </S.Viewport>
        </S.Content>
      </S.Portal>
    </S.Root>
  )
}

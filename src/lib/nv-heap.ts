/**
 * NVIDIA's shader heap for LinkoArts build (launcher/linko_menu.rs `nv_status` / `nv_change`):
 * when the launcher asks Windows to raise it, and how much.
 *
 * Asked once was not enough: a player's driver profile «Larp (shader heap)» had 2048 MiB on the
 * morning of 13 Dec 2026 and none that evening (the profile kept, its heap gone: neither the
 * build's `nv-profile` nor the launcher takes it away, the driver or NVIDIA's app did), and the
 * game then lost the GPU with the driver's 512 MiB while the launcher, having asked once, never
 * asked again. Now what the player answered is kept: a heap found at 512 again after it had been
 * raised is asked for again, a No is not.
 */

/** How the last ask went: the heap was raised, the player said No, or it failed. */
export type HeapKept = "raised" | "declined" | "failed"

/** Where it is kept (the first version kept only that it had asked). */
export const HEAP_KEPT = "linko.nvHeap.v2"

/** The heap for a card: 2048 MiB from 12 GB of video memory (11.5 as Windows counts), 1024 below. */
export function heapFor(vramGb: number | null | undefined): 1024 | 2048 {
  return vramGb != null && vramGb >= 11.5 ? 2048 : 1024
}

/**
 * How many times in a row Windows' question was answered No (or the change failed) since the heap
 * was last raised. One No was forever until 14 Dec 2026, and players' reports that day had the
 * driver's 512 MiB, "in no profile", and the GPU lost: now it is asked at every Play until two.
 */
export const HEAP_NOS = "linko.nvHeap.nos"

/** After this many No the launcher stops asking at Play (the game's own window and the crash window still offer it). */
export const HEAP_MAX_NOS = 2

/** The No kept: the count, else one for a No or failure kept by a launcher before the count. */
export function heapNos(nos: string | null, kept: string | null): number {
  const n = Number.parseInt(nos ?? "", 10)
  if (Number.isFinite(n) && n >= 0) return n
  return kept === "declined" || kept === "failed" ? 1 : 0
}

/** Whether Windows is asked at this start: the heap at the driver's 512 MiB (none set, or no profile at all), and fewer than two No since it was raised. */
export function heapAsk(nos: number, mb: number | null | undefined): boolean {
  if (mb != null && mb > 512) return false
  return nos < HEAP_MAX_NOS
}

/**
 * The A/B of 15 Dec 2026: the heap at the driver's 512 MiB and its raise refused twice, so starts go
 * without the pipelines drawn in earlier runs kept (LARP_KEEP_DRAWN_PIPELINES=0, launcher/linko.rs).
 */
export function heapFallback(nos: number, mb: number | null | undefined): boolean {
  return (mb == null || mb <= 512) && nos >= HEAP_MAX_NOS
}

/** The No count after an ask that went `kept`: back to none once raised, one more otherwise. */
export function heapNosAfter(nos: number, kept: HeapKept): number {
  return kept === "raised" ? 0 : nos + 1
}

/** What to keep after an ask (or a start that found it raised): from the heap read again and how the change went. */
export function heapKept(note: string | null | undefined, mb: number | null | undefined): HeapKept {
  if (mb != null && mb > 512) return "raised"
  return note === "cancelled" ? "declined" : "failed"
}

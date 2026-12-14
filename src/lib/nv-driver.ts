import { mainGpu } from "@/lib/compat"
import type { SystemInfo } from "@/lib/types"

/**
 * NVIDIA drivers too old for RTX 50 with the builds: of seven hangs (0x887A0006, device hung) on
 * RTX 50 in the reports up to 15 Dec 2026, six were on 616.92, 617.14 and 617.42; on 621.47 one in
 * 117 sessions. Older than this, the player is told before Play and in the crash window.
 */
export const RTX50_MIN_DRIVER = 621

/** The driver version NVIDIA names ("621.47") from the one Windows names ("32.0.16.2147"): the last five digits of its last two parts. */
export function nvidiaDriverVersion(windows: string | null | undefined): number | null {
  const parts = (windows ?? "").trim().split(".")
  if (parts.length !== 4 || !parts.every((p) => /^\d+$/.test(p))) return null
  const digits = (parts[2] + parts[3].padStart(4, "0")).slice(-5)
  if (digits.length !== 5) return null
  return Number(`${digits.slice(0, 3)}.${digits.slice(3)}`)
}

/** Whether the PC's card is an RTX 50 and its NVIDIA driver older than {@link RTX50_MIN_DRIVER}: unknown is not old. */
export function oldRtx50Driver(system: SystemInfo | null | undefined): { version: string } | null {
  const gpu = mainGpu(system ?? null)
  if (!gpu || gpu.vendor !== "NVIDIA" || !/\bRTX\s*50\d{2}\b/i.test(gpu.name)) return null
  const version = nvidiaDriverVersion(system?.gpu_driver)
  if (version == null || version >= RTX50_MIN_DRIVER) return null
  return { version: version.toFixed(2) }
}

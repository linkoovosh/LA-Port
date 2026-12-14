import { describe, expect, it } from "vitest"
import { nvidiaDriverVersion, oldRtx50Driver } from "./nv-driver"
import type { SystemInfo } from "./types"

const pc = (name: string, driver: string | null): SystemInfo =>
  ({ gpus: [{ name, vendor: "NVIDIA", vram_gb: 12 }], gpu_driver: driver }) as unknown as SystemInfo

describe("NVIDIA's driver on RTX 50", () => {
  it("reads NVIDIA's version from the one Windows names", () => {
    expect(nvidiaDriverVersion("32.0.16.2147")).toBe(621.47)
    expect(nvidiaDriverVersion("32.0.15.6192")).toBe(561.92)
    expect(nvidiaDriverVersion("32.0.16.1692")).toBe(616.92)
    expect(nvidiaDriverVersion("32.0.16.1742")).toBe(617.42)
    expect(nvidiaDriverVersion("31.0.15.5222")).toBe(552.22)
    expect(nvidiaDriverVersion("")).toBeNull()
    expect(nvidiaDriverVersion("621.47")).toBeNull()
    expect(nvidiaDriverVersion(null)).toBeNull()
  })

  it("warns on an RTX 50 with a driver older than 621, and on nothing else", () => {
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 5070", "32.0.16.1692"))).toEqual({ version: "616.92" })
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 5070 Ti Laptop GPU", "32.0.16.1714"))).toEqual({ version: "617.14" })
    // 621 and newer: no word.
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 5080", "32.0.16.2147"))).toBeNull()
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 5080", "32.0.16.2100"))).toBeNull()
    // Not an RTX 50, or the driver unknown: no word.
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 4070", "32.0.16.1692"))).toBeNull()
    expect(oldRtx50Driver(pc("NVIDIA GeForce RTX 5060", null))).toBeNull()
  })
})

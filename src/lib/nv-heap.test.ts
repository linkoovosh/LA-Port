import { describe, expect, it } from "vitest"
import { heapAsk, heapFor, heapKept } from "./nv-heap"

describe("NVIDIA shader heap", () => {
  it("is asked for again when the driver lost it after it was raised", () => {
    // A player of 13 Dec 2026: 2048 MiB in the morning, the driver's 512 in the evening.
    expect(heapAsk("raised", 512)).toBe(true)
    expect(heapAsk(null, 512)).toBe(true)
    expect(heapAsk(null, null)).toBe(true)
  })

  it("is not asked for after a No or a failure, nor while it is raised", () => {
    expect(heapAsk("declined", 512)).toBe(false)
    expect(heapAsk("failed", 512)).toBe(false)
    expect(heapAsk(null, 2048)).toBe(false)
    expect(heapAsk("declined", 1024)).toBe(false)
  })

  it("keeps how the ask went", () => {
    expect(heapKept("done", 2048)).toBe("raised")
    expect(heapKept(null, 1024)).toBe("raised")
    expect(heapKept("cancelled", 512)).toBe("declined")
    expect(heapKept("failed", 512)).toBe("failed")
    expect(heapKept("done", 512)).toBe("failed")
  })

  it("is 2048 MiB from a 12 GB card, 1024 below", () => {
    // An RTX 5070 says 11.7 GB (11943 MB).
    expect(heapFor(11.66)).toBe(2048)
    expect(heapFor(8)).toBe(1024)
    expect(heapFor(null)).toBe(1024)
  })
})

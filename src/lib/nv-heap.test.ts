import { describe, expect, it } from "vitest"
import { heapAsk, heapFallback, heapFor, heapKept, heapNos, heapNosAfter } from "./nv-heap"

describe("NVIDIA shader heap", () => {
  it("is asked for again when the driver lost it after it was raised", () => {
    // A player of 13 Dec 2026: 2048 MiB in the morning, the driver's 512 in the evening.
    expect(heapAsk(heapNos(null, "raised"), 512)).toBe(true)
    expect(heapAsk(0, 512)).toBe(true)
    // No profile at all: the heap read as none.
    expect(heapAsk(0, null)).toBe(true)
  })

  it("is asked at every Play until two No since it was raised, and never while it is raised", () => {
    // Players of 14 Dec 2026: "in no profile", 512 MiB, the GPU lost; one No had been forever.
    let nos = heapNos(null, null)
    expect(heapAsk(nos, 512)).toBe(true)
    nos = heapNosAfter(nos, heapKept("cancelled", 512))
    expect(nos).toBe(1)
    expect(heapAsk(nos, 512)).toBe(true)
    nos = heapNosAfter(nos, heapKept("failed", 512))
    expect(heapAsk(nos, 512)).toBe(false)
    expect(heapAsk(7, 512)).toBe(false)
    // Raised: the count starts again.
    expect(heapNosAfter(2, heapKept("done", 2048))).toBe(0)
    expect(heapAsk(0, 2048)).toBe(false)
    expect(heapAsk(1, 1024)).toBe(false)
  })

  it("goes without the drawn pipelines kept once the heap is 512 and its raise was refused twice (the A/B)", () => {
    expect(heapFallback(2, 512)).toBe(true)
    expect(heapFallback(3, null)).toBe(true)
    expect(heapFallback(1, 512)).toBe(false)
    expect(heapFallback(0, 512)).toBe(false)
    expect(heapFallback(2, 1024)).toBe(false)
    expect(heapFallback(2, 2048)).toBe(false)
  })

  it("counts a No kept by an older launcher as one, so the player is asked once more", () => {
    expect(heapNos(null, "declined")).toBe(1)
    expect(heapNos(null, "failed")).toBe(1)
    expect(heapNos(null, "raised")).toBe(0)
    expect(heapNos("2", "declined")).toBe(2)
    expect(heapNos("junk", null)).toBe(0)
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

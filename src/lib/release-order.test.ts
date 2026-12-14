import { expect, it } from "vitest"
import { newestFirst } from "./release-order"

it("puts the newest release first by the numbers in its tag", () => {
  expect(newestFirst(["v0.48.9", "v0.48.14", "v0.37", "v0.48.10", "v0.48", "v0.48.13"])).toEqual(["v0.48.14", "v0.48.13", "v0.48.10", "v0.48.9", "v0.48", "v0.37"])
})

it("keeps a newest-first list as it is and leaves tags without numbers last", () => {
  const listed = Array.from({ length: 64 }, (_, i) => `v0.${100 - i}`)
  expect(newestFirst(listed)).toEqual(listed)
  expect(newestFirst(["test", "v0.10", "v0.12"])).toEqual(["v0.12", "v0.10", "test"])
})

/**
 * The build's releases newest first, by the numbers in their tags ("v0.48.14" after "v0.48.13",
 * "v0.48.10" after "v0.48.9"), whatever order GitHub listed them in. A tag without numbers goes
 * last; tags that compare the same keep their order.
 */
export function newestFirst(tags: readonly string[]): string[] {
  const numbers = (tag: string) => (tag.match(/\d+/g) ?? []).map(Number)
  const order = (a: string, b: string) => {
    const x = numbers(a)
    const y = numbers(b)
    if (!x.length || !y.length) return Number(!x.length) - Number(!y.length)
    for (let i = 0; i < Math.max(x.length, y.length); i++) {
      const d = (y[i] ?? -1) - (x[i] ?? -1)
      if (d) return d
    }
    return 0
  }
  return [...tags].sort(order)
}

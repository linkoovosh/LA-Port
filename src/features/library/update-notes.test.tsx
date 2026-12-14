import { afterEach, beforeAll, expect, it, vi } from "vitest"
import { renderToStaticMarkup } from "react-dom/server"
import { setLocale, t } from "@/i18n"
import type { Project, UpdateNotes } from "@/lib/types"
import { ProjectUpdateNotes, UpdateNotesContent, inline, paragraphs, visibleCommits } from "./update-notes"

const state = vi.hoisted(() => ({ screenshot: false }))
vi.mock("@/lib/store", () => ({ useStore: (select: (s: typeof state) => unknown) => select(state) }))
beforeAll(() => setLocale("en"))
afterEach(() => { state.screenshot = false; setLocale("en") })
const project = { repo: "private/project", built: "a".repeat(40), update: "b".repeat(40), branch: "private-branch" } as Project
const commits: UpdateNotes["commits"] = [
  { sha: "1111111a", title: "Merge is just a title", parent_count: 1 },
  { sha: "2222222b", title: "Integrate changes", parent_count: 2 },
  { sha: "3333333c", title: "Root commit", parent_count: 0 },
  { sha: "4444444d", title: "Octopus integration", parent_count: 3 },
]
const notes: UpdateNotes = { base: project.built!, head: project.update!, url: "https://github.com/owner/repo/compare/base...head", total: 25, files: 12, partial: false, category: "maintenance", commits }
const render = (n = notes) => renderToStaticMarkup(<UpdateNotesContent notes={n} error={null} />)

it("keeps details collapsed and does not expose endpoints on first render", () => {
  const html = renderToStaticMarkup(<ProjectUpdateNotes project={project} />)
  expect(html).toContain("<summary")
  expect(html).not.toContain("open=")
  expect(html).not.toContain(project.repo)
  expect(html).not.toContain(project.built)
  expect(html).toContain("lucide-git-commit-horizontal")
  expect(html).toContain("lucide-chevron-down")
})

it("omits the entire comparison in screenshot mode", () => {
  state.screenshot = true
  expect(renderToStaticMarkup(<ProjectUpdateNotes project={project} />)).toBe("")
})

it("filters by actual parents, preserving order, root commits and merge-like titles", () => {
  expect(visibleCommits(commits, false)).toEqual([commits[0], commits[2]])
  expect(visibleCommits(commits, true)).toEqual(commits)
  expect(commits).toHaveLength(4)
  expect(notes.total).toBe(25)
})

it("renders readable entries, full titles, neutral category and the existing caution", () => {
  const long = "A complete title <script> & " + "unbroken".repeat(100)
  const html = render({ ...notes, commits: [{ ...commits[0], title: long }] })
  expect(html).toContain("A complete title &lt;script&gt; &amp;")
  expect(html).toContain("unbroken".repeat(100))
  expect(html.indexOf("unbroken")).toBeLessThan(html.indexOf("1111111"))
  expect(html).toContain("Repository maintenance")
  expect(html).toContain("Changed files: 12")
  expect(html).toContain("No runtime source changes detected")
  expect(html).toContain("File paths cannot guarantee any performance or build effect.")
  expect(html).toContain("View exact comparison")
  expect(html).toContain("lucide-external-link")
  expect(html).toContain("max-h-60")
  expect(html).toContain("overflow-y-auto")
  expect(html).not.toContain('type="checkbox"')
})

it("hides real merge titles and offers an unchecked merge control", () => {
  const html = render()
  expect(html).toContain("Merge is just a title")
  expect(html).not.toContain("Integrate changes")
  expect(html).not.toContain("Octopus integration")
  expect(html).toContain('type="checkbox"')
  expect(html).toContain("Show merge commits")
  expect(html).not.toContain("checked=")
})

it("explains merge-only results and keeps the checkbox available", () => {
  const html = render({ ...notes, commits: [commits[1], commits[3]] })
  expect(html).toContain("Only merge commits are present.")
  expect(html).toContain('type="checkbox"')
  expect(html).not.toContain("<ul")
  expect(visibleCommits([commits[1], commits[3]], true)).toHaveLength(2)
})

it("handles empty and partial results without hiding warnings", () => {
  const html = render({ ...notes, commits: [], partial: true, category: "other" })
  expect(html).toContain("No commits in these results.")
  expect(html).toContain("Partial results; classification unavailable.")
  expect(html).toContain("Other or mixed changes")
  expect(html).not.toContain("No runtime source changes detected")
  expect(html).not.toContain('type="checkbox"')
})

it("retains loading and all existing error states", () => {
  const loading = renderToStaticMarkup(<UpdateNotesContent notes={null} error={null} />)
  expect(loading).toContain('aria-busy="true"')
  expect(loading).toContain("Loading changes")
  for (const [error, message] of [["rateLimit", "GitHub request limit"], ["missingBase", "Installed commit missing"], ["diverged", "History diverged"], ["unavailable", "Update details unavailable"], ["unexpected", "Could not load changes"]]) {
    const html = renderToStaticMarkup(<UpdateNotesContent notes={null} error={error} />)
    expect(html).toContain(message)
    expect(html).not.toContain("<ul")
  }
})

// LinkoArts keeps two languages.
it.each(["en", "ru"])("renders merge controls and warnings in %s", (locale) => {
  setLocale(locale)
  const html = render({ ...notes, commits: [commits[1]] })
  expect(html).toContain('type="checkbox"')
  expect(html).not.toContain("library.overview.changes.")
  expect(html).toContain("<button")
})


it.each([
  ["en", 1, "What's new? (1 commit)"],
  ["en", 2, "What's new? (2 commits)"],
  ["ru", 1, "Что нового? (1 коммит)"],
  ["ru", 2, "Что нового? (2 коммита)"],
  ["ru", 5, "Что нового? (5 коммитов)"],
])("uses %s plural rules for %s commits", (locale, count, expected) => {
  setLocale(String(locale))
  expect(t("library.overview.changes.count", { count })).toBe(expected)
})

const releases: NonNullable<UpdateNotes["releases"]> = [16, 15, 14, 13, 12].map((n) => ({
  version: `0.48.${n}`,
  text: `**0.48.${n}: правка ${n}.** Вылет \`+0x4aad563\` при поиске\nмашин рядом.\n\nС [LinkoArts Launcher](https://example.com) 0.8.8.`,
}))
const build: UpdateNotes = { base: "v0.48.11", head: "v0.48.16", url: "https://github.com/linkoovosh/LinkoArts-build/releases", total: 5, files: 0, partial: false, category: "other", commits: [], releases }

it("shows LinkoArts build's releases newest first with their texts, not commits", () => {
  setLocale("ru")
  const html = renderToStaticMarkup(<UpdateNotesContent notes={build} error={null} />)
  const at = [16, 15, 14, 13, 12].map((n) => html.indexOf(`0.48.${n}: правка ${n}.`))
  expect(at.every((i) => i > 0)).toBe(true)
  expect([...at].sort((a, b) => a - b)).toEqual(at)
  expect(html).toContain('<strong class="font-semibold">0.48.16: правка 16.</strong>')
  expect(html).toContain(">+0x4aad563</code>")
  expect(html).toContain("при поиске машин рядом.")
  expect(html).toContain("С LinkoArts Launcher 0.8.8.")
  expect(html).not.toContain("example.com")
  expect(html).toContain("Все выпуски на GitHub")
  expect(html).not.toContain("коммит")
  expect(html).not.toContain(t("library.overview.changes.missingBase"))
  expect(t("library.overview.changes.releaseCount", { count: 5 })).toBe("Что нового? (5 выпусков)")
})

it("says a release's number when only the mirror was reached, and no commit when offline", () => {
  const mirror = renderToStaticMarkup(<UpdateNotesContent notes={{ ...build, total: 1, partial: true, releases: [{ version: "0.48.16", text: null }] }} error={null} />)
  expect(mirror).toContain("Version 0.48.16")
  expect(mirror).toContain("MurCHAT mirror")
  const offline = renderToStaticMarkup(<UpdateNotesContent notes={null} error="offline" />)
  expect(offline).toContain("No connection")
  expect(offline).not.toContain("commit")
})

it("joins RELEASE.md's wrapped lines and keeps its paragraphs", () => {
  expect(paragraphs("a\nb\n\n c \n")).toEqual(["a b", "c"])
  expect(renderToStaticMarkup(<p>{inline("x **b `c`** [w](u) y")}</p>)).toBe('<p>x <strong class="font-semibold">b <code class="rounded-sm bg-fill-2 px-1 font-mono text-caption">c</code></strong> w y</p>')
})

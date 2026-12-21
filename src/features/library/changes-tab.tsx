import { useState } from "react"
import { toast } from "sonner"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Select } from "@/components/ui/select"
import { useT } from "@/i18n"
import { openUrl } from "@/lib/api"
import { run, useStore } from "@/lib/store"
import type { Project } from "@/lib/types"
import { newestFirst } from "@/lib/release-order"
import { githubVersionLinks } from "@/lib/version-links"

export function ChangesTab({ project: p }: { project: Project }) {
  const t = useT()
  const busy = useStore((s) => !!s.snap?.job.running || (s.snap?.active_builds ?? 0) > 0)
  const [confirm, setConfirm] = useState(false)
  // LinkoArts: which release of the launcher's own build Install and Update take.
  const linko = useStore((s) => s.snap?.linko)
  const versions = p.kind === "release" ? (linko?.versions ?? []) : []
  // LinkoArts: the launcher's own build (a release) has a previous build to go back to and a
  // releases page too; only the commit comparison is for builds made from a Git checkout.
  const tracked = (p.kind === "git" || p.kind === "release") && !p.listing.nuked
  const links = tracked ? githubVersionLinks(p.web_url, p.built, p.update) : null
  const value = (sha: string | null) => sha || t("library.details.versionUnknown")
  const browse = (url: string) => void openUrl(url).catch((error) => toast.error(String(error)))
  return (
    <section className="max-w-[760px] space-y-4">
      <h2 className="font-semibold">{t("library.tabs.changes")}</h2>
      <dl className="space-y-3 rounded-xl border border-line p-4 text-body">
        <div><dt className="text-fg-3">{t(p.kind === "release" ? "library.changes.installedVersion" : "library.changes.installed")}</dt><dd className="break-all font-mono">{value(p.built)}</dd></div>
        <div><dt className="text-fg-3">{t("library.changes.available")}</dt><dd className="break-all font-mono">{p.update ? value(p.update) : t("library.changes.noUpdate")}</dd></div>
        <div><dt className="text-fg-3">{t("library.changes.previous")}</dt><dd className="break-all font-mono">{p.previous_build === null ? "—" : value(p.previous_build)}</dd></div>
      </dl>
      {versions.length > 1 && (
        <div className="space-y-1">
          <Select
            label={t("library.changes.version")}
            value={linko?.wanted ?? "newest"}
            options={[{ value: "newest", label: t("library.changes.newest", { tag: newestFirst(versions)[0] }) }, ...newestFirst(versions).map((tag) => ({ value: tag, label: tag }))]}
            onChange={(v) => void run({ type: "set_linko_version", tag: v === "newest" ? null : v })}
          />
          <p className="text-caption text-fg-3">{t("library.changes.versionHint")}</p>
        </div>
      )}
      <div className="flex flex-wrap gap-2">
        {p.kind === "git" && !p.listing.nuked && <Button disabled={p.checking || busy} onClick={() => void run({ type: "check_repo", repo: p.repo })}>{t("library.menu.checkUpdates")}</Button>}
        {links?.compare && <Button onClick={() => browse(links.compare!)}>{t("library.changes.compare")}</Button>}
        {links && <Button variant="ghost" onClick={() => browse(links.releases)}>{t("library.changes.releases")}</Button>}
        {(p.kind === "git" || p.kind === "release") && p.previous_build !== null && <Button variant="ghost" disabled={busy} onClick={() => setConfirm(true)}>{t("library.note.restore")}</Button>}
      </div>
      <p className="text-caption text-fg-3">{t("library.changes.hint")}</p>
      <Dialog open={confirm} onOpenChange={setConfirm} title={t("library.changes.confirm")} description={t("library.changes.restoreHint")} footer={
        <>
          <Button variant="primary" disabled={busy} onClick={() => { setConfirm(false); void run({ type: "rollback", repo: p.repo }) }}>{t("common.confirm")}</Button>
          <Button variant="ghost" onClick={() => setConfirm(false)}>{t("common.cancel")}</Button>
        </>
      } />
    </section>
  )
}

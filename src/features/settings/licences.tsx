import { FileText } from "lucide-react"
import { useState } from "react"
import { Button } from "@/components/ui/button"
import { Dialog } from "@/components/ui/dialog"
import { Group, Row } from "@/components/ui/group"
import { useT } from "@/i18n"
// The repository's own licence files, built into the launcher (they open without the internet):
// LICENSE (GPL-3.0), NOTICE.md (our copyright and the brand's terms) and licenses/ (the other
// projects' licences), as L/A Port's main has them (the owner's word of 21 Dec 2026).
import gpl from "../../../LICENSE?raw"
import noticeFile from "../../../NOTICE.md?raw"

const OTHERS = import.meta.glob("../../../licenses/*", { query: "?raw", import: "default", eager: true }) as Record<string, string>

/** NOTICE.md as the window shows it: without its closing paragraph about the game's files, which
 * names the game (the launcher's texts never do; NOTICE.md itself, in the release, keeps it). */
function notice() {
  const at = noticeFile.search(/\n[^\n]*(Файлов игры здесь нет|No game files are included)/)
  return (at < 0 ? noticeFile : noticeFile.slice(0, at)).trimEnd()
}

/** The licence files of the other projects: file name to text, by name. */
function others() {
  return Object.entries(OTHERS)
    .map(([path, text]) => ({ name: path.split("/").pop() ?? path, text }))
    .sort((a, b) => a.name.localeCompare(b.name))
}

/** Settings → About: our copyright and licence, the brand's terms, and every licence text. */
export function LicencesGroup() {
  const t = useT()
  const [shown, setShown] = useState<{ title: string; text: string } | null>(null)
  const show = (title: string, text: string) => setShown({ title, text })
  return (
    <>
      <Group title={t("settings.licences.title")} description={t("settings.licences.description")}>
        <Row label={t("settings.licences.copyright")} hint={t("settings.licences.copyrightHint")}>
          <Button size="sm" variant="ghost" onClick={() => show(t("settings.licences.notice"), notice())}>
            {/* i18n-ignore: the file's name */}
            <FileText /> NOTICE.md
          </Button>
        </Row>
        <Row label={t("settings.licences.gpl")} hint={t("settings.licences.gplHint")}>
          <Button size="sm" variant="ghost" onClick={() => show("GPL-3.0", gpl)}>
            <FileText /> LICENSE
          </Button>
        </Row>
        <Row label={t("settings.licences.brand")} hint={t("settings.licences.brandHint")} />
        <Row stacked label={t("settings.licences.others")} hint={t("settings.licences.othersHint")}>
          <div className="flex flex-wrap gap-1.5">
            {others().map((o) => (
              <Button key={o.name} size="sm" variant="secondary" onClick={() => show(o.name, o.text)}>
                {o.name}
              </Button>
            ))}
          </div>
        </Row>
      </Group>
      <Dialog open={shown !== null} onOpenChange={(open) => !open && setShown(null)} title={shown?.title ?? ""} className="max-w-[760px]">
        <pre className="max-h-[60vh] overflow-auto whitespace-pre-wrap rounded-md bg-fill-1 p-3 font-mono text-caption text-fg-2">{shown?.text}</pre>
      </Dialog>
    </>
  )
}

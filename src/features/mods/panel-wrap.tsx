import { Group } from "@/components/ui/group"

/** A panel's frame: its group, or bare. At module level, not made inside a render: a component made
 *  anew each render remounts everything in it, and a text field lost its focus at every key (22.12). */
export function PanelWrap({ bare, title, description, children }: { bare: boolean; title: string; description: string; children: React.ReactNode }) {
  if (bare) return <>{children}</>
  return (
    <Group title={title} description={description}>
      {children}
    </Group>
  )
}

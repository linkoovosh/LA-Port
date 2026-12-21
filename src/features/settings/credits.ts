/** Who LinkoArts Launcher and LinkoArts build stand on, and the mods the launcher installs: the
 * «Thanks and licences» group of Settings → About (the owner's word of 21 Dec 2026). The mods'
 * lines match their cards (src-tauri/src/launcher/mods.rs: author, author_url, licence). */
export type Credit = {
  /** The text key of what it is (settings.credits.what.<key>). */
  what: string
  name: string
  author: string
  url: string | null
  licence: string
}

export const CREDITS: Credit[] = [
  { what: "vodka", name: "VODKA", author: "skuza", url: "https://github.com/skuza-oss/vodka", licence: "GPL-3.0-or-later" },
  { what: "larp", name: "larp (LarpCity)", author: "LarpCity / CNF", url: "https://github.com/larpcity/larp", licence: "GPL-3.0-or-later" },
  { what: "victory", name: "VIctory", author: "Marvisak", url: "https://github.com/Marvisak/VIctory", licence: "GPL-3.0-or-later" },
  { what: "ultrawide", name: "VI-Ultrawide", author: "outcome", url: "https://github.com/outcome/VI-Ultrawide", licence: "MIT" },
  { what: "launcher", name: "VILauncher", author: "dazacode (VIPortLive)", url: "https://github.com/dazacode/vilauncher", licence: "GPL-3.0" },
  // i18n-ignore: the mod's own name
  { what: "mod", name: "Kerosene Multi", author: "Satanas1275", url: "https://github.com/Satanas1275/Kerosene-multiplayer", licence: "CC BY-NC-SA 4.0" },
  { what: "mod", name: "Kerosene", author: "ACDevkit", url: "https://github.com/ACDevkit/Kerosene", licence: "MIT" },
  { what: "mod", name: "VISE", author: "letilav0", url: "https://github.com/letilav0/VISE", licence: "MIT" },
  // i18n-ignore: the mod's own name
  { what: "mod", name: "Modmee Character Editor", author: "Modmee", url: "https://github.com/Modmee/modmee-character-editor", licence: "GPL-3.0" },
  // i18n-ignore: the mod's own name
  { what: "mod", name: "Protagonist Swap", author: "Sweet-Victory", url: "https://github.com/Sweet-Victory/protagonist-swap-mod", licence: "GPL-3.0" },
  { what: "modImgui", name: "ViceMon", author: "PEVsufferer", url: "https://github.com/PEVsufferer/ViceMon", licence: "GPL-3.0" },
  { what: "mod", name: "Menyoo DX12", author: "joeplenty", url: "https://github.com/joeplenty/menyoo-dx12", licence: "MIT" },
  // No licence in its repository (21 Dec 2026).
  { what: "mod", name: "Meritline", author: "iamdopamine", url: "https://github.com/iamdopamine/Meritline", licence: "" },
]

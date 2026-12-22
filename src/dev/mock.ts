// A stand-in launcher for working on the UI in a plain browser (pnpm dev).
// Never part of the app: api.ts loads it only outside the Tauri window.
// ?state=fresh (nothing set up) · ready (set up and installed) · update (a newer build is out)
// · job (the download running) · nonvidia (installed, NVIDIA's files not fetched)
// · other (a build the player added by link is listed too).
// ?lang=ru or ?lang=en starts in that language, as if the player had chosen it.
// ?state=update&built=v0.48.11&update=v0.48.16 shows What's new? for those releases; &notes=mirror or &notes=offline: GitHub not reached.

import { isLocale, systemLocale } from "@/i18n/locales"
import { PORTWATCH_SAMPLE } from "./portwatch-sample"

/** The host panel's server, in the browser preview. */
let mockHost = { running: false, port: 7790, code: null as string | null, players: 0, max: 30, local: ["192.168.1.40"], log: [] as string[] }
/** Accounts on LinkoArts servers, in the browser preview (`?account=1`: signed in on the official one). */
const mockAccounts: Record<string, { name: string; via: "password" | "game"; mur_tokens: number | null }> = new URLSearchParams(location.search).has("account")
  ? { "https://linkoarst-murchat.ru/linkoarts/online": { name: "Linko", via: "game", mur_tokens: 120 } }
  : {}
function mockAccount(address: string): OnlineAccountView {
  const official = address === "https://linkoarst-murchat.ru/linkoarts/online"
  const own = address.startsWith("127.0.0.1:")
  const a = mockAccounts[address]
  return {
    address,
    official,
    own,
    busy: false,
    error: null,
    reachable: true,
    server: own
      ? { name: "LinkoArts", motd: "", rules: [], accounts: "off" }
      : { name: official ? "LinkoArts · MurCHAT" : "LinkoArts RP", motd: "Добро пожаловать на LinkoArts Online!\nСохраняйте персонажа в редакторе — он останется на сервере.", rules: ["Без читов", "Уважайте других игроков"], accounts: official ? "optional" : "required" },
    account: a ? { name: a.name, role: "player", via: a.via, token: a.via === "password", mur_tokens: a.mur_tokens, money: 250 } : null,
    murchat: { used: official, connected: true, problem: null },
  }
}
import type { Action, CleanupPart, KeyBinding, KeyEdit, Keymap, CleanupView, Graphics, LinkoMode, LogView, MacRunner, ModsView, ModView, MurchatView, OnlineAccountView, OnlinePageView, Project, ResponsibilityId, SaveBackup, Snapshot, StageKind, StorageView, UpdateNotes } from "@/lib/types"

const REPO = "linkoovosh/LinkoArts-build"
// A picture for the preview's MurCHAT people (a violet paw, as MurCHAT's).
const PAW = "data:image/svg+xml;utf8," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><rect width="64" height="64" fill="%23140f24"/><g fill="%23a77dff"><ellipse cx="23" cy="17" rx="6" ry="8"/><ellipse cx="41" cy="17" rx="6" ry="8"/><ellipse cx="12" cy="31" rx="5" ry="7"/><ellipse cx="52" cy="31" rx="5" ry="7"/><path d="M32 29c-6 0-9 5-13 10-3 4-7 6-7 12 0 6 5 8 10 7 4-1 6-2 10-2s6 1 10 2c5 1 10-1 10-7 0-6-4-8-7-12-4-5-7-10-13-10z"/></g></svg>'.replace(/%23/g, "#"))

/** The build's texts, as the launcher sends them in each language (src-tauri/locales/ru/launcher.json). */
const TEXTS: Record<string, { summary: string; highlights: string[]; blockers: string[] }> = {
  en: {
    summary:
      "A test build, tuned for NVIDIA cards with 8 GB of video memory. Measured on a Ryzen 5 7500F with an RTX 4060 at 1080p. The game with this build uses about 24 GB of RAM. It needs your own copy of the game.",
    highlights: [
      "Build 0.10 at the dock, RTX 4060: 23.7-24.9 fps with DLSS balanced, 19.0-20.5 without DLSS.",
      "DLSS quality, balanced or performance, and DLSS frame generation that F6 and F5 turn on and off while playing.",
      "The game's shaders are prepared once before the first start.",
    ],
    blockers: [
      "30 real frames per second were not reached on an RTX 4060: heavy views run at 16-18, driving in the city at 12-19.",
      "A test build: the game can crash. Save your open work before you play.",
    ],
  },
  ru: {
    summary:
      "Тестовая сборка, настроенная под видеокарты NVIDIA с 8 ГБ видеопамяти. Замеры сделаны на Ryzen 5 7500F с RTX 4060 в 1080p. Игра с этой сборкой занимает около 24 ГБ оперативной памяти. Нужна ваша собственная копия игры.",
    highlights: [
      "Билд 0.10 у причала, RTX 4060: 23,7–24,9 кадра/с с DLSS «баланс», 19,0–20,5 без DLSS.",
      "DLSS «качество», «баланс» или «скорость» и генерация кадров DLSS, которую F6 и F5 включают и выключают прямо в игре.",
      "Шейдеры игры готовятся один раз перед первым запуском.",
    ],
    blockers: [
      "30 настоящих кадров в секунду на RTX 4060 получить не удалось: тяжёлые виды идут в 16–18, езда по городу — в 12–19.",
      "Сборка тестовая: игра может вылететь. Перед игрой сохраните открытую работу.",
    ],
  },
}

const params = new URLSearchParams(location.search)

// The Keys page (keymap.rs): Classic PC, Kerosene and the online mod on, VISE on with the nitro.
const CLASSIC_KEYS: [string, string, number[], KeyBinding["when"]][] = [
  ["move_up", "move", [0x57], "any"], ["move_down", "move", [0x53], "any"], ["move_left", "move", [0x41], "any"],
  ["move_right", "move", [0x44], "any"], ["sprint", "move", [0x20], "any"], ["jump", "act", [0x42], "any"],
  ["reload", "move", [0x11], "any"], ["enter_vehicle", "act", [0x46, 0x45], "any"], ["interact", "act", [], "any"],
  ["weapon_wheel", "fight", [0x09], "any"], ["cover", "fight", [0x51, 0x04], "any"], ["crouch", "move", [0x10], "any"],
  ["look_behind", "act", [0x43], "any"], ["focus", "act", [0x14], "any"], ["menu", "menus", [0x1b], "any"],
  ["view", "menus", [0x56, 0x4d], "any"], ["dpad_up", "menus", [0x26, 0x54], "any"], ["dpad_down", "menus", [0x28], "any"],
  ["dpad_left", "menus", [0x25], "any"], ["dpad_right", "menus", [0x27], "any"], ["shoot_key", "fight", [0x58], "any"],
  ["aim_key", "fight", [0x5a], "any"], ["handbrake", "car", [0x20], "car"], ["right_stick_mouse", "camera", [0x12], "any"],
  ["right_stick_up", "camera", [0x49], "any"], ["right_stick_down", "camera", [0x4b], "any"],
  ["right_stick_left", "camera", [0x4a], "any"], ["right_stick_right", "camera", [0x4c], "any"], ["walk", "move", [0x47], "any"],
  ["horn", "car", [0x47], "car"], ["radio_wheel", "car", [0x51], "car"], ["headlights", "car", [0x48], "car"], ["vehicle_melee", "car", [0x42], "car"],
  ["left_stick_drag", "camera", [0x05], "any"], ["right_stick_drag", "camera", [0x52, 0x06], "any"],
  ["flight_throttle_up", "air", [0x57, 0x6b], "air"], ["flight_throttle_down", "air", [0x53, 0x6d], "air"],
  ["flight_yaw_left", "air", [0x41, 0x67], "air"], ["flight_yaw_right", "air", [0x44, 0x69], "air"],
  ["flight_pitch_down", "air", [0x68, 0x49], "air"], ["flight_pitch_up", "air", [0x65, 0x4b], "air"],
  ["flight_roll_left", "air", [0x64, 0x4a], "air"], ["flight_roll_right", "air", [0x66, 0x4c], "air"],
  ["flight_fire", "air", [0x20, 0x60], "air"], ["flight_gear", "air", [0x47], "air"],
]
const ALL_MODES: KeyBinding["modes"] = ["solo", "online", "rp"]
const fixedKey = (id: string, source: string, key: number, modes: KeyBinding["modes"], when: KeyBinding["when"], on = true, change = false): KeyBinding =>
  ({ id, source, keys: [key], modes, when, on, change })
const mockKeys: Keymap = {
  layout: "classic",
  file: "C:\\Users\\Player\\AppData\\Local\\LinkoArts-Launcher\\data\\7952987A\\controls.ini",
  bindings: [
    ...CLASSIC_KEYS.map(([id, group, keys, when]): KeyBinding => ({ id: `game.${id}`, source: "game", group, keys, modes: ALL_MODES, when, on: true, change: true })),
    fixedKey("mod.kerosene.menu", "kerosene", 0x74, ["solo"], "any", true, true),
    fixedKey("mod.kerosene.ghost", "kerosene", 0x21, ["solo"], "any", true, true),
    fixedKey("mod.kerosene.noclip", "kerosene", 0x7a, ["solo"], "any", true, true),
    fixedKey("mod.kerosene.first_person", "kerosene", 0x7b, ["solo"], "any", true, true),
    fixedKey("mod.kerosene.clean", "kerosene", 0x23, ["solo"], "any", true, true),
    fixedKey("mod.multi.hud", "kerosene-multi", 0x72, ["online", "rp"], "any", true, true),
    fixedKey("mod.multi.players", "kerosene-multi", 0x12, ["online", "rp"], "any", true, true),
    fixedKey("mod.multi.aid", "kerosene-multi", 0x59, ["rp"], "any", true, true),
    fixedKey("build.f5", "build", 0x74, ALL_MODES, "any", false),
    fixedKey("build.f6", "build", 0x75, ALL_MODES, "any"),
    fixedKey("build.f7", "build", 0x76, ALL_MODES, "any"),
    fixedKey("build.f8", "build", 0x77, ALL_MODES, "any"),
    fixedKey("build.f9", "build", 0x78, ALL_MODES, "any"),
    fixedKey("build.f10", "build", 0x79, ALL_MODES, "any"),
    fixedKey("build.home", "build", 0x24, ["online", "rp"], "any"),
    fixedKey("build.chat", "build", 0x54, ["online", "rp"], "any"),
    fixedKey("rp.place", "rp", 0x45, ["rp"], "foot"),
    fixedKey("vise.menu", "vise", 0x73, ["solo"], "any"),
    fixedKey("vise.horn_boost", "vise", 0x45, ["solo"], "car"),
    fixedKey("modmee.editor", "modmee", 0x71, ALL_MODES, "any"),
    fixedKey("nitro", "nitro", 0xa0, ["solo", "online", "rp"], "car", true, true),
  ],
  nitro: { on: true, key: 0xa0, multi: true, default_key: 0xa0 },
  copies: [
    { name: "controls.saved-1765812000.bak.ini", kind: "saved", build: null, at: 1765812000, layout: "custom" },
    { name: "controls.0.48.19.bak.ini", kind: "reset", build: "0.48.19", at: 1765700000, layout: "custom" },
  ],
}
const keymapView = (): Keymap => structuredClone(mockKeys)
/** The mock's page with `edits` made on `into`. */
function mockEdits(into: Keymap, edits: KeyEdit[]): Keymap {
  for (const e of edits) {
    if (e.kind === "game") {
      const b = into.bindings.find((x) => x.id === `game.${e.control}`)
      if (b) b.keys = [e.key]
      into.layout = "custom"
    } else if (e.kind === "mod") {
      const b = into.bindings.find((x) => x.id === `mod.${e.id}`)
      if (b) b.keys = e.key === null ? [] : [e.key]
    } else if (e.kind === "nitro") {
      const b = into.bindings.find((x) => x.id === "nitro")!
      if (e.on !== undefined) into.nitro.on = e.on
      if (e.key !== undefined) into.nitro.key = e.key
      b.keys = [into.nitro.key]
      b.on = into.nitro.on && into.nitro.multi
    } else {
      into.layout = e.profile
    }
  }
  return into
}
const mode = params.get("state") ?? "ready"

/** The sidebar's line of the background pass: `?ready=working|failed|after_game|build|pack`, else ready. */
let readyRetried = false
function mockReady(): import("@/lib/types").ReadyStatus {
  const none = { state: "ready", what: "", name: "", got: 0, total: 0, error: "", built: params.get("built") ?? "" } as const
  switch (readyRetried ? "working" : (params.get("ready") ?? (mode === "fresh" ? "build" : null))) {
    case "working":
      return { ...none, state: "working", what: "mod", name: "Kerosene Multiplayer", got: 14_200_000, total: 31_500_000 }
    case "build":
      return { ...none, state: "working", what: "build", name: "v0.14" }
    case "pack":
      return { ...none, state: "working", what: "pack", name: "linkoarts-rp v3", got: 2_100_000, total: 9_800_000 }
    case "after_game":
      return { ...none, state: "after_game" }
    case "failed":
      return { ...none, state: "failed", what: "mod", name: "Kerosene Multiplayer", error: "GitHub could not be reached: timed out." }
    default:
      return none
  }
}
// `?promo=1`: screenshots for videos: today's versions and texts, LinkoArts build alone, no
// played time or frame rate of the player's own; `&pc=weak` a PC the launcher warns about.
const promo = params.has("promo")
/** NVIDIA's shader heap as the runner would say it (`linko_nv_status`). */
const mockNv: { mb: number; note: "done" | "cancelled" | null } = { mb: 512, note: null }
const weakPc = params.get("pc") === "weak"
/** Whether the mock's programs put in by hand were put aside (`?foreign`). */
const mockForeignAside = { done: false }
/** The RP pack of a picked server, as rp_pack.rs `status` says it (`?pack=fail|none`). */
const mockPack = { started: 0 }
function mockPackStatus() {
  const total = 24 * 1048576
  const got = Math.min(total, Math.round(((Date.now() - mockPack.started) / 3000) * total))
  if (params.get("pack") === "none") return { state: "none", got: 0, total: 0, version: 0, error: "" }
  if (got < total) return { state: "downloading", got, total, version: 3, error: "" }
  if (params.get("pack") === "fail") return { state: "failed", got, total, version: 3, error: "РП-пак сервера не подписан LinkoArts." }
  return { state: "ready", got, total, version: 3, error: "" }
}
/** `?versions=64`: that many releases of the build, newest first, as a long list to choose from. */
const manyVersions = Math.min(Number(params.get("versions")) || 0, 200)
const mockVersions = manyVersions > 0
  ? Array.from({ length: manyVersions }, (_, i) => (i < 14 ? `v0.48.${14 - i}` : i === 14 ? "v0.48" : i < 62 ? `v0.${62 - i}` : `v0.0.${manyVersions - i}`))
  : promo ? ["v0.48.3", "v0.48.2", "v0.48.1", "v0.48"] : ["v0.14", "v0.12", "v0.11", "v0.10"]

/** The build's texts as the launcher has them now (src-tauri/src/launcher/linko.rs, locales/ru). */
const PROMO_TEXTS: Record<string, { summary: string; highlights: string[]; blockers: string[] }> = {
  en: {
    summary:
      "A test build on larp (CNF build), tuned for NVIDIA cards; AMD and Intel cards get memory settings of their own (not checked by us). It needs a lot of memory: PortWatch's testers report over 18 GB of RAM with larp. It needs your own copy of the game.",
    highlights: [
      "The settings are in the game's F10 menu: DLSS on its Upscaling tab, frame generation on its Frames tab. The Mode tab holds the same settings and a recommendation for your PC.",
      "Keys of the build: F5 on-foot mode, F6 lets the mouse go and takes it back, F7 first person, F8 a car's steering auto-centre, F9 the frame counter, F10 the menu.",
    ],
    blockers: [
      "After every build update the first start translates and compiles the shaders again: minutes on a weak CPU. Then a plain grey or blue screen waits for Enter (Start on a controller).",
      "A test build: the game can crash. Save your open work before you play.",
    ],
  },
  ru: {
    summary:
      "Тестовый билд на larp (CNF build), настроенный под видеокарты NVIDIA; у карт AMD и Intel свои настройки памяти (нами не проверены). Памяти нужно много: тестеры PortWatch пишут о более чем 18 ГБ оперативной памяти с larp. Нужна ваша собственная копия игры.",
    highlights: [
      "Настройки — в меню F10 в игре: DLSS на вкладке «Апскейл», генерация кадров на вкладке «Кадры». На вкладке «Режим» те же настройки и рекомендация для вашего ПК.",
      "Клавиши билда: F5 — режим «только пешком», F6 — отпустить и снова захватить мышь, F7 — вид от первого лица, F8 — автовыравнивание руля, F9 — счётчик кадров, F10 — меню.",
    ],
    blockers: [
      "После каждого обновления билда первый запуск заново переводит и компилирует шейдеры: на слабом процессоре это минуты. Потом однотонный серый или голубой экран ждёт нажатия Enter (Start на геймпаде).",
      "Сборка тестовая: игра может вылететь. Перед игрой сохраните открытую работу.",
    ],
  },
}
const listeners = new Set<() => void>()
const changed = () => listeners.forEach((l) => l())

/** The launcher's catalogue of mods as the preview shows it (src-tauri/src/launcher/mods.rs). */
function MOCK_MODS(some: boolean): ModView[] {
  const mod = (id: string, name: string, source: string, licence: string, requires: string[], network: boolean, installed: string | null, latest: string): ModView => ({
    id, name, source, licence, requires, network, installed, latest, checked: true, enabled: installed !== null, busy: false, error: null,
    author: /github\.com\/([^/]+)/.exec(source)?.[1], author_url: source,
  })
  // ?soloMods: the single-player launcher's page as 0.8.34 shows it: no online mod, the versions of 20 Dec 2026
  // (VISE with an update, ViceMon not looked up).
  if (params.has("soloMods"))
    return [
      mod("kerosene", "Kerosene", "https://github.com/ACDevkit/Kerosene", "MIT", [], false, "v0.11.1-linkoarts.2", "v0.11.1-linkoarts.2"),
      mod("vise", "VISE", "https://github.com/letilav0/VISE", "MIT", [], false, "v0.9.0", "v0.9.1"),
      mod("modmee", "Modmee Character Editor", "https://github.com/Modmee/modmee-character-editor", "GPL-3.0", ["vise"], false, "v0.41.1", "v0.41.1"),
      mod("protagonist-swap", "Protagonist Swap", "https://github.com/Sweet-Victory/protagonist-swap-mod", "GPL-3.0", [], false, null, "alpha-2.3"),
      { ...mod("vicemon", "ViceMon", "https://github.com/PEVsufferer/ViceMon", "GPL-3.0", [], false, "v1.0.1", ""), latest: null },
      mod("menyoo", "Menyoo DX12", "https://github.com/joeplenty/menyoo-dx12", "MIT", [], true, null, "v4.3.2"),
      mod("meritline", "Meritline", "https://github.com/iamdopamine/Meritline", "MIT", [], false, "v1.7.0", "v1.7.0"),
    ]
  return [
    promo
      ? mod("kerosene-multi", "Kerosene Multi", "https://github.com/linkoovosh/Kerosene-multiplayer", "CC BY-NC-SA 4.0", ["kerosene"], true, params.has("modsold") ? "v1.1.1-linkoarts.2" : some ? "v1.1.1-linkoarts.3" : null, "v1.1.1-linkoarts.3")
      : mod("kerosene-multi", "Kerosene Multi", "https://github.com/Satanas1275/Kerosene-multiplayer", "CC BY-NC-SA 4.0", ["kerosene"], true, some ? "1.0.1" : null, "1.0.1"),
    mod("kerosene", "Kerosene", "https://github.com/ACDevkit/Kerosene", "MIT", [], false, some ? "v0.10.0-alpha" : null, "v0.10.0-alpha"),
    mod("vise", "VISE", "https://github.com/letilav0/VISE", "MIT", [], false, some ? "v0.3.1" : null, "v0.3.2"),
    mod("modmee", "Modmee Character Editor", "https://github.com/Modmee/modmee-character-editor", "GPL-3.0", ["vise"], false, null, "v0.22.8"),
    mod("protagonist-swap", "Protagonist Swap", "https://github.com/Sweet-Victory/protagonist-swap-mod", "GPL-3.0", [], false, null, "alpha-2.0"),
    mod("vicemon", "ViceMon", "https://github.com/PEVsufferer/ViceMon", "GPL-3.0", [], false, null, "v1.0.1"),
    mod("menyoo", "Menyoo DX12", "https://github.com/joeplenty/menyoo-dx12", "MIT", [], true, null, "v3.4.2"),
    mod("meritline", "Meritline", "https://github.com/iamdopamine/Meritline", "MIT", [], false, null, "v1.0.0"),
  ]
}

const graphics: Graphics = { series_s: true, render_scale: 0.5, fix_8gb: true, bright_shadows: true, fullscreen: false, output: "Default", memory: "Normal" }
const state = {
  proxyUrl: "",
  installed: mode !== "fresh",
  built: (params.get("built") ?? (promo ? (mode === "update" ? "v0.48.2" : "v0.48.3") : "v0.10")) as string | null,
  update: (mode === "update" ? params.get("update") ?? (promo ? "v0.48.3" : "v0.11") : null) as string | null,
  previous: null as string | null,
  gameDir: mode === "fresh" ? "" : promo ? "D:\\Games" : "D:\\Games\\Game",
  // ?playing: the game runs (Stop, the first start's note), for pictures of it.
  job: (mode === "job" ? { repo: REPO, stage: "Downloading LinkoArts build" } : params.has("playing") ? { repo: REPO, stage: "Playing", stoppable: true } : null) as null | { repo: string; stage: string; stoppable?: boolean },
  log: mode === "job" ? ["== Downloading LinkoArts build", "release v0.10 of linkoovosh/LA-Port: LinkoArts-build.zip, 7253469 bytes", "downloaded 1.8 of 6.9 MB"] : ([] as string[]),
  linko: { dlss: "balanced", framegen: "off", less_shadows: false, detail: "game", fps_cap: 0, panel: true, mouse: false, start_key: true, skinning: false, rays: false, mouse_sens: 100, mouse_invert_y: false, mouse_floor: 25, memory: "normal" } as LinkoMode,
  linkoKeys: {} as Record<string, number>,
  nvidia: mode !== "nonvidia" && mode !== "fresh",
  // `?crash=device_lost` (any kind) shows the advice after a crash, as the launcher sends it.
  crash: (params.get("crash")
    ? { code: params.get("code") ?? "0x887a0005", kind: params.get("crash"), detail: params.get("detail"), small_heap: params.has("heap"), short_tdr: params.has("tdr"), before_first_frame: params.has("early"), mods: params.has("early") ? ["Kerosene", "ViceMon"] : [], vicemon_off: params.has("vicemonoff"), vicemon_not_cause: params.has("vicemonnot") }
    : null) as Snapshot["job"]["crash"],
  nvidiaBusy: false,
  // `?state=nonvidia`: AMD's FSR files not fetched either.
  amd: mode !== "nonvidia" && mode !== "fresh" && !params.has("noamd"),
  amdBusy: false,
  // `?mods=1`: Kerosene with its multiplayer and VISE installed, the multiplayer on and connected.
  mods: MOCK_MODS(params.has("mods") || params.has("modsold")),
  // MurCHAT (?murchat=1: connected, with friends).
  murchat: {
    state: params.has("murchat") ? "on" : "off",
    signed_in: params.has("murchat"),
    // The browser's sign-in (?nomurchat: no MurCHAT app here, so «Sign in» opens it).
    web: { stage: "off", error: "", user_code: null, verify_url: null, me: null } as NonNullable<MurchatView["web"]>,
    wanted: params.has("murchat"),
    use_nick: true,
    error: "",
    me: params.has("murchat") ? (promo ? { name: "Игрок", tag: "0001", handle: "Igrok", avatar: PAW } : { name: "Linko", tag: "0001", handle: "Linko", avatar: PAW }) : null,
    friends: params.has("murchat") && !promo
      ? [
          { id: "2", name: "M1lkTooth", handle: "M1lkTooth", status: "online", playing: true, joinable: true, invite: null, avatar: PAW },
          { id: "6", name: "Dima", handle: "Dima", status: "online", playing: true, joinable: true, invite: null, join: "failed:not_joinable" },
          { id: "3", name: "Кира", handle: "Kira", status: "online", playing: false, joinable: false, invite: "sent" },
          { id: "4", name: "Ёжик 99", handle: "Yozhik_99", status: "idle", playing: false, joinable: false, invite: null },
          { id: "5", name: "Женя", handle: "Zhenya", status: "offline", playing: false, joinable: false, invite: null },
        ]
      : [],
    // People from shared MurCHAT servers playing now with an open lobby.
    players: params.has("murchat") && !promo
      ? [{ id: "9", name: "Bob", handle: "Bob", status: "online", playing: true, joinable: true, invite: null, via: "Котики GTA" }]
      : [],
    asked_in: params.has("murchat") && !promo ? { from: "Кира", let_in: true } : null,
    // ?invite=1: a friend's invite, asked in the launcher.
    join: params.has("invite") ? { seq: 1, from: "Кира#0042", lobby: "code:K7Q2ZP", state: "ask" } : null,
    reports: "ask",
    report_ask: params.has("crashreport") ? { seq: 1, summary: "device_removed 0x887a0005" } : null,
    report_state: "",
    sessions: "ask",
    // ?sessionlog=1: a game ended, its log waits for the player's yes.
    session_ask: params.has("sessionlog") ? { seq: 1, summary: "session 1h 56m · 46.4 fps" } : null,
    // ?onlineoff=1: connected, online not set up yet (the setup panel opens on the switch).
    online: params.has("murchat") && !params.has("onlineoff"),
    online_job: "",
  } as ModsView["murchat"],
  multi: { enabled: params.has("mods"), lobby_code: "", name: promo ? "Igrok" : "Linko", status: params.has("mods") ? { state: "connected", role: "host", node: "ROCKNITE EU-FR 1", code: "K7Q2ZP", players: 3, ping: 41, note: "Multi: lobby K7Q2ZP" } : null, account_server: params.has("account") ? "https://linkoarst-murchat.ru/linkoarts/online" : null } as ModsView["multi"],
  wanted: null as string | null,
  args: null as string | null,
  switches: null as string | null,
  notes: "",
  other: mode === "other",
  selected: REPO,
  checkpoints: mode === "fresh" ? [] : ["Intro complete"],
  earlier: [] as string[],
  backups: (mode === "fresh"
    ? []
    : [
        { name: "2026-12-15_14-05", time: "2026-12-15 14:05", reason: "rp", folders: ["online", "rp", "single"], bytes: 3_723_900 },
        { name: "2026-12-14_20-12", time: "2026-12-14 20:12", reason: "online", folders: ["online", "single"], bytes: 3_380_100 },
        { name: "2026-12-13_11-30", time: "2026-12-13 11:30", reason: "daily", folders: ["single"], bytes: 3_036_400 },
      ]) as SaveBackup[],
  notice: params.get("notice") !== "0",
  skipUpdateWarning: false,
  saveProtection: false,
  acknowledged: [] as ResponsibilityId[],
  trusted: [] as string[],
  language: (isLocale(params.get("lang")) ? params.get("lang") : null) as string | null,
  systemLanguages: [] as string[],
}

/** As the launcher's `stage_kind` reads its (English) stages. */
function stageKind(stage: string): StageKind {
  if (!stage) return "none"
  if (stage === "Playing") return "playing"
  for (const [prefix, kind] of [["Downloading", "downloading"], ["Building", "building"], ["Warming", "warming"], ["Uninstalling", "uninstalling"], ["Moving", "moving"], ["Extracting", "importing"]] as const) {
    if (stage.startsWith(prefix)) return kind
  }
  return "other"
}

function project(locale: string): Project {
  const texts = (promo ? PROMO_TEXTS : TEXTS)[locale] ?? TEXTS.en
  return {
    name: "LinkoArts build",
    repo: REPO,
    owner: "linkoovosh",
    gpu: ["NVIDIA"],
    fps: null,
    personal_fps: state.installed && !promo ? 21.4 : null,
    playtime: state.installed && !promo ? "1h 18m" : null,
    build_job: null,
    render: null,
    verified: false,
    ...texts,
    branch: null,
    branch_chosen: false,
    advice: [],
    listing: { id: null, nuked: null, tier: null, stars: null, commits7d: null },
    // As the launcher reads today's summary ("over 18 GB of RAM"; no video memory named).
    reported: promo ? { ram_gb: 18, vram_gb: null, commit_gb: null } : { ram_gb: 24, vram_gb: 8, commit_gb: null },
    commit_short: null,
    custom: false,
    kind: "release",
    binary: null,
    web_url: `https://github.com/${REPO}`,
    installed: state.installed,
    checking: false,
    built: state.installed ? state.built : null,
    update: state.installed ? state.update : null,
    previous_build: state.previous,
    standalone: false,
    runnable: true,
    activity: state.installed && !promo ? { updated_ago: params.get("lang") === "ru" ? "Обновлён 2 дня назад" : "Updated 2 days ago", updated_when: params.get("lang") === "ru" ? "2 дня назад" : "2 days ago", pending: null, new_install: false, last_run: params.get("lang") === "ru" ? "вчера, 21:14" : "Yesterday, 21:14", warm_up: false } : null,
    launch: {
      args: state.args,
      switches: state.switches,
      script_options: null,
      script_state: { ray_tracing: false, probe_rays: false, hooks: false },
      selected_preset: null,
      graphics,
      graphics_override: false,
      keep_game_settings: false,
      notes: state.notes,
    },
  }
}

/** A build the player added by link, as the launcher lists it. */
function other(): Project {
  return {
    ...project("en"),
    name: "Example build",
    repo: "someone/example-build",
    owner: "someone",
    summary: "",
    highlights: [],
    blockers: [],
    reported: { ram_gb: null, vram_gb: null, commit_gb: null },
    personal_fps: null,
    playtime: null,
    custom: true,
    kind: "git",
    web_url: "https://github.com/someone/example-build",
    installed: false,
    built: null,
    update: null,
    previous_build: null,
    activity: null,
  }
}

const NO_RUNNER: MacRunner = { kind: "none", bottle: "", wine: "", prefix: "", metalfx: false, streamline_dir: "", problem: null, crossover: false, bottles: [], found_wine: null, streamline_ok: false }

/** LinkoArts build's controls and their own keys (controller_keys.rs LINKO_CONTROLS). */
const LINKO_DEFAULTS: [string, number][] = [
  ["forward", 0x57], ["back", 0x53], ["left", 0x41], ["right", 0x44], ["sprint", 0xa0], ["jump", 0x20],
  ["stealth", 0xa2], ["cover", 0x51], ["action", 0x45], ["vehicle", 0x46], ["reload", 0x52], ["aim", 0x5a],
  ["fire", 0x58], ["weapon_wheel", 0x09], ["look_back", 0x43], ["map", 0x56], ["pause", 0x1b],
  ["dpad_up", 0x26], ["dpad_down", 0x28], ["dpad_left", 0x25], ["dpad_right", 0x27],
  ["camera_up", 0x49], ["camera_down", 0x4b], ["camera_left", 0x4a], ["camera_right", 0x4c],
]

const system: Snapshot["system"] = weakPc
  ? {
      gpus: [{ name: "NVIDIA GeForce RTX 3050", vendor: "NVIDIA", vram_gb: 6 }],
      ram_gb: 16,
      cpu: "Intel(R) Core(TM) i5-10400F CPU @ 2.90GHz",
      cpu_cores: 12,
      translated: false,
      commit_limit_gb: 18.4,
      commit_used_gb: 9,
    }
  : params.has("olddriver")
    ? {
        // An RTX 50 on a driver older than 621 (lib/nv-driver.ts).
        gpus: [{ name: "NVIDIA GeForce RTX 5070", vendor: "NVIDIA", vram_gb: 12 }],
        ram_gb: 32,
        cpu: "AMD Ryzen 5 7500F 6-Core Processor",
        cpu_cores: 12,
        translated: false,
        commit_limit_gb: 57.6,
        commit_used_gb: 14,
        gpu_driver: "32.0.16.1692",
      }
    : {
      gpus: [{ name: params.has("rtx30") ? "NVIDIA GeForce RTX 3070" : "NVIDIA GeForce RTX 4060", vendor: "NVIDIA", vram_gb: 8 }],
      ram_gb: 32,
      cpu: "AMD Ryzen 5 7500F 6-Core Processor",
      cpu_cores: 12,
      translated: false,
      commit_limit_gb: 57.6,
      commit_used_gb: 14,
    }

function snapshot(): Snapshot {
  const locale = state.language ?? systemLocale(state.systemLanguages)
  return {
    version: params.get("ver") ?? (promo ? "0.7.14" : "0.1.0"),
    locale,
    notice_accepted: state.notice,
    brand: { name: "LinkoArts Launcher", team: "LinkoArts", site: "https://github.com/linkoovosh/LA-Port", site_label: "github.com/linkoovosh/LA-Port", source: "https://github.com/linkoovosh/LA-Port/tree/launcher", platform: "windows", edition: params.has("sp") ? "sp" : "mp", other_edition: false, online: !params.has("sp") || params.has("kept"), online_kept: params.has("sp") && params.has("kept"), sp_saves: !params.has("sp"), online_launcher: params.get("onlineLauncher") === "available" ? "available" : params.get("onlineLauncher") === "installed" ? "installed" : "soon" },
    // `?solo=1`: the build alone, as most players see it.
    list: { status: "ready", error: null, items: [project(locale)] },
    custom: state.other ? [other()] : [],
    selected: state.selected,
    settings: {
      proxy_url: state.proxyUrl,
      game_dir: state.gameDir,
      workspace: "C:\\Users\\you\\AppData\\Local\\LinkoArts-Launcher",
      install_dir_custom: false,
      cache_dir: "C:\\Users\\you\\AppData\\Local\\VIctory\\cache-victory-nvidia-b2",
      cache_dir_custom: false,
      saves_dir: "C:\\Users\\you\\AppData\\Local\\VIctory\\data-coolfox",
      saves_shared: false,
      warm_before_play: false,
      warm_pipelines: false,
      launch_args: "",
      extra_env: "",
      graphics,
      nvidia: {
        busy: state.nvidiaBusy,
        status: state.nvidiaBusy ? "Downloading NVIDIA's files…" : null,
        ready: state.nvidia,
        got_mb: state.nvidiaBusy ? 96 : 0,
        total_mb: state.nvidiaBusy ? 263 : 0,
        dir: "C:\\Users\\you\\AppData\\Local\\VIctory\\nvidia-sdk\\Streamline\\bin\\x64",
      },
      amd: {
        busy: state.amdBusy,
        status: null,
        ready: state.amd,
        got_mb: state.amdBusy ? 31 : 0,
        total_mb: state.amdBusy ? 83 : 0,
        dir: "C:\\Users\\you\\AppData\\Local\\VIctory\\amd-fidelityfx\\v2.4.0",
      },
      fsr_dll: null,
      fsr_ok: true,
      mac_runner: NO_RUNNER,
      gpu_filter: 0,
      show_nuked: false,
      list_sort: 0,
      include_exact_60_fps: false,
      list_tier: 0,
      spec_ram_gb: null,
      spec_vram_gb: null,
      backgrounds_dir: "C:\\Users\\you\\AppData\\Local\\LinkoArts-Launcher\\backgrounds",
      skip_update_warning: state.skipUpdateWarning,
      save_protection: state.saveProtection,
      agent_access: false,
      controller_keys: { on: false, controls: [] },
      linko_keys: {
        exe: "linkoarts-vi.exe",
        controls: LINKO_DEFAULTS.map(([id, default_key]) => ({ id, label: id, default_key, key: state.linkoKeys[id] ?? default_key })),
      },
      acknowledged: state.acknowledged,
      trusted: state.trusted,
      language: state.language,
    },
    files: { chosen: !!state.gameDir, ok: !!state.gameDir, empty: false, unplugged: false, missing: [], searching: false, find_error: null, version: state.gameDir ? (params.get("gameVersion") ?? "1.0.2.1") : null, version_ok: !params.has("gameVersion") || params.get("gameVersion") === "1.0.2.1", tested: "1.0.2.1" },
    tools: { ready: true, missing: [] },
    active_builds: 0,
    job: {
      running: !!state.job,
      generation: 0,
      repo: state.job?.repo ?? null,
      stage: state.job?.stage ?? "",
      stage_kind: stageKind(state.job?.stage ?? ""),
      failed: false,
      stoppable: !!state.job?.stoppable,
      log_lines: state.log.length,
      import_error: null,
      crash: state.crash,
      // ?pipelines: the game preparing its shaders, 61% of the queue made.
      pipelines: state.job && params.has("pipelines") ? { percent: 61, queued: 31790, peak: 83616, done: false } : null,
    },
    updater: { state: "current", tag: null, error: null, restart_error: null, releases: "https://github.com/linkoovosh/LA-Port/releases" },
    pending_move: null,
    presets: [],
    backgrounds: [],
    system,
    murchat: { ...state.murchat },
    // ?stale: the launcher found old shader caches and offers to clear them.
    stale_caches: params.has("stale") ? { driver_bytes: 37 * 1024 ** 3, builds_bytes: 16 * 1024 ** 3, builds: ["cache-victory-nvidia-b2", "cache-victory-nvidia-b3"] } : null,
    // ?synced: a change made in the game came in.
    f10_sync: { generation: params.has("synced") ? 1 : 0, from: params.has("synced") ? "game" : "", file: "settings.ini", live: params.has("synced") },
    linko: { mode: state.linko, nvidia_ready: state.nvidia, amd_ready: state.amd, fsr_needed: params.has("rtx30"), installed: state.installed ? state.built : null, versions: mockVersions, wanted: state.wanted, mods: state.mods.filter((m) => m.installed && m.enabled).map((m) => m.name), cache_drive: "C:", cache_free: mode === "lowdisk" ? 2_370_000_000 : 182_000_000_000, low_free: 10 * 1024 ** 3, ready: mockReady(), first_run: mode === "fresh", cold: params.has("cold"), online: mode !== "fresh" || params.has("online"), defaults_ready: mode !== "fresh" || params.has("online") },
  }
}

function modsView(): ModsView {
  return { mods: state.mods.map((m) => ({ ...m })), build_installed: state.installed, online: !params.has("sp") || params.has("kept"), multi: { ...state.multi }, murchat: { ...state.murchat, friends: state.murchat.friends.map((f) => ({ ...f })), players: (state.murchat.players ?? []).map((f) => ({ ...f })) } }
}

async function act(a: Action): Promise<unknown> {
  await new Promise((r) => setTimeout(r, 120))
  switch (a.type) {
    // The single-player launcher's "Play with others / RP" (launcher/actions.rs): the online launcher is not out in the mock unless `onlineLauncher=` says so.
    case "open_other_edition": {
      const launcher = params.get("onlineLauncher")
      return { opened: launcher === "installed" ? "program" : launcher === "available" || !params.has("sp") ? "page" : "soon" }
    }
    case "keep_online":
      params.set("kept", "1")
      break
    case "import_sp_saves":
      return "Single player 2026-12-19 21-05-07"
    case "select":
      state.selected = a.repo ?? REPO
      break
    case "add_repo_link":
      state.other = true
      state.selected = "someone/example-build"
      break
    case "open_link":
      window.open(a.url, "_blank", "noopener")
      break
    case "report":
      return {
        title: `${a.repo}: mock report`,
        text: "## What happened\n\n## Log (mock)\n",
        launcher_url: "https://github.com/linkoovosh/LA-Port/issues/new",
        build_url: `https://github.com/${a.repo}/issues/new`,
      }
    case "diagnostic_summary":
      return `LinkoArts Launcher diagnostic summary\nLauncher: LinkoArts Launcher (mock)\nProject: ${a.repo}\nLog: no log yet\n`
    case "find_game_files":
    case "set_game_dir":
      state.gameDir = "D:\\Games\\Game"
      break
    case "install":
      state.job = { repo: a.repo, stage: "Downloading LinkoArts build" }
      state.log = ["== Downloading LinkoArts build", "release v0.10 of linkoovosh/LA-Port: LinkoArts-build.zip, 7253469 bytes"]
      setTimeout(() => {
        state.job = { repo: a.repo, stage: "Extracting build ZIP" }
        state.log.push("downloaded 6.9 of 6.9 MB", "== Extracting build ZIP")
        changed()
      }, 1200)
      setTimeout(() => {
        state.job = null
        if (state.installed && state.update) {
          state.previous = state.built
          state.built = state.update
          state.update = null
        }
        state.installed = true
        state.log.push("LinkoArts build 0.10 (v0.10) is in place")
        changed()
      }, 2400)
      break
    case "play":
      return { next: "saves" }
    case "start_with_save":
      state.job = { repo: a.repo, stage: "Playing", stoppable: true }
      state.log = ["== Checking known problems", "== Playing", "LinkoArts build 0.10: 54 switches; DLSS balanced; frame generation off."]
      break
    case "stop":
      state.job = null
      break
    case "dismiss_crash":
      state.crash = null
      break
    case "cleanup":
      return cleanupView()
    case "clear_part": {
      const part = a.part
      const gone: CleanupPart[] = part === "all" ? ["old", "images", "dstorage", "shaders", "pipelines", "all"] : [part]
      for (const id of gone) mockCleanup.sizes[id] = 0
      if (part !== "all" && part !== "logs") mockCleanup.sizes.all = Math.max(0, mockCleanup.sizes.all - 1)
      mockCleanup.done = part
      return cleanupView()
    }
    case "host_status":
      return mockHost
    case "host_server":
      mockHost = a.on ? { ...mockHost, running: true, code: a.code, players: 3 } : { ...mockHost, running: false, code: null, players: 0 }
      return mockHost
    case "online_servers":
    case "add_online_server":
    case "remove_online_server":
      return {
        servers: [
          ...(mockHost.running ? [{ name: "This PC", address: "127.0.0.1:7790", code: mockHost.code ?? "", own: true, online: true, players: 3, max: 30 }] : []),
          { name: "LinkoArts · MurCHAT", address: "https://linkoarst-murchat.ru/linkoarts/online", code: "ONLINE", own: false, official: true, online: true, players: promo ? 0 : 12, max: 30 },
          { name: "LinkoArts RP", address: "https://linkoarst-murchat.ru/linkoarts/rp", code: "ONLINE", own: false, rp: true, online: true, players: promo ? 0 : 17, max: 50 },
          ...(promo
            ? []
            : [
                { name: "Серверок", address: "95.12.34.56:7790", code: "LINKO1", own: false, online: true, players: 4, max: 30 },
                { name: "У друга", address: "88.1.2.3:7790", code: "FRIEND", own: false, online: false, players: null, max: null },
              ]),
        ].map((s) => ({ ...s, account: mockAccounts[s.address] ? { name: mockAccounts[s.address].name, mur_tokens: mockAccounts[s.address].mur_tokens } : null })),
      }
    // `?foreign`: programs put in the build by hand, until put aside.
    case "foreign_mods":
      return { files: params.has("foreign") && !mockForeignAside.done ? ["mods/CptnTrainer.dll", "runner/plugins/MenyooDX12.asi", "LOCALAPPDATA/larp/mods/worldsmith.dll"] : [] }
    case "put_foreign_mods_aside":
      mockForeignAside.done = true
      return { moved: 2 }
    // `?pack=fail`: the picked server's RP pack does not hold; `?pack=none`: the server has none.
    case "prepare_pack":
      mockPack.started = Date.now()
      return mockPackStatus()
    case "pack_status":
      return mockPackStatus()
    case "retry_ready":
      readyRetried = true
      return null
    case "set_multi_server":
      state.multi = { ...state.multi, account_server: a.server || null }
      return modsView()
    case "online_account":
      return mockAccount(a.address)
    case "online_sign_in":
      if (a.password === "wrong") throw new Error("Неверное имя или пароль.")
      mockAccounts[a.address] = { name: a.name, via: "password", mur_tokens: null }
      return mockAccount(a.address)
    case "online_sign_out":
      delete mockAccounts[a.address]
      return mockAccount(a.address)
    case "online_page": {
      // ?server=down: the server does not answer; ?oldmod: the online mod is older than the server lets in.
      const official = "https://linkoarst-murchat.ru/linkoarts/online"
      const down = params.get("server") === "down"
      const multi = state.mods.find((m) => m.id === "kerosene-multi")
      const old = params.has("oldmod")
      const known = Boolean(mockAccounts[official])
      return {
        server: {
          name: "LinkoArts · MurCHAT",
          address: official,
          status: down ? { state: "down", players: null, max: null, checking: false } : { state: "up", players: promo ? 0 : 12, max: 50, checking: false },
          chosen: state.multi.account_server === official,
        },
        rp_server: {
          name: "LinkoArts RP",
          address: "https://linkoarst-murchat.ru/linkoarts/rp",
          status: down ? { state: "down", players: null, max: null, checking: false } : { state: "up", players: promo ? 0 : 17, max: 50, checking: false },
          chosen: state.multi.account_server === "https://linkoarst-murchat.ru/linkoarts/rp",
        },
        account: mockAccount(official),
        prices: known
          ? [
              { id: "character_edit", title: "Смена внешности", price: 50 },
              { id: "spawn_car", title: "Машина", price: 5 },
              { id: "spawn_air", title: "Вертолёт или самолёт", price: 10 },
              { id: "teleport_place", title: "Телепорт на место", price: 5 },
              { id: "teleport_waypoint", title: "Телепорт на метку", price: 15 },
            ]
          : [
              { id: "character_edit", title: "", price: 50 },
              { id: "spawn_car", title: "", price: 5 },
              { id: "spawn_air", title: "", price: 10 },
              { id: "teleport_place", title: "", price: 5 },
              { id: "teleport_waypoint", title: "", price: 15 },
            ],
        prices_from_server: known,
        mod: {
          installed: old ? "v1.1.1-linkoarts.7" : multi?.installed ?? null,
          latest: multi?.latest ?? null,
          release: old ? 7 : 8,
          min_release: 8,
          old,
          enabled: Boolean(multi?.enabled),
          busy: false,
          error: null,
        },
      } satisfies OnlinePageView
    }
    case "open_murchat":
      return { opened: !params.has("nomurchat") }
    case "online_top_up":
      return { opened: params.has("nomurchat") ? "site" : "murchat" }
    case "portwatch_mods":
      return { mods: PORTWATCH_SAMPLE, busy: false, error: null, updated: "2026-12-12T16:00:00Z" }
    case "mods":
      return modsView()
    case "install_mod": {
      const want = state.mods.find((m) => m.id === a.id)
      const chain = [...(want?.requires ?? []), a.id].map((id) => state.mods.find((m) => m.id === id)!).filter((m) => m.id === a.id || !m.installed)
      chain.forEach((m) => (m.busy = true))
      setTimeout(() => {
        chain.forEach((m) => Object.assign(m, { busy: false, installed: m.latest, enabled: true }))
        changed()
      }, 1500)
      changed()
      return modsView()
    }
    case "set_mod_enabled": {
      const m = state.mods.find((x) => x.id === a.id)!
      m.enabled = a.enabled
      if (a.enabled) m.requires.forEach((r) => (state.mods.find((x) => x.id === r)!.enabled = true))
      else state.mods.filter((x) => x.requires.includes(a.id)).forEach((x) => (x.enabled = false))
      changed()
      return modsView()
    }
    case "remove_mod": {
      for (const m of state.mods.filter((x) => x.id === a.id || x.requires.includes(a.id))) Object.assign(m, { installed: null, enabled: false })
      changed()
      return modsView()
    }
    case "murchat_web": {
      const m = state.murchat
      const w = m.web!
      if (a.what === "browser") {
        Object.assign(w, { stage: "browser", error: "" })
        // The player allows the launcher in the browser a moment later.
        setTimeout(() => {
          if (w.stage !== "browser") return
          Object.assign(w, { stage: "on", me: { name: "Linko", tag: "0001", handle: "Linko" } })
          m.signed_in = true
          changed()
        }, 3000)
      }
      if (a.what === "code") Object.assign(w, { stage: "code", error: "", user_code: "BCDF-2345", verify_url: "https://app.linkoarst-murchat.ru/#launcher-code" })
      if (a.what === "cancel" && w.stage !== "on") Object.assign(w, { stage: "off", user_code: null })
      if (a.what === "sign_out") {
        Object.assign(w, { stage: "off", me: null })
        m.signed_in = m.state === "on" && !!m.me
      }
      return modsView()
    }
    case "murchat": {
      const m = state.murchat
      if (a.what === "connect" && params.has("nomurchat")) {
        Object.assign(m, { wanted: true, state: "waiting" })
      } else if (a.what === "connect") {
        Object.assign(m, { wanted: true, state: "asking" })
        // The player allows the launcher in MurCHAT a moment later.
        setTimeout(() => {
          Object.assign(m, { state: "on", signed_in: true, me: { name: "Linko", tag: "0001", handle: "Linko", avatar: PAW } })
          changed()
        }, 1500)
      }
      if (a.what === "disconnect") Object.assign(m, { wanted: false, state: "off", me: null, friends: [] })
      if (a.what === "nick") m.use_nick = Boolean(a.on)
      if (a.what === "invite") for (const f of m.friends) if (a.ids?.includes(f.id)) f.invite = "sent"
      if (a.what === "clear_party") for (const f of m.friends) f.invite = null
      if (a.what === "join_friend") for (const f of [...m.friends, ...(m.players ?? [])]) if (a.ids?.includes(f.id)) f.join = "asking"
      if (a.what === "online") Object.assign(m, { online: Boolean(a.on), wanted: Boolean(a.on) })
      if (a.what === "online_prepare") for (const x of state.mods) if (x.id === "kerosene" || x.id === "kerosene-multi") Object.assign(x, { installed: x.latest, enabled: true })
      if (a.what === "reports_ask" || a.what === "reports_always" || a.what === "reports_never") m.reports = a.what.slice(8) as typeof m.reports
      if (a.what === "reports_always" || a.what === "sessions_always") Object.assign(m, { reports: "always", sessions: "always", report_ask: null, session_ask: null })
      if (a.what === "sessions_ask" || a.what === "sessions_never") Object.assign(m, { sessions: a.what.slice(9), session_ask: null })
      if (a.what === "session_send" || a.what === "session_drop") m.session_ask = null
      return modsView()
    }
    case "set_multi":
      Object.assign(state.multi, { enabled: a.enabled, lobby_code: a.lobby_code, name: a.name })
      return modsView()
    case "warm":
      state.job = { repo: a.repo, stage: "Warming up shaders (the first time takes minutes)", stoppable: true }
      state.log = ["== Warming up shaders (the first time takes minutes)"]
      setTimeout(() => {
        state.job = null
        state.log.push("25756 shaders in the cache, 229 do not translate")
        changed()
      }, 2000)
      break
    case "fix":
    case "clear_shader_cache":
      break
    case "saves_list":
      return {
        has_current: state.installed,
        this_build: [
          { title: "Continue", detail: "Use this build's active save.", kind: "continue", path: null, source: state.installed ? "current" : null },
          { title: "Start fresh", detail: "Begin a new game in a separate save profile.", kind: "fresh", path: null, source: null },
          ...state.earlier.map((title, i) => ({ title, detail: "Starts from a copy of an earlier save.", kind: "copy", path: `earlier-${i}`, source: `earlier-${i}` })),
        ],
        other_builds: [],
        favorites: state.checkpoints.map((title) => ({ title, detail: "Starts from a copy of this checkpoint.", kind: "copy", path: `checkpoint-${title}`, source: null })),
      }
    case "checkpoint":
      state.checkpoints = [...state.checkpoints, a.name.trim()]
      break
    case "import_save_zip":
      state.checkpoints = [...state.checkpoints, "Imported save"]
      changed()
      return "Imported save"
    case "save_backups":
      return state.backups
    case "restore_save_backup": {
      const now = { name: "2026-12-15_18-40", time: "2026-12-15 18:40", reason: "restore", folders: ["online", "single"], bytes: 361_200 }
      state.backups = [now, ...state.backups].slice(0, 10)
      return 2
    }
    case "use_save":
      state.earlier = [`Previous save ${state.earlier.length + 1}`, ...state.earlier]
      break
    case "delete_save":
      state.checkpoints = state.checkpoints.filter((title) => `checkpoint-${title}` !== a.path)
      state.earlier = state.earlier.filter((_, i) => `earlier-${i}` !== a.path)
      break
    case "set_linko_key": {
      // As controller_keys.rs set_linko_key: a control that had the key takes the old one.
      const keyOf = (id: string) => state.linkoKeys[id] ?? LINKO_DEFAULTS.find(([c]) => c === id)![1]
      const own = LINKO_DEFAULTS.find(([c]) => c === a.control)![1]
      const key = a.key ?? own
      const old = keyOf(a.control)
      const other = LINKO_DEFAULTS.find(([c]) => c !== a.control && keyOf(c) === key)
      if (other) state.linkoKeys[other[0]] = old
      state.linkoKeys[a.control] = key
      for (const [c, d] of LINKO_DEFAULTS) if (state.linkoKeys[c] === d) delete state.linkoKeys[c]
      break
    }
    case "set_linko_keys":
      state.linkoKeys = { ...a.keys }
      break
    case "set_linko_mode":
      state.linko = a.mode
      break
    case "linko_menu":
      return {
        state: "ready",
        // `?larp=1`: a build on larp (0.30 and newer), whose F10 keeps settings.ini.
        ...(params.has("larp") ? { format: "larp-ini" } : {}),
        items: [
          {
            var: "DARNER_TEXTURE_QUALITY",
            page: "memory",
            page_label: a.language === "ru" ? "ПАМЯТЬ" : "MEMORY",
            label: a.language === "ru" ? "КАЧЕСТВО ТЕКСТУР" : "TEXTURE QUALITY",
            live: false,
            values: [
              { value: "", label: a.language === "ru" ? "ПОЛНОЕ" : "FULL" },
              { value: "high", label: a.language === "ru" ? "ВЫСОКОЕ (МЕНЬШЕ ВИДЕОПАМЯТИ)" : "HIGH (LESS VIDEO MEMORY)" },
              { value: "half", label: a.language === "ru" ? "ПОЛОВИНА" : "HALF (LESS STILL)" },
            ],
            help: ["LESS VIDEO MEMORY, BLURRIER UP CLOSE. HIGH: TEXTURES OF", "2048+ AT HALF SIZE. MEDIUM: 1024+ (4096+ AT A QUARTER).", "RESTART."],
          },
          {
            var: "DARNER_AIM_VIGNETTE",
            page: "effects",
            page_label: a.language === "ru" ? "ЭФФЕКТЫ" : "EFFECTS",
            label: a.language === "ru" ? "ЗАТЕМНЕНИЕ ПРИ ПРИЦЕЛЕ" : "AIM VIGNETTE",
            live: true,
            values: [
              { value: "", label: a.language === "ru" ? "ВКЛ." : "ON" },
              { value: "0", label: a.language === "ru" ? "ВЫКЛ." : "OFF" },
            ],
            help: ["OFF: NO DARKENING WHEN AIMING OR AT SPEED."],
          },
        ],
        values: {
          DARNER_TEXTURE_QUALITY: { value: state.linko.memory === "all" ? "high" : "", from: state.linko.memory === "all" ? "build" : "default" },
          DARNER_AIM_VIGNETTE: { value: "0", from: "f1" },
        },
      }
    case "set_linko_menu":
    case "reset_linko_menu":
      break
    // F10's settings from a file (launcher/linko_share.rs), as the owner's "balance" file of an RTX 4060 would change a fresh settings.ini.
    case "linko_settings_import":
      return {
        changes: [
          { key: "resolution", place: "settings", from: null, to: "1920x1080" },
          { key: "upscaler_mode", place: "settings", from: "quality", to: "balanced" },
          { key: "texture_detail", place: "settings", from: null, to: "1 level down" },
          { key: "frame_generation", place: "settings", from: "off", to: "3x" },
          { key: "directional_shadow_quality", place: "settings", from: "high", to: "medium" },
          { key: "shadow_soft_shadows", place: "settings", from: null, to: "low" },
          { key: "style", place: "menu", from: "classic", to: "new" },
          { key: "profile", place: "controls", from: null, to: "classic" },
        ],
        same: 5,
        skipped: [["settings.pipeline_cache_dir", "machine"], ["settings.frame_rate", "value"]],
        ignored: [],
        kept: ["settings.future_option"],
        fixed: [],
        // ?playing: the game runs while the file is imported.
        later: ["resolution", "directional_shadow_quality", "menu.prompts"],
        table: ["upscaler"],
        yours: ["frame_generator"],
        // ?profile: the file is a whole profile (a ZIP).
        ...(params.has("profile") ? { profile: { has: { settings: true, keys: true, saves: true }, take: { settings: true, keys: true, saves: true }, title: true, checkpoint: null } } : {}),
        playing: params.has("playing"),
        untested_now: params.has("playing") ? ["desired_fps"] : [],
        frames: ["mvfg", "3x"],
      }
    case "forget_f10_import":
    case "linko_settings_export":
      break
    case "linko_nv_status":
      return { state: "ready", lines: [mockNv.mb > 512 ? `linkoarts-vi.exe: profile "Larp (shader heap)", shader heap ${mockNv.mb} MiB` : "linkoarts-vi.exe: in no profile, shader heap not set (the driver's 512 MiB)"], mb: mockNv.mb, note: mockNv.note }
    case "set_linko_nv_heap":
      // ?heapno: the player answers Windows' prompt No.
      if (params.has("heapno")) mockNv.note = "cancelled"
      else Object.assign(mockNv, { mb: a.mb ?? 512, note: "done" })
      break
    case "linko_mfg_status":
    case "set_linko_mfg_unlocker":
      return {}
    case "set_linko_input":
      return null
    case "linko_profile":
      return { profile: null }
    case "set_linko_profile":
      return { profile: a.profile }
    case "keymap":
      return keymapView()
    case "keymap_preview":
      return mockEdits(keymapView(), a.edits)
    case "save_keys":
      mockEdits(mockKeys, a.edits)
      return keymapView()
    case "restore_keys":
      mockKeys.layout = "custom"
      return keymapView()
    case "open_app_control":
      return null
    case "set_linko_version":
      state.wanted = a.tag
      break
    case "set_project_args":
      state.args = a.value
      break
    case "set_project_switches":
      state.switches = a.value
      break
    case "set_project_notes":
      state.notes = a.notes
      break
    case "set_settings":
      if (a.patch.proxy_url != null) state.proxyUrl = a.patch.proxy_url
      break
    case "accept_notice":
      state.notice = true
      break
    case "set_language":
      state.language = a.language
      break
    case "set_system_languages":
      state.systemLanguages = a.languages
      break
    case "uninstall":
      state.installed = false
      break
    case "rollback": {
      const kept = state.previous
      state.previous = state.built
      state.built = kept
      break
    }
    case "later":
      state.update = null
      break
    case "set_update_warning":
      state.skipUpdateWarning = !a.show
      break
    case "set_save_protection":
      state.saveProtection = a.enabled
      break
    case "acknowledge":
      if (!state.acknowledged.includes(a.id)) state.acknowledged = [...state.acknowledged, a.id]
      break
    case "trust_project":
      if (!state.trusted.includes(a.repo)) state.trusted = [...state.trusted, a.repo]
      break
    case "storage_scan": {
      const MB = 1024 * 1024
      const view: StorageView = {
        total_bytes: 3.4 * 1024 * MB,
        other_bytes: 0.1 * 1024 * MB,
        free_bytes: 162 * 1024 * MB,
        projects: [{ slug: "linkoovosh_LinkoArts-build", repo: REPO, label: "LinkoArts build", sources: 14 * MB, builds: 0, previous: state.previous ? 14 * MB : 0, cache: 3.2 * 1024 * MB, saves: 14 * MB }],
      }
      return view
    }
    case "get_amd_files":
      state.amdBusy = true
      setTimeout(() => {
        state.amdBusy = false
        state.amd = true
        changed()
      }, 2500)
      break
    case "get_nvidia_files":
      state.nvidiaBusy = true
      setTimeout(() => {
        state.nvidiaBusy = false
        state.nvidia = true
        changed()
      }, 2500)
      break
    default:
      break
  }
  changed()
  return null
}

export const mockBackend = {
  // No installed Git commits in the browser mock; preserve the neutral fallback.
  projectUpdateNotes: async (repo: string): Promise<UpdateNotes> => {
    if (repo !== REPO || !state.built || !state.update) throw "unavailable"
    if (params.get("notes") === "offline") throw "offline"
    return mockReleaseNotes(state.built, state.update, params.get("notes") === "mirror")
  },
  snapshot: async () => snapshot(),
  act,
  log: async (from: number): Promise<LogView> => ({ from, lines: state.log.slice(from), omitted: 0 }),
  onChange: async (listener: () => void) => {
    listeners.add(listener)
    return () => listeners.delete(listener)
  },
}

const mockCleanup: { sizes: Record<CleanupPart, number>; done: CleanupPart | null } = {
  sizes: { old: 2_400_000_000, images: 122_000_000, dstorage: 890_000_000, shaders: 640_000_000, pipelines: 3_100_000_000, all: 7_150_000_000, logs: 1_200_000 },
  done: null,
}

function cleanupView(): CleanupView {
  return {
    parts: (Object.keys(mockCleanup.sizes) as CleanupPart[]).map((id) => ({ id, size: mockCleanup.sizes[id] })),
    cache_dir: String.raw`C:\Users\you\AppData\Local\VIctory\cache-larp-030`,
    logs_dir: String.raw`C:\Users\you\AppData\Local\LinkoArts\logs`,
    measuring: false,
    clearing: null,
    done: mockCleanup.done,
    error: null,
  }
}

/** LinkoArts build's releases between two tags (`?built=v0.48.11`), as the launcher reads them from GitHub; `mirror`: GitHub not reached, the number only. */
function mockReleaseNotes(built: string, update: string, mirror: boolean): UpdateNotes {
  const ru = (state.language ?? systemLocale(state.systemLanguages)) === "ru"
  const patch = (tag: string) => Number(/^v0\.48\.(\d+)$/.exec(tag)?.[1] ?? NaN)
  const [from, to] = [patch(built), patch(update)]
  const versions = Number.isFinite(from) && Number.isFinite(to) ? Array.from({ length: Math.max(0, to - from) }, (_, i) => `0.48.${to - i}`) : [update.replace(/^v/, "")]
  const text = (v: string) => ru
    ? `**${v}: меньше вылетов \`+0x2279daa\` на картах 6-8 ГБ.** Пока игра подгружает место вокруг, она держит\nменьше памяти; в отчётах игроков таких вылетов стало меньше.\n\nС LinkoArts Launcher 0.8.8.`
    : `**${v}: fewer \`+0x2279daa\` crashes on 6-8 GB cards.** While the game streams in the place around it, it holds\nless memory; players' reports show fewer such crashes.\n\nWith LinkoArts Launcher 0.8.8.`
  const releases = mirror ? [{ version: update.replace(/^v/, ""), text: null }] : versions.map((v) => ({ version: v, text: text(v) }))
  return { base: built, head: update, url: `https://github.com/${REPO}/releases`, total: releases.length, files: 0, partial: mirror, category: "other", commits: [], releases }
}

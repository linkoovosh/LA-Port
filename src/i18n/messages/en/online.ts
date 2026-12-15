// The Online page (src/features/online/online-view.tsx): LinkoArts' own server, the account
// and Mur tokens there, the prices, how to play.
export default {
  title: "Online",
  /** The Mur token's sign (the game's menus use it too). */
  token: "◆",
  intro: "LinkoArts' own server: up to 50 players, accounts, and purchases for Mur tokens, the same tokens as in MurCHAT.",
  server: {
    label: "Our server",
    up: "Running",
    down: "Not available",
    checking: "Checking…",
    players: "{players} of {max} playing",
    chosen: "Your game plays here",
    choose: "To play here, press Play and pick it in «Where to play?».",
    downHint: "The server does not answer now. Try later: your account and tokens are kept.",
    refresh: "Check again",
  },
  /** LinkoArts' RP server, a server of its own. */
  rp: {
    label: "RP server",
    description: "Role-play server: passport, RP rules. Your character there is its own: its saves are apart from the other server's, and its RP pack is downloaded when you pick it.",
  },
  balance: {
    title: "Mur tokens",
    tokens: { one: "{count} Mur token", other: "{count} Mur tokens" },
    money: "$ {money} in the game",
    signIn: "Sign in with MurCHAT and the balance shows here: at Play the launcher signs you in to our server with your MurCHAT account.",
    password: "Signed in with a password: Mur tokens come only with a MurCHAT account.",
    topUp: "Top up",
    topUpHint: "Tokens are bought in MurCHAT: Shop → Top up tokens. One balance for MurCHAT and the game.",
    openedMurchat: "MurCHAT is open: Shop → Top up tokens.",
    openedSite: "MurCHAT is not on this PC: its site is open, get MurCHAT for PC there.",
  },
  account: {
    title: "Account",
    description: "Your character, money and Mur tokens are kept on the server under your account.",
  },
  prices: {
    title: "Prices",
    description: "Paid in Mur tokens in the game's Home menu: it says the price before anything is taken.",
    planned: "Planned prices: the server's own show here once the launcher has reached it.",
    price: "{price} ◆",
    items: {
      character_edit: "A new look (the character editor)",
      spawn_car: "A car, a motorbike or a boat",
      spawn_air: "A helicopter or a plane",
      teleport_place: "A teleport to a place",
      teleport_waypoint: "A teleport to the map marker",
    },
  },
  how: {
    keys: { home: "Home", f2: "F2", f5: "F5" },
    title: "How to play",
    home: "The player's menu: vehicles, teleports, your character, purchases.",
    f2: "The character editor.",
    f5: "Kerosene's menu. On our server part of it is locked.",
    buy: "Purchases are made in the Home menu, for Mur tokens.",
    saves: "Online profile: the same start for everyone. Online and RP play from data folders of their own (saves, storage), so nothing of the character reaches the single-player game; F10's settings are one for all. Before every online start the launcher copies the saves: Saves tab, Restore saves from a copy.",
  },
  mod: {
    title: "Online mod",
    note: "Our server lets in only the new online mod. The launcher brings it up to date at every Play.",
    old: "Your online mod is old ({tag}): our server does not let it in. Press Play: the launcher updates it first.",
    none: "The online mod is not installed yet: turn online on on the Mods page, and Play gets it.",
    version: "Installed: {tag}",
    toMods: "Mods page",
  },
} as const

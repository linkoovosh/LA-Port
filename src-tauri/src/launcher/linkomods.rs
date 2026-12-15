//! Linkomods: the mods switched on for a start, for the build's F10 tab of that name.
//!
//! At every Play the launcher writes `<package>\mods\linkomods.ini`: each mod that is on and
//! installed, in the Mods page's order, with its keys and the settings F10 may change in the
//! mod's own file (the build's `settings/menu/linkomods.rs` reads it). With only the
//! multiplayer on, the tab shows only the multiplayer. A build before 0.39 ignores the file.

use std::path::Path;

/// One setting of a mod's own ini file that F10 may change.
pub(crate) struct Row {
    /// The file, under the package's `mods` folder.
    pub file: &'static str,
    pub key: &'static str,
    pub label: [&'static str; 2],
    pub about: [&'static str; 2],
    /// Taken while playing (true) or at the next start.
    pub now: bool,
    pub default: &'static str,
    /// value, Russian, English.
    pub choices: &'static [(&'static str, &'static str, &'static str)],
}

const ON_OFF: &[(&str, &str, &str)] = &[("1", "вкл", "on"), ("0", "выкл", "off")];

/// Kerosene Multi's settings (`Multi/settings.ini`). It rereads the file once a second: a
/// change of `enabled` or of the rate drops the session and dials again with it; the fiber
/// takes the rest when the game starts.
const MULTI: &[Row] = &[
    Row {
        file: "Multi/settings.ini",
        key: "enabled",
        label: ["Онлайн", "Online"],
        about: [
            "Выкл: ничего не отправляется и других игроков не видно. Лобби - в F10 → Linkomods → «Пати».",
            "Off: nothing is sent and no other player is drawn. The lobby is in F10 → Linkomods → Party.",
        ],
        now: true,
        default: "0",
        choices: &[("0", "выкл", "off"), ("1", "вкл", "on")],
    },
    Row {
        file: "Multi/settings.ini",
        key: "hud",
        label: ["Строка статуса", "Status line"],
        about: [
            "Полоска MULTI вверху экрана: код лобби, игроки, сервер. Выкл - скрыта и останется скрытой при следующих запусках. F3 - скрыть или показать на ходу.",
            "The MULTI bar at the top: the lobby code, the players, the node. Off: hidden, and it stays hidden at the next starts. F3 hides or shows it while playing.",
        ],
        now: true,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "names",
        label: ["Ники над игроками", "Names above players"],
        about: [
            "Имя каждого игрока лобби над его головой; дальше 150 м не видно. Выкл - без имён.",
            "Each lobby player's name above their head, up to 150 m away. Off: no names.",
        ],
        now: true,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "sync_hz",
        label: ["Частота позиций", "Position rate"],
        about: [
            "Сколько раз в секунду уходит ваша позиция. 20-30 плавнее в погоне на машине, 10 - как настроено у автора.",
            "Position packets a second. 20-30 are smoother in a car chase; 10 is what the author tuned the rest for.",
        ],
        now: true,
        default: "10",
        choices: &[("10", "10", "10"), ("20", "20", "20"), ("30", "30", "30")],
    },
    Row {
        file: "Multi/settings.ini",
        key: "entities",
        label: ["Улица хоста", "Host's street"],
        about: [
            "Люди и машины вокруг хоста видны у всех. Выкл: только игроки, время, погода и розыск.",
            "The people and cars around the host are seen by everyone. Off: only the players, the clock, the weather and the wanted level.",
        ],
        now: false,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "ent_radius",
        label: ["Радиус улицы", "Street radius"],
        about: [
            "Насколько далеко вокруг хоста передаются люди и машины, в метрах (до 24 ближайших).",
            "How far around the host people and cars are sent, in metres (the 24 nearest).",
        ],
        now: false,
        default: "80",
        choices: &[("80", "80 м", "80 m"), ("150", "150 м", "150 m"), ("300", "300 м", "300 m")],
    },
    Row {
        file: "Multi/settings.ini",
        key: "local_population",
        label: ["Свой город у гостя", "Guest's own city"],
        about: [
            "Выкл: у гостя пусто, пока идёт улица хоста (без двойников). Вкл: свои люди и машины тоже, но улица хоста может двоиться.",
            "Off: a guest's own city is empty while the host's street comes in (no doubles). On: its own people and cars too, the host's may show twice.",
        ],
        now: false,
        default: "0",
        choices: &[("0", "выкл", "off"), ("1", "вкл", "on")],
    },
    Row {
        file: "Multi/settings.ini",
        key: "peds_walk",
        label: ["Люди ходят сами", "People walk"],
        about: [
            "Чужие люди идут ногами туда, куда говорят пакеты. Выкл: их переставляют, они скользят.",
            "Copied people walk where the packets say. Off: they are moved and slide.",
        ],
        now: false,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "drivers",
        label: ["Водители в машинах", "Drivers in cars"],
        about: [
            "В каждой чужой машине сидит водитель и ведёт её. Выкл: машину переставляют, внутри пусто.",
            "Every copied car has a driver who drives it. Off: the car is moved, nobody inside.",
        ],
        now: false,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "nitro",
        label: ["Нитро", "Nitro"],
        about: [
            "Держите клавишу нитро за рулём, на земле, быстрее 20 км/ч. На РП-сервере - только на своей машине с тюнингом из автомастерской.",
            "Hold the nitro key at the wheel, on the ground, above 20 km/h. On the RP server only on a car of your own with a workshop's tuning.",
        ],
        now: true,
        default: "1",
        choices: ON_OFF,
    },
    Row {
        file: "Multi/settings.ini",
        key: "nitro_key",
        label: ["Клавиша нитро", "Nitro key"],
        about: [
            "Какую клавишу держать для нитро. Не E: E - сесть в машину и «Зажмите E» на РП. Своя клавиша - на странице «Раскладка» лаунчера.",
            "The key to hold for the nitro. Not E: E gets in a car and is an RP place's key. Any other key: the launcher's Keys page.",
        ],
        now: true,
        default: "lshift",
        choices: &[
            ("lshift", "Левый Shift", "Left Shift"),
            ("rshift", "Правый Shift", "Right Shift"),
            ("lctrl", "Левый Ctrl", "Left Ctrl"),
            ("alt", "Alt", "Alt"),
            ("x", "X", "X"),
            ("c", "C", "C"),
            ("v", "V", "V"),
            ("b", "B", "B"),
            ("n", "N", "N"),
            ("capslock", "Caps Lock", "Caps Lock"),
        ],
    },
];

/// A mod's keys, as its card says them (Russian, English), and the settings F10 may change.
fn about(id: &str) -> ([&'static str; 2], &'static [Row]) {
    match id {
        "kerosene-multi" => (
            [
                "Лобби, открытые лобби, вход по коду - F10 → Linkomods → «Пати». F3 - строка статуса (F8 в версии автора). Держать Alt - список игроков.",
                "Lobbies, public lobbies, joining by code: F10 → Linkomods → Party. F3: the status line (F8 in the author's version). Hold Alt: the players.",
            ],
            MULTI,
        ),
        "kerosene" => (
            [
                "F5 - меню (геймпад: RB + влево), Page Up - призрак, F11 - noclip, F12 - от первого лица, End - режим записи.",
                "F5: the menu (pad: RB + left), Page Up ghost, F11 noclip, F12 first person, End clean mode.",
            ],
            &[],
        ),
        "vise" => (["F4 или Insert - меню VISE.", "F4 or Insert: the VISE menu."], &[]),
        "modmee" => (["F5 - редактор.", "F5: the editor."], &[]),
        "protagonist-swap" => (["F5 - его меню.", "F5: its menu."], &[]),
        "vicemon" => (["Настройки - в ViceMon.ini рядом с ним.", "Its settings are in ViceMon.ini beside it."], &[]),
        "menyoo" => (["F3 - меню (геймпад: RB + вниз).", "F3: the menu (pad: RB + down)."], &[]),
        "meritline" => (["Клавиш нет, работает само.", "No keys: it works by itself."], &[]),
        _ => (["", ""], &[]),
    }
}

/// The manifest's text for the mods `on` (id, name), in that order; files under `mods`.
pub(crate) fn manifest(on: &[(&str, &str)], mods: &Path) -> String {
    let mut out = String::from(
        "# LinkoArts Launcher: the mods on for this start, for F10's Linkomods tab. Written at every Play.\r\n",
    );
    for (id, name) in on {
        let (keys, rows) = about(id);
        out.push_str(&format!(
            "[mod]\r\nid = {id}\r\nname = {name}\r\nkeys.ru = {}\r\nkeys.en = {}\r\n",
            keys[0], keys[1]
        ));
        for row in rows {
            let file = row
                .file
                .split('/')
                .fold(mods.to_path_buf(), |path, part| path.join(part));
            let choices: Vec<String> = row
                .choices
                .iter()
                .map(|(value, ru, en)| format!("{value}:{ru}:{en}"))
                .collect();
            out.push_str(&format!(
                "[setting]\r\nfile = {}\r\nkey = {}\r\nlabel.ru = {}\r\nlabel.en = {}\r\nabout.ru = {}\r\nabout.en = {}\r\nwhen = {}\r\ndefault = {}\r\nchoices = {}\r\n",
                file.display(),
                row.key,
                row.label[0],
                row.label[1],
                row.about[0],
                row.about[1],
                if row.now { "now" } else { "restart" },
                row.default,
                choices.join("|"),
            ));
        }
    }
    out
}

/// Writes the manifest into the package's `mods` folder; a note for the log when it fails.
pub(crate) fn write(on: &[(&str, &str)]) -> Option<String> {
    let mods = super::linko::package_dir().join("mods");
    if let Err(error) = std::fs::create_dir_all(&mods) {
        return Some(format!("Linkomods: {error}"));
    }
    std::fs::write(mods.join("linkomods.ini"), manifest(on, &mods))
        .err()
        .map(|error| format!("Linkomods: could not write linkomods.ini: {error}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_manifest_has_the_mods_in_order_and_only_their_settings() {
        let text = manifest(
            &[
                ("kerosene", "Kerosene"),
                ("kerosene-multi", "Kerosene Multi"),
            ],
            Path::new("C:\\g\\mods"),
        );
        let kerosene = text.find("name = Kerosene\r\n").unwrap();
        let multi = text.find("name = Kerosene Multi\r\n").unwrap();
        assert!(kerosene < multi);
        // Settings only after the multiplayer's section.
        assert!(text[..multi].find("[setting]").is_none());
        assert_eq!(text.matches("[setting]").count(), MULTI.len());
        assert!(text.contains("key = enabled\r\n"));
        assert!(text.contains("choices = 0:выкл:off|1:вкл:on\r\n"));
        assert!(text.contains("when = now\r\n"));
        // Values carry no separators the build splits on.
        for row in MULTI {
            for (value, ru, en) in row.choices {
                for part in [value, ru, en] {
                    assert!(!part.contains(['|', ':', '\r', '\n']), "{part}");
                }
            }
        }
        // With no mod on, the tab says so.
        assert!(!manifest(&[], Path::new("m")).contains("[mod]"));
    }
}

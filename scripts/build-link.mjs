#!/usr/bin/env node
// The launcher's link to the build, checked by the build itself, on a copy of the build.
//
//   node scripts/build-link.mjs --larp <build's repository> --tag <tag> [--copy <folder>]
//                               [--target <cargo target folder>] [--dump-only]
//
// 1. A detached copy of the build at the tag (a git worktree in --copy; the repository's own
//    checkout and branches are not touched), with scripts/build-link/*.rs put in as tests.
// 2. The build dumps what it reads from F10's files (settings.ini's options and their values, the
//    start options of menu_style.ini, the controls of controls.ini, the key names) into
//    src-tauri/linkoarts/f10-build-<build>.json, the launcher's contract.
// 3. The launcher's test `every_setting_of_an_import_reaches_the_build` imports a file that sets
//    every one of them and writes F10's three files and what each key is meant to be.
// 4. The build reads those files with its own code (`settings::load`'s reading, `menu_values`,
//    `mouse::load_profile`, `configured_keys`) and fails on any key that does not come out as meant.
//
// Run it for every new build: the contract changes with the build (a new option, a new value),
// and the launcher's tests compare their own tables with it.
import { execFileSync } from "node:child_process"
import { copyFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs"
import { dirname, join, resolve } from "node:path"
import { fileURLToPath } from "node:url"

const root = resolve(dirname(fileURLToPath(import.meta.url)), "..")
const args = process.argv.slice(2)
const arg = (name, fallback) => {
  const at = args.indexOf(name)
  return at >= 0 ? args[at + 1] : fallback
}
const larp = arg("--larp")
const tag = arg("--tag")
if (!larp || !tag) {
  console.error("usage: node scripts/build-link.mjs --larp <build's repository> --tag <tag> [--copy <folder>] [--target <folder>] [--dump-only]")
  process.exit(2)
}
const copy = resolve(arg("--copy", join(root, "..", `build-link-${tag}`)))
const target = arg("--target", process.env.CARGO_TARGET_DIR)
const out = join(copy, "target-link")
const run = (cmd, argv, opts = {}) => {
  console.log(`> ${cmd} ${argv.join(" ")}`)
  execFileSync(cmd, argv, { stdio: "inherit", ...opts, env: { ...process.env, ...(opts.env ?? {}) } })
}

// 1. The copy.
if (!existsSync(copy)) run("git", ["-C", larp, "worktree", "add", "--detach", copy, tag])
else {
  // A tag moved to a new commit: the copy goes there (the tests put in before are put in again).
  const at = (rev) => execFileSync("git", ["-C", copy, "rev-parse", rev], { encoding: "utf8" }).trim()
  if (at("HEAD") !== at(`${tag}^{commit}`)) run("git", ["-C", copy, "checkout", "-f", "--detach", tag])
}
const hle = join(copy, "crates", "larp-hle", "src")
const put = (from, to, file, after) => {
  copyFileSync(join(root, "scripts", "build-link", from), join(hle, to))
  const path = join(hle, file)
  const text = readFileSync(path, "utf8")
  if (!text.includes("mod launcher_link;")) {
    if (!text.includes(after)) throw new Error(`${file}: no \`${after}\` to put the test after`)
    writeFileSync(path, text.replace(after, `${after}\n#[cfg(test)]\nmod launcher_link;`))
  }
}
put("settings_link.rs", join("settings", "launcher_link.rs"), "settings.rs", "mod welcome;")
put("controls_link.rs", join("modules", "gameinput", "mouse", "launcher_link.rs"), join("modules", "gameinput", "mouse.rs"), "mod pad_cursor;")
const cargoEnv = target ? { CARGO_TARGET_DIR: resolve(target) } : {}
const buildTest = (name, env) =>
  run("cargo", ["test", "-p", "larp-hle", "--lib", `launcher_link::${name}`, "--", "--ignored", "--nocapture"], {
    cwd: copy,
    env: { ...cargoEnv, ...env },
  })

// 2. The contract.
buildTest("launcher_link_dump", { LAUNCHER_LINK_OUT: out })
const manifest = JSON.parse(readFileSync(join(copy, "linkoarts", "linkoarts.json"), "utf8"))
const contract = {
  build: manifest.build,
  ...JSON.parse(readFileSync(join(out, "settings.json"), "utf8")),
  ...JSON.parse(readFileSync(join(out, "controls.json"), "utf8")),
}
const file = join(root, "src-tauri", "linkoarts", `f10-build-${manifest.build}.json`)
writeFileSync(file, JSON.stringify(contract, null, 1) + "\n")
console.log(`contract of build ${manifest.build}: ${file}`)
if (args.includes("--dump-only")) process.exit(0)

// 3. The launcher's files.
const files = join(out, "files")
mkdirSync(files, { recursive: true })
run("cargo", ["test", "--locked", "every_setting_of_an_import_reaches_the_build"], {
  cwd: join(root, "src-tauri"),
  env: { LAUNCHER_LINK_DIR: files },
})

// 4. The build reads them.
buildTest("launcher_link_check", { LAUNCHER_LINK_DIR: files })
console.log("Every key of the import reaches the build as meant.")

use std::fs;
use std::path::Path;

use anyhow::{Context, Result};
use larp_game::manifest::find_title_manifest;
use larp_hle::runtime::Title;

use crate::{Console, Unimplemented};

#[path = "gi_ultra.rs"]
mod gi_ultra;
mod legacy;

fn preserve_zero_title_data(data_root: &Path, title_id: u32) {
    if let Err(error) = legacy::preserve(data_root, title_id) {
        tracing::warn!("could not recover data from 00000000 to {title_id:08X}: {error:#}");
    }
}

/// Offline preparation has no loaded image. Only ask it to identify the
/// executable when the manifest cannot tell us which settings to read.
pub(crate) fn load_title(
    dir: &Path,
    identify: impl FnOnce() -> Option<&'static larp_game::KnownBuild>,
) -> Title {
    let manifest = find_title_manifest(dir)
        .and_then(|path| match fs::read_to_string(&path) {
            Ok(text) => {
                if path.extension().is_some_and(|ext| ext.eq_ignore_ascii_case("txt")) {
                    let name = path.file_name().unwrap_or_default().to_string_lossy();
                    println!("manifest        {name} (fallback)");
                }
                Some(text)
            }
            Err(error) => {
                tracing::warn!(?path, %error, "could not read title manifest");
                None
            }
        })
        .unwrap_or_default();
    let mut title = Title::from_manifest(&manifest);
    if title.id == 0
        && let Some(build) = identify().filter(|build| build.title_id != 0)
    {
        title.id = build.title_id;
        tracing::warn!(
            "manifest missing or has no TitleId; using known build title {:08X}",
            title.id
        );
    }
    title
}

#[cfg(feature = "pgo-flush")]
fn start_pgo_flusher() {
    unsafe extern "C" {
        fn __llvm_profile_write_file() -> i32;
    }
    let _ = std::thread::Builder::new().name("pgo-flush".into()).spawn(|| {
        loop {
            std::thread::sleep(std::time::Duration::from_secs(30));
            // SAFETY: libclang_rt.profile is linked when built with -Cprofile-generate.
            let rc = unsafe { __llvm_profile_write_file() };
            tracing::info!(rc, "pgo: flushed llvm profile data");
        }
    });
}

pub fn run(
    exe: &Path,
    unimplemented: Unimplemented,
    strict: bool,
    execute: bool,
    console: Option<Console>,
    stream_budget: Option<u64>,
    card_budget: Option<u64>,
    title_args: &[String],
) -> Result<()> {
    #[cfg(feature = "pgo-flush")]
    start_pgo_flusher();
    use std::sync::Arc;
    use larp_hle::{HleResolver, HostPolicy};
    use larp_loader::{BindReport, UnimplementedPolicy, WithTitleDlls};

    // A title that relaunched itself: the old process must be gone first.
    larp_hle::modules::lifecycle::wait_for_previous();
    // LinkoArts: a processor without the console's instructions is refused at once.
    crate::cpu_check::check()?;
    let cfg = larp_core::Config::load()?;
    let original = std::fs::read(exe).with_context(|| format!("reading {}", exe.display()))?;
    let mut prepared = larp_loader::prepare(&original)?;
    let hash = prepared.original_hash.to_hex();
    let known = larp_game::identify(&hash);
    match known {
        Some(build) => println!("build          {} ({hash})", build.label),
        None => println!("build          unknown ({hash})"),
    }

    // Patch only the loader's private copy. The original hash selects the
    // supported image, and both ends of the table must be file-backed.
    if hash.as_str() == gi_ultra::BUILD {
        let start = prepared.info.rva_to_file_offset(gi_ultra::TABLE);
        let end = prepared.info.rva_to_file_offset(gi_ultra::TABLE + gi_ultra::SIZE as u32 - 1);
        let table = start.zip(end).and_then(|(lo, hi)| prepared.bytes.get_mut(lo as usize..=hi as usize));
        if table.is_some_and(gi_ultra::repair) {
            tracing::info!("reflections: restored finite Ultra GI ranges in the prepared image");
        } else {
            tracing::warn!("reflections: unrecognized GI table, leaving ranges unchanged");
        }
    }
    let images = cfg.cache_subdir("images")?;
    let shaders = cfg.cache_subdir("shaders")?;
    larp_hle::modules::d3d12x::use_shader_cache(shaders.clone());
    crate::translate::install_startup_journal(shaders, crate::BUILD_ID);
    // Our replacement shaders, before the title starts.
    larp_hle::modules::d3d12x::shader_replace::open().map_err(anyhow::Error::msg)?;
    // DirectStorage's decoded results, beside the translations.
    larp_hle::modules::dstorage::use_cache(cfg.cache_subdir("dstorage")?);
    let image = larp_loader::load(&prepared, &images)?;
    // The title's watchdog is fed while a draw or dispatch waits for its
    // pipeline (`larp_gpu::pipeline`, "wait for every pipeline").
    if let Some(heartbeat) = larp_loader::watchdog_heartbeat(image.base(), &prepared.original_hash) {
        larp_hle::modules::d3d12x::feed_watchdog_at(heartbeat);
    }
    // LinkoArts: `LARP_TITLE_WATCHDOG=0` tells it to quit ([`quiet_title_watchdog`]); held to
    // the end of the run, before the image goes.
    let _title_watchdog = quiet_title_watchdog(image.base(), &prepared.original_hash);
    // The program is mapped from the copy `load` wrote: the file's bytes
    // and their patched copy are not read again, and were held for the
    // whole run (two blocks of 114.7 MB each for the title, in
    // physical memory: one run's memory map).
    drop(prepared);
    drop(original);
    larp_hle::runtime::set_main_image(image.base());
    larp_hle::runtime::set_image_path(image.base(), exe);
    larp_hle::modules::kernel::set_title_args(exe, title_args);
    println!(
        "mapped at      {:#x} (preferred {:#x})",
        image.base(),
        image.info().image_base
    );
    let resolver = HleResolver::new(if strict {
        HostPolicy::none()
    } else {
        HostPolicy::default()
    });
    let wanted = |dll: &str| title_dll(&resolver.host, dll);
    let title_dir = exe.parent().unwrap_or(Path::new("."));
    let title = load_title(title_dir, || known);
    if title.id != 0 {
        preserve_zero_title_data(&cfg.data_dir, title.id);
    }
    let storage = cfg.data_subdir(&format!("{:08X}/storage", title.id))?;
    println!(
        "title          {:08X}, storage {} ({} MB)",
        title.id,
        storage.display(),
        title.storage_bytes >> 20
    );
    // The console's fixed drives: the package as `G:`, temporary files `T:`.
    larp_hle::modules::files::mount_at('G', title_dir);
    let temp = cfg.data_subdir(&format!("{:08X}/temp", title.id))?;
    larp_hle::modules::files::mount_at('T', &temp);
    larp_hle::runtime::set_title(larp_hle::runtime::Title { storage, ..title });
    // The command line's console, else the one chosen in the settings menu
    // (kept beside the settings file), else Series X.
    let chosen = larp_hle::settings::chosen_console(&larp_hle::runtime::title().settings_file());
    larp_hle::settings::console_from_command_line(console.is_some());
    let console = console.unwrap_or(if chosen == Some(true) { Console::SeriesS } else { Console::SeriesX });
    // LinkoArts: a Series X start that crashed before the world makes the starts after it Series S,
    // until Series X is chosen again in F10 (`console_fallback`).
    let mark = larp_hle::runtime::title().settings_file().with_file_name(larp_hle::settings::CONSOLE_MARK);
    let console = match console_fallback(
        matches!(console, Console::SeriesX),
        std::fs::read_to_string(&mark).ok().as_deref(),
        larp_gpu::lastrun::crashed_before_world_in(&cfg.cache_dir),
    ) {
        ConsoleStart::AsChosen => console,
        ConsoleStart::Mark => {
            let _ = std::fs::write(&mark, "series-x started\n");
            larp_gpu::lastrun::remove_in_world(mark.clone());
            console
        }
        ConsoleStart::SeriesS { first } => {
            if first {
                let _ = std::fs::write(&mark, "series-s: the last Series X start crashed before the world\n");
            }
            println!(
                "console        Series S in place of Series X: a Series X start crashed before the world \
                 (choose Series X in F10 again to try it; {})",
                mark.display()
            );
            Console::SeriesS
        }
    };
    larp_hle::console::set(match console {
        Console::SeriesX => larp_hle::console::Console::SeriesX,
        Console::SeriesS => larp_hle::console::Console::SeriesS,
    });
    println!("console        {}", larp_hle::console::current().name());
    larp_hle::cardmem::ask(card_budget.map(|mb| mb << 20));
    let dlls = larp_loader::load_title_dlls(image.info(), title_dir, &images, &wanted)?;
    for (name, dll) in &dlls {
        println!("title dll      {name} at {:#x}", dll.base());
        larp_hle::runtime::set_image_path(dll.base(), &title_dir.join(name));
    }

    let policy = match unimplemented {
        Unimplemented::Trap => UnimplementedPolicy::Trap,
        Unimplemented::Zero => UnimplementedPolicy::ReturnZero,
    };
    let with_dlls = WithTitleDlls {
        inner: &resolver,
        dlls: &dlls,
    };
    let show = |name: &str, report: BindReport| {
        println!(
            "bound          {name}: {} hle, {} host, {} title, {} missing",
            report.hle,
            report.host,
            report.title,
            report.missing.len()
        );
        for m in &report.missing {
            println!("  missing      {}!{}", m.dll, m.symbol);
        }
    };
    for (name, dll) in &dlls {
        show(name, dll.bind_imports(&with_dlls, policy)?);
    }
    let exe_name = exe.file_name().unwrap_or_default().to_string_lossy();
    show(&exe_name, image.bind_imports(&with_dlls, policy)?);
    if !execute {
        println!("not executing (pass --execute to start the title)");
        return Ok(());
    }
    larp_gpu::dlss::nr::begin_run(temp.with_file_name("nr-session.lock"), crate::BUILD_ID);
    // Host device creation (including upscaler setup) can map driver caches
    // before the title has a chance to reserve its 32-bit graphics heap.
    larp_hle::modules::xmem::reserve_low4g_cushion();
    // Issue #121 / #96: prevent Windows display sleep and screensavers while playing
    // (especially on gamepad / cutscenes where no mouse/keyboard events arrive).
    struct SleepInhibitGuard;
    impl Drop for SleepInhibitGuard {
        fn drop(&mut self) {
            unsafe extern "system" {
                fn SetThreadExecutionState(es_flags: u32) -> u32;
            }
            const ES_CONTINUOUS: u32 = 0x8000_0000;
            // SAFETY: resets this thread's execution-state request on exit.
            unsafe {
                SetThreadExecutionState(ES_CONTINUOUS);
            }
        }
    }
    let _sleep_guard = {
        unsafe extern "system" {
            fn SetThreadExecutionState(es_flags: u32) -> u32;
        }
        const ES_CONTINUOUS: u32 = 0x8000_0000;
        const ES_SYSTEM_REQUIRED: u32 = 0x0000_0001;
        const ES_DISPLAY_REQUIRED: u32 = 0x0000_0002;
        // SAFETY: Win32 kernel32 call with valid documented flags.
        unsafe {
            SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
        }
        SleepInhibitGuard
    };
    // On-screen button prompts (PC keyboard key caps, PlayStation, or stock Xbox), as
    // LinkoArts chooses them (`LARP_PROMPTS`; the settings menu's `prompts` row sets it at
    // the start, `menu_choices`):
    //   LARP_PROMPTS=auto (and unset, empty, unknown):
    //     with LARP_CONTROLS=auto (the default), the style follows the device used last,
    //       in each screen loaded after the change (key caps after the keyboard or mouse,
    //       PlayStation symbols after a DualSense/DS4, stock Xbox prompts after another
    //       pad). Until anything is used, as below.
    //     otherwise, chosen once at start:
    //       LARP_CONTROLS=mnk                      -> keyboard key caps
    //       a DualSense/DS4 pad is connected       -> PlayStation prompts
    //       LARP_CONTROLS=pad, or an XInput pad    -> stock Xbox prompts
    //       no controller at all                   -> keyboard key caps
    //   LARP_PROMPTS=playstation|ps|dualsense: force PlayStation prompts
    //   LARP_PROMPTS=keys|keycaps|keyboard|kb: force PC keyboard key-cap prompts
    //   LARP_PROMPTS=xbox|pad: keep stock Xbox prompts
    //   LARP_PROMPTS=live|follow: follow the device used last, whatever the controls are
    {
        use larp_game::prompts::Style;
        use larp_hle::modules::gameinput::mouse;
        let asked = prompts_asked(std::env::var_os("LARP_PROMPTS").as_deref());
        let at_start = match asked {
            PromptsAsked::Auto | PromptsAsked::Live => auto_prompt_style(),
            PromptsAsked::Xbox => None,
            PromptsAsked::Forced(style) => Some(style),
        };
        let live = asked == PromptsAsked::Live
            || (asked == PromptsAsked::Auto && mouse::controls_mode() == mouse::ControlsMode::Auto);
        let plan: Option<(Vec<Style>, larp_game::prompts::hook::Pick, &str)> = if live {
            Some((
                vec![Style::KeyCaps, Style::PlayStation],
                Box::new(move || follow_last_input(larp_hle::modules::gameinput::last_input(), at_start)),
                "Following the last device used",
            ))
        } else {
            at_start.map(|style| {
                let label = match style {
                    Style::PlayStation => "PlayStation symbols",
                    Style::KeyCaps => "Keyboard key caps",
                };
                let pick: larp_game::prompts::hook::Pick = Box::new(move || Some(style));
                (vec![style], pick, label)
            })
        };
        if let Some((styles, pick, label)) = plan {
            if styles.contains(&Style::KeyCaps) && mouse::mnk_enabled() {
                larp_game::prompts::use_bound_keys(mouse::bound_keys());
            }
            if let Some(b) = larp_game::identify(&hash) {
                // SAFETY: image is mapped and no title threads run yet.
                match unsafe { larp_game::prompts::hook::install(&image, b.key_prompts, styles, pick) } {
                    Ok(()) => println!("prompts        {label}: hook placed"),
                    Err(refused) => println!("prompts        {label}: {refused}"),
                }
            }
        }
    }
    // DualSense adaptive triggers, R2 notch, PS5 rumble curve, light bar and
    // USB haptics (ported from larpcity/larp #1525/#1380/#1672): hooks into
    // the title before it runs, and their release when `run` returns.
    larp_hle::modules::gameinput::install_dualsense_triggers();
    if larp_game::identify(&hash).is_some_and(|build| build.blake3 == larp_game::KNOWN_BUILDS[0].blake3) {
        // The one script-event hook, before any module registers a receiver:
        // the pause menu's entry shares it.
        // SAFETY: the recognized title image is mapped and has not started yet.
        let events = unsafe { larp_hle::scriptevents::install(&image) };
        if let Err(why) = install_pause_after_dispatcher(events, || {
            // SAFETY: the recognized title image is mapped and has not started yet.
            unsafe { larp_hle::settings::pause::install(&image) }
        }) {
            tracing::warn!(why, "pause menu: installation skipped");
        }
    }
    struct PadReleaseGuard;
    impl Drop for PadReleaseGuard {
        fn drop(&mut self) {
            larp_hle::modules::gameinput::shutdown();
        }
    }
    let _pad_release = PadReleaseGuard;
    // Which processors title threads run on, before anything starts one.
    larp_hle::modules::placement::start();
    // The settings file before the hooks that read it.
    let settings = larp_hle::runtime::title().settings_file();
    let evidence = crate::evidence::begin(&settings, false)?;
    larp_hle::settings::load(settings);
    // A new install: the recommended settings for this PC are offered once
    // (asked, never applied unasked).
    if execute {
        larp_hle::settings::recommend::offer();
    }
    larp_loader::report_crashes();
    if std::env::var_os("LARP_PARACHUTE_GUARD").is_some_and(|value| value == "1") {
        if larp_loader::enable_parachute_guard(&hash, image.base()) {
            tracing::info!("parachute mission guard enabled");
        } else {
            tracing::warn!("parachute mission guard unavailable for this title image");
        }
    }
    larp_loader::log_crashes_to(temp.with_file_name("crashes.log"));
    // LinkoArts: a crash is said in `linkoarts-last-run.txt`, for the next run (deferred lists).
    larp_loader::on_unhandled(larp_gpu::lastrun::crashed);
    larp_hle::modules::kernel::report_host_aborts();
    larp_hle::modules::kernel::save_pipelines_on_console_close();
    larp_hle::runtime::use_console_timers();
    // Every thread's stack when the title stops for good (the stall observer).
    larp_hle::modules::d3d12x::stacks_at_stall(larp_loader::dump_stacks);
    #[cfg(feature = "diagnostics")]
    diagnostics();
    // Before any hook: it aims the title's instructions at moved arrays, and a detour's copy of some would not follow.
    crate::subrender::recording_threads(&hash, image.base());
    bvh_builder(&image, &hash)?;
    crate::hooks::constant_uploads(&hash, image.base());
    crate::hooks::fence_wait(&hash, image.base());
    crate::hooks::spatial_audio_init(&hash, image.base());
    // LinkoArts 0.49.9: words of our own for the online mod's map marks.
    crate::text_labels::install(&hash, image.base());
    // SAFETY: the image matches the original hash and the title has not started.
    unsafe { crate::hooks::audio_mix_unlock(&hash, image.base()) };
    crate::hooks::capacities(&hash, image.base());
    // SAFETY: this is the mapped image for this hash, before the title runs.
    unsafe { crate::hooks::range_allocator(&hash, image.base()) };
    crate::pieces::install(&hash, image.base()).map_err(anyhow::Error::msg)?;
    crate::hooks::stream_pager(&hash, image.base(), stream_budget.map(|mb| mb << 20)).map_err(anyhow::Error::msg)?;
    crate::mips::install(&hash, image.base()).map_err(anyhow::Error::msg)?;
    crate::hooks::streamed_final(&hash, image.base());
    // Which screen is up, for the pads' stick response (build 1.0.2.1 only; nothing is patched).
    larp_hle::padscreens::install_for(&hash, image.base());
    if larp_game::identify(&hash).is_some_and(|build| build.blake3 == larp_game::KNOWN_BUILDS[0].blake3) {
        // The mouse on the world map and the direct 1:1 mouse camera (`LARP_MOUSE_CAMERA`),
        // before the title runs. Both are for build 1.0.2.1 alone and check the bytes at
        // each of their addresses before placing a hook.
        // SAFETY: the mapped image of that build; no title thread runs yet.
        unsafe { larp_hle::mapmouse::install(image.base()) };
        // SAFETY: as above.
        unsafe { larp_hle::mousehook::install(image.base()) };
    }
    // Keyboard driving and the vehicle camera auto-center switch.
    larp_hle::vehicle::install_for(&hash, image.base());
    crate::hooks::render_phases(&hash, image.base());
    crate::hooks::render_phases_create(&hash, image.base());
    crate::hooks::reflex(&hash, image.base());
    crate::hooks::global_tables(&hash, image.base());
    crate::hooks::descriptor_tables(&hash, image.base());
    crate::hooks::wcheap_final(&hash, image.base());
    let rr_at_start = dlss(&hash, &image)?;
    // The upscaler is optional. The GPU is required for CPU-addressed
    // textures, including the first water readback. Stop before spawn_main
    // with the original initialization error instead of aborting there.
    larp_gpu::require_gameplay_device().map_err(anyhow::Error::msg)?;
    if let Some(launch) = evidence {
        launch.device_ready()?;
    }
    crate::translate::activate_startup_journal(temp.with_file_name("crashes.log"))?;
    apply_denoiser_patches(&hash, image.base(), rr_at_start);
    crate::hooks::view_pool_free(&hash, image.base());
    crate::hooks::stream_band_choice(&hash, image.base());
    crate::hooks::settings(&hash, image.base());
    crate::hooks::first_person(&hash, image.base());
    crate::hooks::turn_limit(&hash, image.base());
    // SAFETY: this image is mapped for the original hash, before any title thread starts.
    unsafe { crate::batch_contexts::install(&hash, image.base()) };
    crate::hooks::population(&hash, image.base());
    crate::hooks::aim_vignette(&hash, image.base());
    crate::hooks::letterbox(&hash, image.base(), image.info().size_of_image as usize);
    crate::hooks::rain_height_range(&hash, image.base());
    crate::hooks::install_instance_list_guard(&hash, image.base(), image.info().size_of_image as usize);
    crate::record_room::install(&hash, image.base());
    crate::weather::install(&hash, image.base());
    crate::rain::install(&hash, image.base(), image.info().size_of_image as usize, crate::weather::installed());
    crate::copyback::install(&hash, image.base()).map_err(anyhow::Error::msg)?;
    crate::hooks::mip_counts(&hash, image.base());
    #[cfg(feature = "diagnostics")]
    crate::hooks::speech(&hash, image.base());
    crate::hooks::video_planes(&hash, image.base());
    crate::heap_events::heap_events(&hash, image.base());
    let late = LateDlls {
        host: resolver.host.clone(),
        title_dir: title_dir.to_owned(),
        cache_dir: images,
        policy,
        mapped: std::sync::Mutex::new(dlls.clone()),
        lock: LoaderLock::default(),
    };
    larp_hle::runtime::set_title_dll_loader(Box::new(move |file| {
        late.load(file, show).map_err(|e| format!("{e:#}"))
    }));
    // SAFETY: imports are bound; from here on we run title code.
    let main = unsafe { Arc::new(image).spawn_main(dlls, larp_hle::modules::placement::title_main_thread)? };
    larp_hle::playtime::track(&main, larp_hle::runtime::title().settings_file().with_file_name("playtime.txt"));
    let code = main
        .join()
        .map_err(|_| anyhow::anyhow!("title main thread panicked"))??;
    // A direct entry-point return bypasses the CRT exit hook. Drain before
    // the loader's atexit handler ends the other threads.
    larp_hle::modules::lifecycle::drain_saves();
    larp_gpu::dlss::nr::clean_exit(code);
    if code == 0 {
        crate::evidence::end();
    }
    println!("title exited with {code}");
    Ok(())
}

fn install_pause_after_dispatcher(
    dispatcher: Result<(), &'static str>,
    install_pause: impl FnOnce() -> Result<(), &'static str>,
) -> Result<(), &'static str> {
    dispatcher.and_then(|()| install_pause())
}

#[cfg(test)]
#[test]
fn pause_hooks_are_not_installed_without_the_dispatcher() {
    assert_eq!(
        install_pause_after_dispatcher(Err("slot write failed"), || panic!("pause hooks ran")),
        Err("slot write failed"),
    );
    assert_eq!(install_pause_after_dispatcher(Ok(()), || Ok(())), Ok(()));
}

/// The layer's own keys of the settings file (`[layer]`, `larp_hle::settings::LAYER_KEYS`)
/// given to the layer by the variables it reads them from, where the environment does not set
/// them (or sets them blank): `keep_graphics_pipelines = on` as `LARP_KEEP_GRAPHICS_PIPELINES`,
/// `preload_threads` as `LARP_PRELOAD_THREADS`. Run with the menu's start choices
/// ([`menu_choices`]), before the mods and anything of the layer start.
fn layer_choices(settings: &Path) {
    let keep = larp_hle::settings::layer_value(settings, "keep_graphics_pipelines");
    let threads = larp_hle::settings::layer_value(settings, "preload_threads");
    let vars = [
        ("LARP_KEEP_GRAPHICS_PIPELINES", keep_graphics_pipelines_setting(keep.as_deref())),
        ("LARP_PRELOAD_THREADS", preload_threads_setting(threads.as_deref())),
    ];
    for (var, to) in vars {
        if larp_hle::settings::env_chooses(std::env::var_os(var).as_deref()) {
            continue;
        }
        if let Some(to) = to {
            // SAFETY: at the start, before any thread of ours reads the environment.
            unsafe { std::env::set_var(var, &to) };
            println!("settings       layer: {var}={to}");
        }
    }
}

/// What `keep_graphics_pipelines` in settings.ini asks for: `on` keeps the warmed graphics
/// pipelines; `off`, `default` and anything else leave the layer's own retention.
fn keep_graphics_pipelines_setting(setting: Option<&str>) -> Option<String> {
    setting.is_some_and(|v| v.trim().eq_ignore_ascii_case("on")).then(|| "on".to_owned())
}

/// The pipeline worker count `preload_threads` in settings.ini asks for:
/// its trimmed value, or none where it is empty or `default` (the count by
/// processors and memory). `LARP_PRELOAD_THREADS` (else `LARP_PRELOAD_CPU`)
/// still wins over it in `larp_gpu`.
fn preload_threads_setting(setting: Option<&str>) -> Option<String> {
    let value = setting?.trim();
    (!value.is_empty() && !value.eq_ignore_ascii_case("default")).then(|| value.to_owned())
}

#[cfg(test)]
mod layer_choices_tests {
    use super::{keep_graphics_pipelines_setting, preload_threads_setting};

    #[test]
    fn residency_is_opt_in() {
        assert_eq!(keep_graphics_pipelines_setting(None), None);
        assert_eq!(keep_graphics_pipelines_setting(Some("default")), None);
        assert_eq!(keep_graphics_pipelines_setting(Some("off")), None);
        assert_eq!(keep_graphics_pipelines_setting(Some(" On ")), Some("on".to_owned()));
    }

    #[test]
    fn the_settings_value_is_asked_for_unless_it_is_default() {
        assert_eq!(preload_threads_setting(None), None);
        assert_eq!(preload_threads_setting(Some("default")), None);
        assert_eq!(preload_threads_setting(Some(" DEFAULT ")), None);
        assert_eq!(preload_threads_setting(Some("")), None);
        assert_eq!(preload_threads_setting(Some("low")), Some("low".to_owned()));
        assert_eq!(preload_threads_setting(Some(" 3 ")), Some("3".to_owned()));
    }
}

/// What `LARP_PROMPTS` asks for.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
enum PromptsAsked {
    /// `auto`, and unset, empty or unknown: chosen at start.
    Auto,
    /// `xbox`: the title's own prompts.
    Xbox,
    /// `playstation` (`ps`, `dualsense`) or `keys` (`keycaps`, `keyboard`, `kb`).
    Forced(larp_game::prompts::Style),
    /// `live` (`follow`): the style of the device used last.
    Live,
}

/// `LARP_PROMPTS`, as [`larp_core::switch::word`] reads it.
fn prompts_asked(value: Option<&std::ffi::OsStr>) -> PromptsAsked {
    use larp_game::prompts::Style;
    let words = ["auto", "playstation", "ps", "dualsense", "keys", "keycaps", "keyboard", "kb", "xbox", "live", "follow", "pad"];
    match larp_core::switch::word_in("LARP_PROMPTS", value, &words) {
        Some("xbox" | "pad") => PromptsAsked::Xbox,
        Some("playstation" | "ps" | "dualsense") => PromptsAsked::Forced(Style::PlayStation),
        Some("keys" | "keycaps" | "keyboard" | "kb") => PromptsAsked::Forced(Style::KeyCaps),
        Some("live" | "follow") => PromptsAsked::Live,
        _ => PromptsAsked::Auto,
    }
}

/// The prompt style `LARP_PROMPTS=auto` picks, once at start: key caps when
/// mouse & keyboard is asked for (`LARP_CONTROLS=mnk`) or no controller is
/// connected, PlayStation symbols for a DualSense/DS4, else the stock Xbox
/// prompts (`None`).
fn auto_prompt_style() -> Option<larp_game::prompts::Style> {
    use larp_hle::modules::gameinput::{self, mouse::ControlsMode};
    let mode = gameinput::mouse::controls_mode();
    let style = pick_prompt_style(mode, gameinput::playstation::connected, gameinput::xinput_connected);
    tracing::info!(
        controls = match mode {
            ControlsMode::Mnk => "mnk",
            ControlsMode::Pad => "pad",
            ControlsMode::Auto => "auto",
        },
        style = match style {
            Some(larp_game::prompts::Style::KeyCaps) => "key caps",
            Some(larp_game::prompts::Style::PlayStation) => "PlayStation",
            None => "Xbox",
        },
        "prompts: LARP_PROMPTS=auto picked the button style"
    );
    style
}

/// What the live prompts show for the last device used. Generic pads retain
/// the PlayStation startup fallback; until any input, `at_start` is used.
fn follow_last_input(
    last: Option<larp_hle::modules::gameinput::LastInput>,
    at_start: Option<larp_game::prompts::Style>,
) -> Option<larp_game::prompts::Style> {
    use larp_game::prompts::Style;
    use larp_hle::modules::gameinput::LastInput;
    match last {
        None => at_start,
        Some(LastInput::KeyboardMouse) => Some(Style::KeyCaps),
        Some(LastInput::PlayStationPad) => Some(Style::PlayStation),
        Some(LastInput::Pad) => (at_start == Some(Style::PlayStation)).then_some(Style::PlayStation),
    }
}

/// [`auto_prompt_style`]'s choice; the pad checks are asked only when needed
/// (an empty XInput slot is slow to answer).
fn pick_prompt_style(
    mode: larp_hle::modules::gameinput::mouse::ControlsMode,
    playstation_pad: impl FnOnce() -> bool,
    xinput_pad: impl FnOnce() -> bool,
) -> Option<larp_game::prompts::Style> {
    use larp_game::prompts::Style;
    use larp_hle::modules::gameinput::mouse::ControlsMode;
    if mode == ControlsMode::Mnk {
        Some(Style::KeyCaps)
    } else if playstation_pad() {
        Some(Style::PlayStation)
    } else if mode == ControlsMode::Pad || xinput_pad() {
        None
    } else {
        Some(Style::KeyCaps)
    }
}

#[cfg(test)]
mod prompt_style_tests {
    use super::{PromptsAsked, follow_last_input, pick_prompt_style, prompts_asked};
    use larp_game::prompts::Style;
    use larp_hle::modules::gameinput::LastInput;
    use larp_hle::modules::gameinput::mouse::ControlsMode;
    use std::ffi::OsStr;

    #[test]
    fn prompts_variable_maps_each_word_to_its_style() {
        let asked = |v: &str| prompts_asked(Some(OsStr::new(v)));
        assert_eq!(prompts_asked(None), PromptsAsked::Auto, "unset");
        assert_eq!(asked("auto"), PromptsAsked::Auto);
        assert_eq!(asked("xbox"), PromptsAsked::Xbox);
        assert_eq!(asked("live"), PromptsAsked::Live);
        assert_eq!(asked("Follow"), PromptsAsked::Live);
        assert_eq!(asked("pad"), PromptsAsked::Xbox, "the alias the #1157 thread gives");
        assert_eq!(asked(" Pad "), PromptsAsked::Xbox);
        for v in ["playstation", "ps", "dualsense", " PS "] {
            assert_eq!(asked(v), PromptsAsked::Forced(Style::PlayStation), "{v:?}");
        }
        for v in ["keys", "keycaps", "keyboard", "kb", "Keys\r"] {
            assert_eq!(asked(v), PromptsAsked::Forced(Style::KeyCaps), "{v:?}");
        }
    }

    /// (Nintendo labels are not among this base's prompt styles: its words read as `auto`.)
    #[test]
    fn prompts_variable_reads_empty_and_unknown_as_auto() {
        for v in ["", "key", "playstation5", "1", "nintendo", "switch"] {
            let asked = prompts_asked(Some(OsStr::new(v)));
            assert_eq!(asked, PromptsAsked::Auto, "{v:?}");
        }
    }

    #[test]
    fn mouse_and_keyboard_asked_for_shows_key_caps_even_with_pads() {
        assert_eq!(pick_prompt_style(ControlsMode::Mnk, || true, || true), Some(Style::KeyCaps));
    }

    #[test]
    fn playstation_pad_shows_playstation_symbols() {
        assert_eq!(pick_prompt_style(ControlsMode::Auto, || true, || false), Some(Style::PlayStation));
        assert_eq!(pick_prompt_style(ControlsMode::Pad, || true, || false), Some(Style::PlayStation));
    }

    #[test]
    fn xbox_pad_or_pad_mode_keeps_xbox_prompts() {
        assert_eq!(pick_prompt_style(ControlsMode::Auto, || false, || true), None);
        assert_eq!(pick_prompt_style(ControlsMode::Pad, || false, || false), None);
    }

    #[test]
    fn auto_prompts_follow_the_last_device_used() {
        for at_start in [None, Some(Style::KeyCaps), Some(Style::PlayStation)] {
            assert_eq!(follow_last_input(None, at_start), at_start, "nothing used yet");
            assert_eq!(follow_last_input(Some(LastInput::KeyboardMouse), at_start), Some(Style::KeyCaps), "{at_start:?}");
            assert_eq!(follow_last_input(Some(LastInput::PlayStationPad), at_start), Some(Style::PlayStation), "{at_start:?}");
            assert_eq!(
                follow_last_input(Some(LastInput::Pad), at_start),
                (at_start == Some(Style::PlayStation)).then_some(Style::PlayStation),
            );
        }
    }

    #[test]
    fn no_controller_shows_key_caps() {
        assert_eq!(pick_prompt_style(ControlsMode::Auto, || false, || false), Some(Style::KeyCaps));
    }

    #[test]
    fn mnk_never_asks_about_pads() {
        let style = pick_prompt_style(ControlsMode::Mnk, || panic!("PlayStation check asked"), || panic!("XInput check asked"));
        assert_eq!(style, Some(Style::KeyCaps));
    }
}

/// The title's settings file (`settings.ini` beside its storage folder) for
/// the title `exe`, before the title runs; `None` without the layer's config.
fn settings_file(exe: &Path) -> Option<std::path::PathBuf> {
    let cfg = larp_core::Config::load().ok()?;
    let title_dir = exe.parent().unwrap_or(Path::new("."));
    let manifest = std::fs::read_to_string(title_dir.join("MicrosoftGame.config")).unwrap_or_default();
    let title = larp_hle::runtime::Title::from_manifest(&manifest);
    let storage = cfg.data_subdir(&format!("{:08X}/storage", title.id)).ok()?;
    Some(storage.with_file_name("settings.ini"))
}

/// The output size this start asks for (`larp_hle::settings::start_output_size`), read before
/// the mods and the title start.
pub fn start_output_size(exe: &Path) -> Option<(u32, u32)> {
    larp_hle::settings::start_output_size(&settings_file(exe).unwrap_or_default())
}

/// The start options chosen in the settings menu (its own file beside the
/// title's settings file, `larp_hle::settings`): each variable the
/// environment does not set (or sets blank) is set from it, each budget the command line
/// does not give is taken from it. Run before the mods and the title.
pub fn menu_choices(exe: &Path, stream: Option<u64>, card: Option<u64>) -> (Option<u64>, Option<u64>) {
    let Some(settings) = settings_file(exe) else { return (stream, card) };
    // The layer's own keys of the settings file (`[layer]`), where the environment leaves them.
    layer_choices(&settings);
    let value = |key: &str| larp_hle::settings::menu_value(&settings, key);
    // (Only the variables something of this base reads: a row whose variable nothing reads
    // is no row of the menu, `larp_hle::settings`' `extra.rs`.)
    let vars: [(&str, &'static str, fn(&str) -> Option<&'static str>); 10] = [
        ("controls", "LARP_CONTROLS", |v| match v {
            "mnk" => Some("mnk"),
            "pad" => Some("pad"),
            _ => None,
        }),
        ("prompts", "LARP_PROMPTS", |v| match v {
            "live" => Some("live"),
            "xbox" => Some("xbox"),
            "playstation" => Some("playstation"),
            "keys" => Some("keys"),
            _ => None,
        }),
        ("ds_triggers", "LARP_DS_TRIGGERS", |v| match v {
            "0" => Some("0"),
            "1" => Some("1"),
            _ => None,
        }),
        ("ds_trigger_strength", "LARP_DS_TRIGGER_STRENGTH", |v| match v {
            "medium" => Some("medium"),
            "weak" => Some("weak"),
            "off" => Some("off"),
            _ => None,
        }),
        ("ds_lightbar", "LARP_DS_LIGHTBAR", |v| match v {
            "off" => Some("off"),
            "blue" => Some("blue"),
            "red" => Some("red"),
            "amber" => Some("amber"),
            "magenta" => Some("magenta"),
            "white" => Some("white"),
            _ => None,
        }),
        ("ds_haptics", "LARP_DS_HAPTICS", |v| match v {
            "0" => Some("0"),
            "1" => Some("1"),
            _ => None,
        }),
        ("haptics_gain", "LARP_HAPTICS_GAIN_DB", |v| match v {
            "0" => Some("0"),
            "4" => Some("4"),
            "6" => Some("6"),
            "8" => Some("8"),
            "10" => Some("10"),
            "12" => Some("12"),
            "14" => Some("14"),
            _ => None,
        }),
        ("perf_overlay", "LARP_PERF_OVERLAY", |v| match v {
            "mini" => Some("mini"),
            "1" | "medium" => Some("medium"),
            _ => None,
        }),
        ("vsync", "LARP_NO_TEARING", |v| (v == "1").then_some("1")),
        // Auto (the default) sets nothing: `larp_gpu::list::thin` decides by frame generation.
        ("defer_lists", "LARP_DEFER_LISTS", |v| match v {
            "1" => Some("1"),
            "0" => Some("0"),
            _ => None,
        }),
    ];
    for (key, var, to) in vars {
        if larp_hle::settings::env_chooses(std::env::var_os(var).as_deref()) {
            continue;
        }
        if let Some(to) = value(key).as_deref().and_then(to) {
            // SAFETY: at the start, before any thread of ours reads the environment.
            unsafe { std::env::set_var(var, to) };
            larp_hle::settings::set_by_menu(var);
            println!("settings       menu: {var}={to}");
        }
    }
    // What the menu's file keeps of the panels' look (their corner, and the painted small
    // panel's shade, colour and parts) is given to the panels here, the environment's own
    // variable first (`LARP_PANEL_CORNER`...: the menu shows the row as fixed by it), else the
    // menu's file.
    for key in ["panel_corner", "panel_opacity", "panel_color", "panel_small_detail"] {
        let chosen = std::env::var(format!("LARP_{}", key.to_ascii_uppercase()))
            .ok()
            .filter(|v| larp_hle::settings::env_chooses(Some(std::ffi::OsStr::new(v))))
            .or_else(|| value(key));
        if let Some(chosen) = chosen {
            larp_gpu::overlay::panels::set(key, chosen.trim());
        }
    }
    // A budget in MB, as the command line's own (a positive whole number).
    let budget = |key: &str| value(key).and_then(|v| v.trim().parse::<u64>().ok()).filter(|&mb| mb >= 1);
    (stream.or_else(|| budget("stream_budget")), card.or_else(|| budget("card_budget")))
}

/// The title's calls into the console's ray-tracing structure builder
/// (`XboxBvhBuilder.dll`) go to `larp_gpu::bvh`, which answers the prebuild with the host's
/// sizes and the build, rehydrate and copy calls with host structures alone (the prebuild with
/// the DLL's own when the host has no ray tracing), and the title's structure memory is the
/// layer's buffers (`crate::hooks::bvh_memory`). Only if all four imports are there and both
/// memory functions are detoured; else no import is touched (a detour placed runs the function
/// as it was), and nothing builds the title's structures.
fn bvh_builder(image: &larp_loader::LoadedImage, hash: &str) -> Result<()> {
    use larp_hle::bvh;
    const DLL: &str = "xboxbvhbuilder";
    const PREBUILD: &str = "?GetRaytracingAccelerationStructurePrebuildInfo@XboxBvhBuilder@@";
    let imports = [
        (PREBUILD, bvh::prebuild as *const () as usize),
        ("?BuildRaytracingAccelerationStructureBatched2X@XboxBvhBuilder@@", bvh::build as *const () as usize),
        ("?RehydrateRaytracingAccelerationStructureBatched2X@XboxBvhBuilder@@", bvh::rehydrate as *const () as usize),
        ("?CopyRaytracingAccelerationStructure@XboxBvhBuilder@@", bvh::copy as *const () as usize),
    ];
    // All four first: one missing, or bound to nothing (the prebuild's is called without host
    // ray tracing), leaves every slot as it was.
    let bound = |symbol: &str| image.bound_import(DLL, symbol).is_some_and(|(_, at)| at != 0);
    if let Some((missing, _)) = imports.iter().find(|(symbol, _)| !bound(symbol)) {
        tracing::warn!("hook: none for the ray-tracing structure builder: no bound import {missing}");
        return Ok(());
    }
    if !crate::hooks::bvh_memory(hash, image.base()) {
        tracing::warn!("hook: none for the ray-tracing structure builder: its structure memory's functions are not detoured");
        return Ok(());
    }
    let mut console_prebuild = 0;
    for (symbol, entry) in imports {
        let original = image.hook_import(DLL, symbol, entry)?;
        if symbol == PREBUILD {
            console_prebuild = original.unwrap_or(0);
        }
        tracing::debug!("hook: {symbol} (host ray tracing)");
    }
    bvh::now_hooked(console_prebuild);
    Ok(())
}

/// Unless `LARP_UPSCALER=off`: the title's FidelityFX upscaler is answered
/// by DLSS or FSR (`larp_gpu::dlss`, `larp_gpu::fsr`): the four
/// FidelityFX imports go to the layer and the title's upscaler pick is
/// detoured to the FidelityFX path. Everything is checked first (the build's
/// hooks, the imports, NGX and AMD's runtime on the host device); each of
/// the two missing is said, and with neither the title is left as it is.
fn dlss(hash: &str, image: &larp_loader::LoadedImage) -> Result<bool> {
    use larp_hle::dlss;
    let mode = larp_game::hooks::hooks(hash).and_then(|h| h.upscaler_mode);
    if !dlss::wanted() {
        if let Some(mode) = mode {
            crate::hooks::upscaler_fallback(image.base(), &mode);
        }
        return Ok(false);
    }
    let not_used = |why: &str| {
        println!("dlss           not used: {why}");
        dlss::not_used(why);
    };
    const DLL: &str = "amd_fidelityfx_loader_xbox";
    let Some(mode) = mode else {
        not_used("no hooks for this build (the upscaler's pick)");
        return Ok(false);
    };
    let imports = [
        ("ffxCreateContext", dlss::create_context as *const () as usize),
        ("ffxDestroyContext", dlss::destroy_context as *const () as usize),
        ("ffxDispatch", dlss::dispatch as *const () as usize),
        ("ffxQuery", dlss::query as *const () as usize),
    ];
    if let Some((missing, _)) = imports.iter().find(|(symbol, _)| image.bound_import(DLL, symbol).is_none()) {
        not_used(&format!("no import {missing}"));
        return Ok(false);
    }
    // Each upscaler readied by itself: one missing leaves the other.
    let mut ready = false;
    for (upscaler, name, prepared) in [
        (dlss::DLSS, "DLSS", dlss::prepare()),
        (dlss::FSR, "FSR", larp_hle::fsr::prepare()),
        (dlss::XESS, "XeSS", larp_hle::xess::prepare()),
    ] {
        match prepared {
            Ok(line) => {
                println!("dlss           {name}: {line}");
                ready = true;
            }
            Err(why) => {
                println!("dlss           {name} not there: {why}");
                dlss::missing(upscaler, &why);
            }
        }
    }
    if !ready {
        crate::hooks::upscaler_fallback(image.base(), &mode);
        not_used("none of DLSS, FSR and XeSS is there");
        return Ok(false);
    }
    // The imports first: only the FidelityFX path calls them, and it is not
    // taken until the pick is detoured. The console's FidelityFX code is
    // never called.
    for (symbol, entry) in imports {
        image.hook_import(DLL, symbol, entry)?;
        tracing::debug!("hook: {symbol} (LARP_UPSCALER)");
    }
    let hooked = crate::hooks::upscaler_mode(image.base(), &mode);
    if hooked {
        // Frame generation goes by the upscaler dispatch's inputs.
        crate::hooks::camera_source(hash, image.base());
        // Each generator's answer: DLSS's where Streamline is set up,
        // AMD's where its runtime loads (`larp_hle::ffx::prepare`).
        for line in larp_hle::dlssfg::prepare() {
            println!("dlss           {line}");
        }
    }
    Ok(hooked && dlss::rr_at_start() && larp_hle::rr::asked())
}

fn apply_denoiser_patches(hash: &str, base: usize, _rr_active: bool) {
    let Some(build) = larp_game::identify(hash) else {
        return;
    };
    let setting = std::env::var("LARP_TITLE_DENOISERS").unwrap_or_default();
    let setting = setting.trim();
    // Keep the title's reflection & shadow denoisers intact by default even
    // when Ray Reconstruction is active: disabling the reflection spatial
    // filters causes car-window red/salmon reflection artifacts and up to
    // 16-34% reflective-scene GPU regressions (PR #930 A/B). Explicit opt-in
    // remains available via `LARP_TITLE_DENOISERS=0` or `=reflections`.
    let (why, lists): (&str, &[&[larp_game::CodePatch]]) = if setting == "0" {
        ("LARP_TITLE_DENOISERS=0", &[build.denoiser_filters, build.denoiser_histories])
    } else if setting.eq_ignore_ascii_case("reflections") {
        ("LARP_TITLE_DENOISERS=reflections", &[build.denoiser_filters])
    } else {
        ("", &[])
    };
    let mut patched = 0usize;
    for list in lists {
        for p in *list {
            // SAFETY: checked `expect` bytes inside the mapped title image before title threads start.
            match unsafe { larp_loader::patch(base + p.rva, p.expect, p.write) } {
                Ok(()) => patched += 1,
                Err(e) => tracing::warn!(patch = p.name, rva = format_args!("{:#x}", p.rva), "{why}: denoiser patch skipped: {e}"),
            }
        }
    }
    if patched > 0 {
        println!("dlss           {why}: patched {patched} title denoiser site(s)");
    }
}

/// The debugging aids (README): scheduled stack dumps.
#[cfg(feature = "diagnostics")]
fn diagnostics() {
    larp_loader::dump_stacks_on_schedule();
    larp_hle::modules::audio::timing_probe();
}

/// DLLs the host or our runtime provide are never taken from the title.
fn title_dll(host: &larp_hle::HostPolicy, dll: &str) -> bool {
    !host.allows(dll) && !larp_hle::registry().iter().any(|m| m.serves(dll))
}

/// Title DLLs the title loads itself (`LoadLibrary`) that nothing imports,
/// e.g. The title's upscaler behind its FidelityFX loader.
struct LateDlls {
    host: larp_hle::HostPolicy,
    title_dir: std::path::PathBuf,
    cache_dir: std::path::PathBuf,
    policy: larp_loader::UnimplementedPolicy,
    /// Every title DLL mapped so far, to bind new ones against.
    mapped: std::sync::Mutex<Vec<(String, larp_loader::LoadedImage)>>,
    lock: LoaderLock,
}

impl LateDlls {
    /// Every `LoadLibrary` of the title comes here first. Returns a title
    /// image called `file`, mapping it and the title DLLs it needs first,
    /// binding them and running their `DllMain` on the calling thread, as
    /// the Windows loader would; `None` if `file` is no title image.
    fn load(
        &self,
        file: &str,
        show: impl Fn(&str, larp_loader::BindReport),
    ) -> Result<Option<usize>> {
        use larp_hle::runtime::{forget_image, image_named, set_image_path};
        // Waits while another thread initialises a DLL; a `DllMain` that
        // loads another DLL re-enters.
        self.lock.hold(|| {
            if let Some(base) = image_named(file) {
                return Ok(Some(base));
            }
            let new = {
                let mut mapped = self.mapped.lock().unwrap_or_else(|e| e.into_inner());
                let wanted = |dll: &str| title_dll(&self.host, dll) && image_named(dll).is_none();
                let new = larp_loader::load_title_dll(
                    file,
                    &self.title_dir,
                    &self.cache_dir,
                    &wanted,
                )?;
                let hle = larp_hle::HleResolver::new(self.host.clone());
                let old = larp_loader::WithTitleDlls {
                    inner: &hle,
                    dlls: &mapped,
                };
                let resolver = larp_loader::WithTitleDlls {
                    inner: &old,
                    dlls: &new,
                };
                for (name, dll) in &new {
                    println!(
                        "title dll      {name} at {:#x} (loaded by the title)",
                        dll.base()
                    );
                    show(name, dll.bind_imports(&resolver, self.policy)?);
                    set_image_path(dll.base(), &self.title_dir.join(name));
                }
                // Visible before their `DllMain`s run, which may load more.
                mapped.extend(new.iter().cloned());
                new
            };
            let failed = new.iter().enumerate().find_map(|(i, (name, dll))| {
                // SAFETY: bound above, dependencies attached first.
                let attached = unsafe { dll.attach() };
                attached
                    .err()
                    .map(|e| (i, e.context(format!("attaching {name}"))))
            });
            let Some((i, error)) = failed else {
                return Ok(new.last().map(|(_, dll)| dll.base()));
            };
            // As `LoadLibrary` does when a `DllMain` fails: detach what this
            // load attached (the failed one too) and unmap all of it.
            let bases: Vec<_> = new.iter().map(|(_, d)| d.base()).collect();
            self.mapped
                .lock()
                .unwrap_or_else(|e| e.into_inner())
                .retain(|(_, d)| !bases.contains(&d.base()));
            for (_, done) in new[..=i].iter().rev() {
                // SAFETY: attached (or failing to) on this thread just now.
                unsafe { done.detach() };
            }
            for (_, dll) in new {
                forget_image(dll.base());
                // SAFETY: detached, and no title code holds it yet.
                unsafe { dll.unload() };
            }
            Err(error)
        })
    }
}

/// The Windows loader lock's shape: one thread at a time, re-entered by
/// the thread that holds it.
#[derive(Default)]
struct LoaderLock {
    owner: std::sync::Mutex<(Option<std::thread::ThreadId>, usize)>,
    free: std::sync::Condvar,
}

impl LoaderLock {
    fn hold<T>(&self, f: impl FnOnce() -> T) -> T {
        let me = std::thread::current().id();
        let lock = || self.owner.lock().unwrap_or_else(|e| e.into_inner());
        {
            let mut owner = lock();
            while owner.0.is_some_and(|o| o != me) {
                owner = self.free.wait(owner).unwrap_or_else(|e| e.into_inner());
            }
            *owner = (Some(me), owner.1 + 1);
        }
        let result = f();
        let mut owner = lock();
        owner.1 -= 1;
        if owner.1 == 0 {
            owner.0 = None;
            self.free.notify_one();
        }
        result
    }
}

/// `LARP_TITLE_WATCHDOG=0`: the title's watchdog is told to quit. It ends
/// the process when its heartbeat has not changed for 30 one-second ticks,
/// by writing to address 0 (`+0x23cf683` or `+0x2215c35`, which reads as a crash); larp
/// feeds the heartbeat while a draw waits for its pipeline, but a stall
/// elsewhere (stream-in, a long driver call) still trips it. In
/// VIctory-NVIDIA every run on an RTX 5060 Laptop that ended at
/// `+0x23cf683` had stood 30 s with its frames stopped first. The flag is
/// set again every half second, as the title may clear it while it starts.
/// Off by default: with it a real hang stays a hang instead of ending. LinkoArts Launcher sets it
/// for a build that has not reached the world on the PC yet (its pipelines still being made):
/// 0.49.0 lacked it, and an RTX 5070 Ti Laptop's first starts ended at +0x2215c35.
struct QuietTitleWatchdog {
    stop: std::sync::Arc<std::sync::atomic::AtomicBool>,
    worker: Option<std::thread::JoinHandle<()>>,
}

impl Drop for QuietTitleWatchdog {
    fn drop(&mut self) {
        self.stop.store(true, std::sync::atomic::Ordering::Release);
        if let Some(worker) = self.worker.take() {
            // Wake the worker immediately; joining guarantees it can no longer
            // touch the mapped image when run returns and drops it.
            worker.thread().unpark();
            let _ = worker.join();
        }
    }
}

fn quiet_title_watchdog(base: usize, hash: &blake3::Hash) -> Option<QuietTitleWatchdog> {
    if !std::env::var("LARP_TITLE_WATCHDOG").is_ok_and(|v| v.trim() == "0") {
        return None;
    }
    let Some(flag) = larp_loader::watchdog_quit_flag(base, hash) else {
        eprintln!(
            "LARP_TITLE_WATCHDOG=0: the title's watchdog is not where it is in 1.0.2.1; left alone"
        );
        return None;
    };
    eprintln!("LARP_TITLE_WATCHDOG=0: the title's 30 s watchdog is told to quit");
    let stop = std::sync::Arc::new(std::sync::atomic::AtomicBool::new(false));
    let worker_stop = std::sync::Arc::clone(&stop);
    let worker = std::thread::Builder::new()
        .name("larp-watchdog-off".to_owned())
        .spawn(move || {
            // SAFETY: the guard joins this worker before the mapped image is
            // dropped, so this writable byte remains valid for the worker's life.
            let byte = unsafe { &*(flag as *const std::sync::atomic::AtomicU8) };
            while !worker_stop.load(std::sync::atomic::Ordering::Acquire) {
                byte.fetch_or(1, std::sync::atomic::Ordering::SeqCst);
                std::thread::park_timeout(std::time::Duration::from_millis(500));
            }
        });
    match worker {
        Ok(worker) => Some(QuietTitleWatchdog {
            stop,
            worker: Some(worker),
        }),
        Err(error) => {
            eprintln!(
                "LARP_TITLE_WATCHDOG=0: the title's watchdog could not be told to quit: {error}"
            );
            None
        }
    }
}

/// LinkoArts: what a start does about the console: as chosen; as chosen with the mark that a
/// Series X start is under way (removed when the run reaches the world,
/// `larp_gpu::lastrun::remove_in_world`); or Series S in its place. An RTX 5070's starts of 0.49.1
/// after F10's Series X ended in the title's own breakpoint at Game Init (+0x31f50), one after
/// the other.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum ConsoleStart {
    AsChosen,
    Mark,
    SeriesS { first: bool },
}

/// `series_x`: the console this start would be; `mark`: the mark's text, if there is one;
/// `crashed_before_world`: the run before ended in an unhandled exception before the world.
fn console_fallback(series_x: bool, mark: Option<&str>, crashed_before_world: bool) -> ConsoleStart {
    if !series_x {
        return ConsoleStart::AsChosen;
    }
    match mark.map(str::trim) {
        Some(m) if m.starts_with("series-s") => ConsoleStart::SeriesS { first: false },
        Some(m) if m.starts_with("series-x") && crashed_before_world => ConsoleStart::SeriesS { first: true },
        _ => ConsoleStart::Mark,
    }
}

#[cfg(test)]
mod console_fallback_tests {
    use super::{ConsoleStart, console_fallback};

    #[test]
    fn a_series_x_start_that_crashed_before_the_world_makes_the_next_ones_series_s() {
        // Series S chosen: nothing to do, whatever the mark.
        assert_eq!(console_fallback(false, Some("series-s"), true), ConsoleStart::AsChosen);
        // Series X, no mark: marked.
        assert_eq!(console_fallback(true, None, true), ConsoleStart::Mark);
        // Series X marked, and that run crashed before the world: Series S from now on.
        assert_eq!(console_fallback(true, Some("series-x started"), true), ConsoleStart::SeriesS { first: true });
        // Series X marked, but that run ended otherwise (closed at the title): marked again.
        assert_eq!(console_fallback(true, Some("series-x started"), false), ConsoleStart::Mark);
        // Already falling back: stays Series S, even after a good Series S run.
        assert_eq!(console_fallback(true, Some("series-s: why"), false), ConsoleStart::SeriesS { first: false });
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    const ID: u32 = 0x7952_987A;

    struct Fixture(PathBuf);

    impl Fixture {
        fn new() -> Self {
            use std::sync::atomic::{AtomicUsize, Ordering};
            static NEXT: AtomicUsize = AtomicUsize::new(0);
            let nonce = NEXT.fetch_add(1, Ordering::Relaxed);
            let dir = std::env::temp_dir().join(format!("vodka-title-{}-{nonce}", std::process::id()));
            fs::create_dir(&dir).unwrap();
            Self(dir)
        }

        fn write(&self, name: &str, value: &str) {
            let file = self.0.join(name);
            fs::create_dir_all(file.parent().unwrap()).unwrap();
            fs::write(file, value).unwrap();
        }

        fn read(&self, name: &str) -> String {
            fs::read_to_string(self.0.join(name)).unwrap()
        }

        fn legacy() -> Self {
            let f = Self::new();
            f.write("00000000/saves/user/slot", "progress");
            f.write("00000000/storage/folder/file", "data");
            f.write("00000000/settings.ini", "original");
            f
        }
    }

    impl Drop for Fixture {
        fn drop(&mut self) {
            fs::remove_dir_all(&self.0).unwrap();
        }
    }

    #[test]
    fn config_precedes_text_fallback_regardless_of_case() {
        let f = Fixture::new();
        f.write("MicrosoftGame.Config.txt", "<Game><TitleId>1234</TitleId></Game>");
        assert_eq!(load_title(&f.0, || None).id, 0x1234);
        f.write("mICROSOFTgAME.Config", "<Game><TitleId>abcd</TitleId></Game>");
        assert_eq!(load_title(&f.0, || panic!("valid ID needs no fallback")).id, 0xabcd);
    }

    #[test]
    fn directory_is_not_a_manifest() {
        let f = Fixture::new();
        fs::create_dir(f.0.join("MicrosoftGame.config")).unwrap();
        assert_eq!(find_title_manifest(&f.0), None);
        f.write("MICROSOFTGAME.CONFIG.TXT", "<Game><TitleId>1234</TitleId></Game>");
        assert_eq!(load_title(&f.0, || None).id, 0x1234);
    }

    #[test]
    fn only_known_builds_supply_a_missing_id_and_keep_other_manifest_fields() {
        let f = Fixture::new();
        let known = || larp_game::identify(larp_game::KNOWN_BUILDS[0].blake3);
        assert_eq!(load_title(&f.0, known).id, ID);
        assert_eq!(load_title(&f.0, || larp_game::identify("unknown")).id, 0);
        f.write("MicrosoftGame.config", "<Game><StoreId>abc</StoreId></Game>");
        let title = load_title(&f.0, known);
        assert_eq!(title.id, ID);
        assert_eq!(title.store_id, "abc");
    }

    #[test]
    fn empty_profile_recovers_saves_and_storage_but_keeps_launcher_settings() {
        let f = Fixture::legacy();
        fs::create_dir_all(f.0.join("7952987A/saves/user")).unwrap();
        f.write("7952987A/settings.ini", "launcher");
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/user/slot"), "progress");
        assert_eq!(f.read("7952987A/storage/folder/file"), "data");
        assert_eq!(f.read("7952987A/settings.ini"), "launcher");
        assert_eq!(f.read("00000000/saves/user/slot"), "progress");
        assert_eq!(f.read("00000000/storage/folder/file"), "data");
        assert_eq!(f.read("00000000/settings.ini"), "original");
    }

    #[test]
    fn missing_profile_recovers_settings_once() {
        let f = Fixture::legacy();
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/settings.ini"), "original");
        assert_eq!(f.read("7952987A/saves/user/slot"), "progress");
        f.write("7952987A/saves/user/slot", "new progress");
        f.write("00000000/saves/extra", "old");
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/user/slot"), "new progress");
        assert!(!f.0.join("7952987A/saves/extra").exists());
    }

    #[test]
    fn any_nested_destination_save_blocks_the_entire_recovery() {
        let f = Fixture::legacy();
        f.write("7952987A/saves/other/nested/data", "new");
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/other/nested/data"), "new");
        for name in ["saves/user/slot", "storage", "settings.ini"] {
            assert!(!f.0.join("7952987A").join(name).exists());
        }
    }

    #[test]
    fn populated_storage_is_never_merged() {
        let f = Fixture::legacy();
        f.write("7952987A/storage/other/file", "new");
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/user/slot"), "progress");
        assert_eq!(f.read("7952987A/storage/other/file"), "new");
        assert!(!f.0.join("7952987A/storage/folder").exists());
    }

    #[test]
    fn empty_legacy_saves_do_not_trigger_migration() {
        let f = Fixture::new();
        fs::create_dir_all(f.0.join("00000000/saves/empty")).unwrap();
        f.write("00000000/settings.ini", "legacy");
        preserve_zero_title_data(&f.0, ID);
        assert!(!f.0.join("7952987A").exists());
    }

    #[cfg(unix)]
    #[test]
    fn recovery_skips_links_in_both_trees() {
        use std::os::unix::fs::symlink;
        let f = Fixture::legacy();
        f.write("outside/source", "unrelated");
        f.write("00000000/saves/blocked/slot", "old");
        fs::create_dir_all(f.0.join("7952987A/saves")).unwrap();
        symlink(f.0.join("outside"), f.0.join("00000000/saves/link")).unwrap();
        symlink(f.0.join("outside"), f.0.join("7952987A/saves/blocked")).unwrap();
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/user/slot"), "progress");
        assert!(!f.0.join("7952987A/saves/link").exists());
        assert!(!f.0.join("outside/slot").exists());
    }

    #[cfg(windows)]
    #[test]
    fn locked_save_leaves_no_placeholder_and_can_be_retried() {
        use std::os::windows::fs::OpenOptionsExt;
        let f = Fixture::legacy();
        let lock = fs::OpenOptions::new()
            .read(true)
            .share_mode(0)
            .open(f.0.join("00000000/saves/user/slot"))
            .unwrap();
        preserve_zero_title_data(&f.0, ID);
        assert!(!f.0.join("7952987A/saves/user/slot").exists());
        assert!(!f.0.join("7952987A/settings.ini").exists());
        drop(lock);
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(f.read("7952987A/saves/user/slot"), "progress");
    }

    #[test]
    fn recovery_remaps_zero_scid_containers_from_legacy_and_already_copied_trees() {
        let f = Fixture::new();
        f.write(
            "00000000/saves/0009000000000001/00000000-0000-0000-0000-000000000000/SARC0001/v1/0",
            "story-slot",
        );
        preserve_zero_title_data(&f.0, ID);
        assert_eq!(
            f.read(
                "7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0001/v1/0"
            ),
            "story-slot"
        );
        assert!(
            !f.0.join("7952987A/saves/0009000000000001/00000000-0000-0000-0000-000000000000")
                .exists()
        );

        let manual = Fixture::new();
        manual.write(
            "7952987A/saves/0009000000000001/00000000-0000-0000-0000-000000000000/SARC0002/v1/0",
            "manual-copy",
        );
        preserve_zero_title_data(&manual.0, ID);
        assert_eq!(
            manual.read(
                "7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0002/v1/0"
            ),
            "manual-copy"
        );
        // Never overwrite an already populated target SCID.
        manual.write(
            "7952987A/saves/0009000000000001/00000000-0000-0000-0000-000000000000/SARC0003/v1/0",
            "extra",
        );
        preserve_zero_title_data(&manual.0, ID);
        assert!(
            !manual
                .0
                .join(
                    "7952987A/saves/0009000000000001/00000000-0000-0000-0000-00007952987a/SARC0003/v1/0"
                )
                .exists()
        );
    }
}

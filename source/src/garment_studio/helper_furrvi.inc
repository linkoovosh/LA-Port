// modmee_garment.exe: characters that are already on the game's skeleton (FurrVI Studio, the VicePeds importer), read
// between `struct Args` and `run`. gs_furrvi.hpp knows the files; the character itself is still made by
// tools/characters/pack.py, through its way for finished models (--finished): nothing is fitted a second time.
//
// Answers -1 when there is nothing to do here: the usual steps go on as if this file did not exist. So does everything
// that pack.py's finished way turns down as not a finished model, and a pack.py that has no such way.
fs::path tool_path(const char* key)
{
#ifdef _WIN32
    wchar_t path[2048]{};
    const auto n = GetEnvironmentVariableW(from_u8(key).c_str(), path, 2048);
    return n && n < 2048 ? fs::path(path) : fs::path{};
#else
    const char* p = std::getenv(key);
    return p ? fs::path(p) : fs::path{};
#endif
}
// Players may still point to the pack.py of an earlier release: does this one know the option?
bool pack_takes(const fs::path& pack, const char* option)
{
    std::error_code ec;
    if (!pack.is_absolute() || pack.filename() != "pack.py" || is_link(pack) || !fs::is_regular_file(pack, ec))
        return false;
    return read_text(pack, 4u << 20).find(option) != std::string::npos;
}
// The other way: a saved garment or an imported character as a .glb in the folder the player chose (gs_export.hpp).
int export_glb(const Args& a, const fs::path& plugins, const Job& job)
{
    if (!plugins.is_absolute() || is_link(plugins))
        fail("say where Modmee is installed");
    const fs::path to = a.path("--to");
    std::vector<fs::path> keep_out{plugins};
    for (fs::path up = plugins; up.has_parent_path() && up.parent_path() != up; up = up.parent_path())
        if (gamefiles::is_game_dir(up.parent_path()))
            keep_out.push_back(up.parent_path());
    if (const std::string no = exporting::folder_problem(to, keep_out); !no.empty())
        fail(no);
    const std::string g = a.get("--garment"), c = a.get("--character");
    const bool garment = g.rfind("lucia/", 0) == 0 || g.rfind("jason/", 0) == 0;
    if (garment == !c.empty() || (!garment && (c.size() != 1 || c[0] < '0' || c[0] > '7')))
        fail("say which garment or character");
    job.step(10, "Reading it");
    const auto shape = garment ? exporting::garment(plugins, g[0] == 'l' ? 2 : 1, g.substr(6)) : exporting::character(plugins, c[0] - '0');
    job.step(60, "Writing the file");
    say("OK", "export " + u8(exporting::write(shape, to).filename()));  // (no path: the answer goes into modmee.log)
    return 0;
}
int furrvi_first(const Args& a, const fs::path& plugins, const fs::path& jobdir, const Job& job)
{
    if (a.cmd == "export")
        return export_glb(a, plugins, job);
    if (a.cmd != "inspect" && a.cmd != "avatar")
        return -1;
    const fs::path src = from_u8(trim(read_text(jobdir / "source.txt", 4096)));
    const std::string ext = lower(u8(src.extension()));
    if (a.cmd == "inspect") {
        if (ext != ".character")
            return -1;
        // the model its importer made, checked against the file's own checksum; the usual steps take it from here
        job.step(5, "Reading the VicePeds character");
        const fs::path model = jobdir / "model.glb";
        studio::copy_source(src, model, job);
        write_text_atomic(jobdir / "source.txt", u8(model) + "\n");
        log_line("furrvi: the model of a VicePeds character was taken out of its file");
        return -1;
    }
    const fs::path python = tool_path("MODMEE_MODEL_PYTHON"), pack = tool_path("MODMEE_CHARACTER_PACK"), rig = tool_path("MODMEE_FR1_RIG");
    std::error_code ec;
    if (a.get("--rig-mode") != "skin" || ext != ".glb" || !src.is_absolute() || !jobdir.is_absolute() || !plugins.is_absolute() || is_link(plugins) || !python.is_absolute() ||
        !fs::is_regular_file(python, ec) || !rig.is_absolute() || is_link(rig) || !fs::is_directory(rig, ec) || !pack_takes(pack, "--finished"))
        return -1;
    uint64_t size = 0;
    if (pipe::file_sha256(src, size) != a.get("--sha"))
        return -1;  // (the usual steps say what is wrong)
    fs::path model;
    try {
        if (!studio::on_game_skeleton(studio::read_glb(src).doc))
            return -1;
        model = studio::with_joints(src, jobdir);
    } catch (const Error& e) {
        log_line(std::string("furrvi: not read as a finished model: ") + e.what());
        return -1;
    }
    job.step(15, "This model is already on the game's skeleton: checking it");
    const std::string sha = pipe::file_sha256(model, size);
    std::string output;
    const int rc = run_capture(python, {"-IB", u8(pack), u8(model), "--rig", u8(rig), "--plugins", u8(plugins), "--browser-sha", sha, "--browser-job", u8(jobdir), "--finished"}, output, 600, &job);
    if (rc == 0) {
        log_line(model == src ? "furrvi: finished model, taken as it is" : "furrvi: finished model, with the joints it left out");
        job.step(100, "Character slot ready");
        say("OK", "avatar");
        return 0;
    }
    if (rc == -2)
        fail("Conversion timed out. Check Imported characters first, then try a simpler mesh.");
    std::string why;
    if (const auto at = output.rfind("Import failed - "); at != std::string::npos)
        why = output.substr(at + 16, 220), why = why.substr(0, why.find_first_of("\r\n"));
    log_line("furrvi: the way for finished models said: " + (why.empty() ? std::string("nothing") : label_text(why, 180)));
    // Its own refusals ("not a finished model: …", "a finished model must be …"): the usual way may still take it. So it
    // may when nothing readable came back. A full set of slots, the same model twice, a broken picture: that is the answer.
    if (why.empty() || why.find("finished model") != std::string::npos || why.find_first_of("/\\") != std::string::npos)
        return -1;
    fail(label_text(why, 180));
}

// Standalone, synthetic inputs only: Sketchfab download answers in the measured shapes (made-up addresses, sizes
// and signatures) and self-made glTF archives. Exercises the production planner, archive packer and import path.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include "models/service.hpp"
using namespace mgs;
namespace mb = mgs::models;
namespace dl = mgs::models::delivery;
using std::string;

static const string id = "0123456789abcdef0123456789abcdef";
static const string other = "fedcba9876543210fedcba9876543210";
static const string sf = R"({"uid":"0123456789abcdef0123456789abcdef","name":"Blue shirt","user":{"username":"demo"},"license":{"uid":"322a749bcfa841b29dff1e8a1bb74b0b","label":"CC Attribution"},"thumbnails":{"images":[{"width":320,"url":"https://media.sketchfab.com/test.png"}]},"isDownloadable":true,"isAgeRestricted":false})";
static const string cdnFile = "https://sketchfab-prod-media.s3.amazonaws.com/archives/fixture.glb?X-Amz-Signature=fixture";
static const string cdnZip = "https://sketchfab-prod-media.s3.amazonaws.com/archives/fixture.zip?X-Amz-Signature=fixture";

template <class T> string refusal(T f)
{
    try {
        f();
    } catch (const Error& e) {
        return e.what();
    }
    fprintf(stderr, "expected a refusal\n");
    abort();
}
static void says(const string& message, const string& part)
{
    if (message.find(part) == string::npos) {
        fprintf(stderr, "message \"%s\" lacks \"%s\"\n", message.c_str(), part.c_str());
        abort();
    }
}
static string archive(const string& type, const string& model, const string& tail = "")
{
    return "/i/archives/latest?archiveType=" + type + "&model=" + model + tail;
}
static string entry(const string& url, long long size, long long texture = 0)
{
    string e = "{\"url\":\"" + url + "\"";
    if (size >= 0)
        e += ",\"size\":" + std::to_string(size);
    if (texture)
        e += ",\"textureMaxResolution\":" + std::to_string(texture);
    return e + "}";
}
// The signed-in site's answer (12-19 shape): GLB at two texture sizes, glTF, USDZ and source.
static string site(long long glb2048, long long glb1024, long long gltf, const string& model = id)
{
    return R"({"status":"Authorized","latest":{"glb":[)" + entry(archive("glb", model, "&textureMaxResolution=2048"), glb2048, 2048) + "," +
           entry(archive("glb", model, "&textureMaxResolution=1024"), glb1024, 1024) + R"(],"gltf":[)" + entry(archive("gltf", model), gltf) +
           R"(],"usdz":[)" + entry(archive("usdz", model), 7055752) + R"(],"source":[)" + entry(archive("source", model), 32770627) + "]}}";
}
static dl::Plan plan(const string& answer, const string& model = id) { return dl::plan(json::parse(answer), model); }

struct Site : mb::Transport {
    std::map<string, string> answers, files;
    std::vector<string> asked;
    int loads = 0;
    void authorize(bool) override {}
    string api(bool hub, string path, string method, string form) override
    {
        assert(!hub && method == "GET" && form.empty());
        asked.push_back(path);
        const auto it = answers.find(path);
        if (it == answers.end())
            fail("Not found");
        return it->second;
    }
    string bytes(string url, size_t limit) override
    {
        assert(limit == mb::MaxModel);
        ++loads;
        const auto it = files.find(url);
        assert(it != files.end());
        return it->second;
    }
    gtafits::Picture thumbnail(string) override { return {}; }
};

static void same(const src::Source& a, const src::Source& b)
{
    assert(a.parts.size() == b.parts.size() && a.bones.size() == b.bones.size() && a.pictures.size() == b.pictures.size());
    for (size_t i = 0; i < a.parts.size(); ++i) {
        const auto &p = a.parts[i], &q = b.parts[i];
        assert(p.name == q.name && p.material == q.material && p.picture == q.picture && p.colour == q.colour);
        assert(p.pos == q.pos && p.nrm == q.nrm && p.uv == q.uv && p.idx == q.idx && p.joints == q.joints && p.weights == q.weights);
    }
    for (size_t i = 0; i < a.pictures.size(); ++i)
        assert(a.pictures[i].w == b.pictures[i].w && a.pictures[i].h == b.pictures[i].h && a.pictures[i].px == b.pictures[i].px);
}

int main(int argc, char** argv)
{
    assert(argc >= 2);
    const fs::path dir = fs::absolute(argv[1]);
    auto file = [&](const char* name) { return read_file(dir / name, mb::MaxModel); };

    // ---- which file: the planner ----
    assert(dl::archivePath(archive("glb", id)) && dl::archivePath(archive("gltf", id)) &&
           dl::archivePath(archive("glb", id, "&textureMaxResolution=2048")) && dl::archivePath(archive("glb", id, "&textureMaxResolution=1")));
    for (const string& bad : {archive("gltf", id, "&textureMaxResolution=2048"), archive("usdz", id), archive("source", id),
                              archive("glb", id.substr(1)), archive("glb", id + "0"), archive("glb", "0123456789ABCDEF0123456789ABCDEF"),
                              archive("glb", id, "&x=1"), archive("glb", id, "&textureMaxResolution=0"), archive("glb", id, "&textureMaxResolution=02048"),
                              archive("glb", id, "&textureMaxResolution=123456"), archive("glb", id, "&textureMaxResolution=2048&x=1"),
                              archive("glb", id, "&textureMaxResolution=2048#x"), archive("glb", id, "&textureMaxResolution="),
                              "https://sketchfab.com" + archive("glb", id), "/i/archives/latest?model=" + id + "&archiveType=glb",
                              "/i/archives/latest?archiveType=glb&model=" + id + "&textureMaxResolution=2048/../../v3/me", string("/v3/me"),
                              "/i/archives/latest?archiveType=glbx&model=" + id, archive("glb", id) + string(140, '1')})
        assert(!dl::archivePath(bad));

    // The measured answer: the 2048 GLB, by its rebuilt same-site address.
    auto p = plan(site(14172740, 6104096, 12906080));
    assert(p.kind == dl::Plan::Archive && !p.gltf && p.size == 14172740 && p.url == archive("glb", id, "&textureMaxResolution=2048"));
    // 2048 over the limit: the 1024 one.
    p = plan(site(110'000'000, 6104096, 12906080));
    assert(p.kind == dl::Plan::Archive && !p.gltf && p.size == 6104096 && p.url == archive("glb", id, "&textureMaxResolution=1024"));
    // No GLB fits: the glTF archive.
    p = plan(site(200'000'000, 150'000'000, 12906080));
    assert(p.kind == dl::Plan::Archive && p.gltf && p.size == 12906080 && p.url == archive("gltf", id));
    // Nothing fits: says the smallest size.
    p = plan(site(200'000'000, 150'000'000, 120'000'000));
    assert(p.kind == dl::Plan::None && p.reason == "This model's download is 120 MB, over the 96 MiB limit. Use a permitted local file.");
    // A higher texture size than preferred is passed over while a preferred one fits.
    p = plan(R"({"latest":{"glb":[)" + entry(archive("glb", id, "&textureMaxResolution=4096"), 30'000'000, 4096) + "," +
             entry(archive("glb", id, "&textureMaxResolution=2048"), 14'000'000, 2048) + "," +
             entry(archive("glb", id, "&textureMaxResolution=512"), 2'000'000, 512) + "]}}");
    assert(p.kind == dl::Plan::Archive && p.size == 14'000'000 && p.url.ends_with("=2048"));
    // Known sizes first (an unknown size cannot be checked for completeness).
    p = plan(R"({"latest":{"glb":[)" + entry(archive("glb", id, "&textureMaxResolution=2048"), -1, 2048) + "," +
             entry(archive("glb", id, "&textureMaxResolution=1024"), 6'000'000, 1024) + "]}}");
    assert(p.kind == dl::Plan::Archive && p.size == 6'000'000);
    p = plan(R"({"latest":{"glb":[)" + entry(archive("glb", id), -1) + "]}}");
    assert(p.kind == dl::Plan::Archive && p.size == -1 && p.url == archive("glb", id));
    // The documented API answer: a CDN address, used as given once its host is known.
    p = plan(R"({"glb":{"url":")" + cdnFile + R"(","size":5,"expires":300},"gltf":{"url":")" + cdnZip + R"(","size":4}})");
    assert(p.kind == dl::Plan::Direct && !p.gltf && p.url == cdnFile && p.size == 5);
    p = plan(R"({"glb":{"url":"https://media.sketchfab.com/model.glb"}})");
    assert(p.kind == dl::Plan::Direct && p.size == -1);
    p = plan(R"({"gltf":{"url":")" + cdnZip + R"(","size":4}})");
    assert(p.kind == dl::Plan::Direct && p.gltf && p.url == cdnZip);
    // Unknown hosts, other models and other archive types are never used.
    p = plan(R"({"glb":{"url":"https://example.invalid/model.glb","size":5}})");
    assert(p.kind == dl::Plan::None && p.reason == "Sketchfab offered GLB in an unexpected form. Nothing was downloaded. Use a permitted local file.");
    p = plan(R"({"glb":{"url":"http://media.sketchfab.com/model.glb"}})");
    assert(p.kind == dl::Plan::None);
    p = plan(site(14172740, 6104096, 12906080, other));
    assert(p.kind == dl::Plan::None && p.reason == "Sketchfab offered GLB, glTF, USDZ, source files in an unexpected form. Nothing was downloaded. Use a permitted local file.");
    for (const string& url : {archive("usdz", id), archive("glb", id) + "&model=" + other, archive("glb", other) + "&model=" + id,
                              archive("glb", id, "&textureMaxResolution=0"), archive("glb", id, "&textureMaxResolution=abc"),
                              archive("glb", id, "&textureMaxResolution=123456"), archive("glb", id, "&textureMaxResolution=2048&textureMaxResolution=1024"),
                              "/i/archives/other?archiveType=glb&model=" + id, "/i/archives/latest?archiveType=glb&archiveType=gltf&model=" + id,
                              archive("glb", id, "&pad=" + string(300, 'x')), "//example.invalid" + archive("glb", id)})
        assert(plan(R"({"latest":{"glb":[)" + entry(url, 5) + "]}}").kind == dl::Plan::None);
    // Extra query parts are dropped: the address is rebuilt from the model id and the number only.
    p = plan(R"({"latest":{"glb":[)" + entry(archive("glb", id, "&textureMaxResolution=2048&next=https%3A%2F%2Fexample.invalid%2F"), 5, 2048) + "]}}");
    assert(p.kind == dl::Plan::Archive && p.url == archive("glb", id, "&textureMaxResolution=2048"));
    // A texture number in the entry never reaches the address; only the address's own digits do.
    p = plan(R"({"latest":{"glb":[)" + entry(archive("glb", id), 5, 2048) + "]}}");
    assert(p.kind == dl::Plan::Archive && p.url == archive("glb", id));
    // What is said when there is nothing to download.
    p = plan(R"({"status":"Authorized","latest":{"usdz":[)" + entry(archive("usdz", id), 7) + R"(],"source":[)" + entry(archive("source", id), 9) + "]}}");
    assert(p.kind == dl::Plan::None && p.reason == "Sketchfab offers only USDZ, source files for this model, no GLB or glTF. Use a permitted local file.");
    for (const string& empty : {"{}", R"({"status":"Authorized","latest":{}})", R"({"latest":{"glb":[]}})", "[]", "null"})
        assert(plan(empty).reason == "Sketchfab offered no file for this model. Use a permitted local file.");
    assert(plan(site(1, 1, 1), "not-an-id").reason == "Invalid model selection.");
    puts("PASS download answers: site and API shapes, texture choice, limit, rebuilt addresses, refused hosts/models/types, messages");

    // ---- the archive address's answer ----
    auto a = dl::address(json::parse(R"({"url":")" + cdnFile + R"(","size":14172740})"));
    assert(a.url == cdnFile && a.size == 14172740);
    assert(dl::address(json::parse(R"({"url":")" + cdnFile + R"("})")).size == -1);
    says(refusal([] { dl::address(json::parse(R"({"url":"https://example.invalid/a.glb","size":5})")); }), "unknown file host");
    says(refusal([] { dl::address(json::parse(R"({"url":"/i/archives/latest?archiveType=glb"})")); }), "unknown file host");
    says(refusal([] { dl::address(json::parse(R"(["https://media.sketchfab.com/a.glb"])")); }), "did not return a file address");
    says(refusal([] { dl::address(json::parse(R"({"url":")" + cdnFile + R"(","size":200000000})")); }), "200 MB, over the 96 MiB limit");
    puts("PASS archive address answer: CDN host, size and limit");

    // ---- glTF archives packed into one GLB ----
    const auto original = file("original.glb");
    const auto want = src::Gltf({}, Job{}).decode(original);
    assert(want.pictures.size() == 2);
    for (const char* name : {"good-deflate.zip", "good-stored.zip", "good-folder.zip", "good-two-buffers.zip"}) {
        const auto glb = mb::gltfzip::pack(file(name));
        mb::checkContainer(glb, false);
        same(src::Gltf({}, Job{}).decode(glb), want);
        const auto doc = json::parse(reinterpret_cast<const char*>(glb.data()) + 20, Bytes(glb).u32(12));
        assert(doc["buffers"].size() == 1 && !doc["buffers"][0].has("uri"));
        for (const auto& image : doc["images"].items())
            assert(!image.has("uri") && image["bufferView"].index() >= 0 && image["mimeType"].str().starts_with("image/"));
        for (const auto& view : doc["bufferViews"].items())
            assert(view["buffer"].index() == 0 && view["byteOffset"].index() % 4 == 0);
    }
    puts("PASS glTF archives (deflated, stored, in a folder with ./ and %20, two buffers) pack to a GLB that decodes like the original");
    const std::pair<const char*, const char*> refusals[] = {
        {"escape.zip", "External content is disabled."},
        {"escape-encoded.zip", "External content is disabled."},
        {"absolute.zip", "External content is disabled."},
        {"backslash.zip", "External content is disabled."},
        {"backslash-encoded.zip", "External content is disabled."},
        {"drive.zip", "External content is disabled."},
        {"web-uri.zip", "External content is disabled."},
        {"query.zip", "External content is disabled."},
        {"bad-percent.zip", "External content is disabled."},
        {"data-uri.zip", "Embedded data in the glTF scene is not supported."},
        {"missing.zip", "names a file missing from the archive"},
        {"licence-texture.zip", "Only PNG and JPEG textures can be packed."},
        {"bin-texture.zip", "Only PNG and JPEG textures can be packed."},
        {"wrong-magic.zip", "A texture is not the image its name says."},
        {"old-version.zip", "Unsupported model format."},
        {"no-uri-buffer.zip", "Unsupported model format."},
        {"view-outside.zip", "A glTF view points outside its buffer."},
        {"short-buffer.zip", "shorter than its stated length"},
        {"buffer-twice.zip", "over the 96 MiB limit"},
        {"two-scenes.zip", "more than one scene"},
        {"no-scene.zip", "holds no .gltf scene"},
        {"unsafe-name.zip", "unsafe file name"},
        {"duplicate.zip", "lists a file twice"},
        {"crc.zip", "The glTF archive is damaged."},
        {"bomb.zip", "The glTF archive is damaged."},
        {"truncated.zip", "The glTF archive is damaged."},
        {"not-a-zip.zip", "The glTF archive is damaged."},
        {"encrypted.zip", "Encrypted archives are not supported."},
        {"zip64.zip", "ZIP64 archives are not supported."},
        {"method.zip", "unsupported compression"},
        {"split.zip", "Split archives are not supported."},
        {"declared-huge.zip", "over the 96 MiB limit"},
        {"big.zip", "over the 96 MiB limit"},
    };
    for (const auto& [name, message] : refusals)
        says(refusal([&] { mb::gltfzip::pack(file(name)); }), message);
    for (size_t n : {size_t(0), size_t(21), size_t(22)})
        says(refusal([&] { mb::gltfzip::pack(std::vector<uint8_t>(n, 0)); }), "damaged");
    // Every cut of a good archive fails cleanly.
    const auto good = file("good-deflate.zip");
    for (size_t n = 0; n < good.size(); n += 97)
        (void)refusal([&] { mb::gltfzip::pack(std::vector<uint8_t>(good.begin(), good.begin() + n)); });
    puts("PASS archive refusals: path escapes, data/web URIs, missing/skipped files, image magic, views, limits, damage, ZIP64, encryption, split, cuts");

    // ---- the import path with the site's answer ----
    const auto root = fs::current_path() / "test-plugins";
    assert(fs::create_directory(root));
    const auto card = mb::parseCard(json::parse(sf), false);
    const string glb(original.begin(), original.end());
    const auto zipped = file("good-deflate.zip");
    auto fresh = [&](const char* name) {
        Site s;
        s.answers["/v3/models/" + id] = sf;
        return std::make_pair(s, root / name);
    };
    {
        auto [net, plugins] = fresh("glb");
        net.answers["/v3/models/" + id + "/download"] = site(original.size(), 6104096, 12906080);
        net.answers[archive("glb", id, "&textureMaxResolution=2048")] = R"({"url":")" + cdnFile + R"(","size":)" + std::to_string(original.size()) + "}";
        net.files[cdnFile] = glb;
        std::vector<string> steps;
        Job job;
        job.progress = [&](int, const string& text) { steps.push_back(text); };
        const auto out = mb::acquire(net, false, id, card.fingerprint(), plugins, job);
        assert(out.sha == sha256_hex(original) && fs::exists(mb::cacheFile(plugins, out.sha)) && net.loads == 1);
        assert((net.asked == std::vector<string>{"/v3/models/" + id, "/v3/models/" + id + "/download", archive("glb", id, "&textureMaxResolution=2048")}));
        assert(std::find(steps.begin(), steps.end(), "Requesting the file address") != steps.end());
        assert(read_text(mb::cacheFile(plugins, out.sha).parent_path() / "CREDIT.txt", 4096).find("demo") != string::npos);
    }
    {
        auto [net, plugins] = fresh("incomplete");
        net.answers["/v3/models/" + id + "/download"] = site(original.size(), 6104096, 12906080);
        net.answers[archive("glb", id, "&textureMaxResolution=2048")] = R"({"url":")" + cdnFile + R"(","size":)" + std::to_string(original.size() + 1) + "}";
        net.files[cdnFile] = glb;
        assert(refusal([&] { mb::acquire(net, false, id, card.fingerprint(), plugins, {}); }) == "Incomplete GLB.");
        assert(!fs::exists(lib::root(plugins) / "sketchfab") || fs::is_empty(lib::root(plugins) / "sketchfab"));
    }
    {
        auto [net, plugins] = fresh("host");
        net.answers["/v3/models/" + id + "/download"] = site(original.size(), 6104096, 12906080);
        net.answers[archive("glb", id, "&textureMaxResolution=2048")] = R"({"url":"https://example.invalid/fixture.glb","size":5})";
        says(refusal([&] { mb::acquire(net, false, id, card.fingerprint(), plugins, {}); }), "unknown file host");
        assert(net.loads == 0);
    }
    {
        auto [net, plugins] = fresh("gltf");
        net.answers["/v3/models/" + id + "/download"] = R"({"status":"Authorized","latest":{"gltf":[)" + entry(archive("gltf", id), zipped.size()) + "]}}";
        net.answers[archive("gltf", id)] = R"({"url":")" + cdnZip + R"(","size":)" + std::to_string(zipped.size()) + "}";
        net.files[cdnZip] = string(zipped.begin(), zipped.end());
        std::vector<string> steps;
        Job job;
        job.progress = [&](int, const string& text) { steps.push_back(text); };
        const auto out = mb::acquire(net, false, id, card.fingerprint(), plugins, job);
        const auto saved = read_file(mb::cacheFile(plugins, out.sha), mb::MaxModel);
        assert(sha256_hex(saved) == out.sha && saved == mb::gltfzip::pack(zipped));
        same(src::Gltf({}, Job{}).decode(saved), want);
        assert(std::find(steps.begin(), steps.end(), "Packing the glTF files into one GLB") != steps.end());
    }
    {
        auto [net, plugins] = fresh("direct");
        net.answers["/v3/models/" + id + "/download"] = R"({"glb":{"url":")" + cdnFile + R"(","size":)" + std::to_string(original.size()) + "}}";
        net.files[cdnFile] = glb;
        assert(mb::acquire(net, false, id, card.fingerprint(), plugins, {}).sha == sha256_hex(original));
        assert(net.asked.size() == 2);
    }
    {
        auto [net, plugins] = fresh("usdz");
        net.answers["/v3/models/" + id + "/download"] = R"({"latest":{"usdz":[)" + entry(archive("usdz", id), 7) + "]}}";
        assert(refusal([&] { mb::acquire(net, false, id, card.fingerprint(), plugins, {}); }) ==
               "Sketchfab offers only USDZ for this model, no GLB or glTF. Use a permitted local file.");
        assert(net.loads == 0);
    }
    {
        auto [net, plugins] = fresh("damaged-zip");
        net.answers["/v3/models/" + id + "/download"] = R"({"latest":{"gltf":[)" + entry(archive("gltf", id), 64) + "]}}";
        net.answers[archive("gltf", id)] = R"({"url":")" + cdnZip + R"(","size":64})";
        net.files[cdnZip] = "glTF" + string(60, '\0');
        says(refusal([&] { mb::acquire(net, false, id, card.fingerprint(), plugins, {}); }), "The glTF archive is damaged.");
    }
    puts("PASS import with the signed-in site's answer: archive address, GLB and glTF archive, incomplete, unknown host, USDZ only");
    return 0;
}

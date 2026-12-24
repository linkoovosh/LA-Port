#include "local_colours.inc"
namespace local_obs {
using View = std::string_view;
constexpr size_t limit = 2 * 1024 * 1024;
// File format version, shared with tools/local_observations.py. Keep 0.38.1 files readable.
constexpr View skinTag = "MM1 0.38.1 1.0.2.1 skin ";
constexpr View stateTag = "MM1 0.38.1 1.0.2.1 states ";

// The checksum catches accidental damage. It cannot authenticate observations.
uint32_t checksum(View data)
{
    uint32_t h = 2166136261u;
    for (unsigned char c : data) h = (h ^ c) * 16777619u;
    return h;
}
template<class T> bool number(View& line, T& out, int width = 0)
{
    auto pos = line.find(' ');
    auto word = line.substr(0, pos);
    if (word.empty() || (width && word.size() != size_t(width)) || word.front() == '-') return false;
    auto end = word.data() + word.size();
    auto result = std::from_chars(word.data(), end, out, width ? 16 : 10);
    if (result.ec != std::errc{} || result.ptr != end) return false;
    line.remove_prefix(pos == View::npos ? word.size() : pos+1);
    return true;
}
bool parse(View line, UnColour& c)
{
    return number(line,c.item,8) && c.item && number(line,c.variant,8) && c.variant &&
           number(line,c.priority) && c.priority <= 2 && number(line,c.r) && number(line,c.g) &&
           number(line,c.b) && line.empty() && 0 < c.b && c.b <= c.g && c.g < c.r && c.r <= 248;
}
bool parse(View line, WdState& s)
{
    int shop;
    if (!number(line,s.item,8) || !s.item || !number(line,s.original,8) || !s.original ||
        !number(line,s.state,8) || !s.state || s.state == s.original || !number(line,s.slot,8) ||
        !s.slot || !number(line,s.owner,16) || !number(line,s.kind) ||
        !(s.kind <= 21 || (26 <= s.kind && s.kind <= 28)) || !number(line,s.sex) ||
        (s.sex != 1 && s.sex != 2) || !number(line,shop) || shop > 1 || (shop && s.owner) ||
        !number(line,s.family) || !s.family || s.family > 8192 || line.empty() || line.size() > 64 ||
        line.front() == ' ' || line.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ -") != View::npos)
        return false;
    s.shop = shop != 0;
    s.caption.assign(line);
    return true;
}
bool follows(const UnColour& a, const UnColour& b)
{
    return a.item < b.item || (a.item == b.item && a.variant < b.variant);
}
bool follows(const WdState& a, const WdState& b)
{
    return a.item < b.item || (a.item == b.item && a.state < b.state &&
        a.original == b.original && a.owner == b.owner && a.slot == b.slot &&
        a.shop == b.shop && a.kind == b.kind && a.sex == b.sex);
}
template<class T> const char* load(const std::filesystem::path& path, std::vector<T>& dest)
{
    if (!dest.empty()) return "already loaded";
    try {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path,ec)) return "absent";
        auto n = std::filesystem::file_size(path,ec);
        if (ec || !n || n > limit) return "invalid size";
        std::ifstream file(path,std::ios::binary);
        std::string buffer(size_t(n),'\0');
        if (!file.read(buffer.data(),std::streamsize(n)) || file.peek() != EOF) return "read failure";
        View data(buffer);
        constexpr View tag = std::is_same_v<T,UnColour> ? skinTag : stateTag;
        if (!data.starts_with(tag)) return "wrong version or type";
        data.remove_prefix(tag.size());
        uint32_t expected;
        View hex = data.substr(0,8);
        if (data.size() < 9 || data[8] != '\n' || !number(hex,expected,8)) return "bad header";
        data.remove_prefix(9);
        if (checksum(data) != expected) return "damaged";
        std::vector<T> pending;
        while (!data.empty()) {
            auto end = data.find('\n');
            T row{};
            if (!end || end > 192 || pending.size() >= 8192 || data[end-1] == ' ' ||
                !parse(data.substr(0,end),row) || (!pending.empty() && !follows(pending.back(),row)))
                return "bad record";
            pending.push_back(std::move(row));
            data.remove_prefix(end+1);
        }
        dest.swap(pending);
        return dest.empty() ? "empty" : "loaded";
    } catch (...) { return "read failure"; }
}
} // namespace local_obs

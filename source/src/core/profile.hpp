#pragma once
namespace modmee {
// Parse a complete row before touching a profile. In particular, truncation,
// overflow and a missing variant must never become a valid empty selection.
class ProfileRow {
    const char* cursor;
    bool space() const { return *cursor==' ' || *cursor=='\t'; }
    bool end() const { return !*cursor || *cursor=='\n' || *cursor=='\r'; }
    bool hex(unsigned& value) {
        if (cursor[0]=='0' && (cursor[1]=='x' || cursor[1]=='X')) cursor+=2;
        value=0;
        unsigned width=0;
        while (*cursor) {
            char c=*cursor;
            unsigned digit;
            if (c>='0' && c<='9') digit=c-'0';
            else if (c>='a' && c<='f') digit=c-'a'+10;
            else if (c>='A' && c<='F') digit=c-'A'+10;
            else break;
            if (++width>8) return false;
            value=(value<<4)|digit;
            ++cursor;
        }
        return width!=0;
    }
public:
    explicit ProfileRow(const char* line):cursor(line) {}
    template<class Row>
    bool decode(int categories,unsigned limit,unsigned base,int& kind,Row& output) {
        while (space()) ++cursor;
        if (*cursor<'0' || *cursor>'9') return false;
        int k=0;
        while (*cursor>='0' && *cursor<='9') {
            if (k>999) return false;
            k=k*10+(*cursor++-'0');
        }
        if (k>=categories) return false;
        Row staged;
        unsigned count=0;
        while (!end()) {
            if (!space()) return false;
            while (space()) ++cursor;
            if (end()) break;
            unsigned id=0,variant=base;
            if (++count>limit || !hex(id) || !id) return false;
            if (*cursor==':') {
                ++cursor;
                if (!hex(variant)) return false;
            }
            bool duplicate=false;
            for (const auto& old:staged) if (old.h==id) {
                if (old.v!=variant) return false;
                duplicate=true;
            }
            if (!duplicate) staged.push_back({id,variant});
        }
        while (*cursor=='\n' || *cursor=='\r') ++cursor;
        if (*cursor) return false;
        kind=k;
        output.swap(staged);
        return true;
    }
};
}

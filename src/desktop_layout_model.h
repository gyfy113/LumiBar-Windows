#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace desktop {
using std::wstring;
using std::to_wstring;
struct Screen {
    wstring identity, name;
    bool primary;
    int width, height, left, top, workWidth, workHeight, dpi;
};
struct Topology { wstring key, label; };
inline Topology fingerprint(const std::vector<Screen>& screens) {
    if (screens.empty()) return {};
    std::vector<std::pair<wstring,wstring>> parts;
    bool clone=false;
    std::map<std::pair<int,int>,int> origins;
    for (const auto& s:screens) {
        if (s.identity.empty() || s.width<=0 || s.height<=0 || s.workWidth<=0 ||
            s.workHeight<=0 || s.dpi<=0) return {};
        if (++origins[{s.left,s.top}]>1) clone=true;
        wstring key=to_wstring(s.identity.size())+L":"+s.identity;
        for (int n:{int(s.primary),s.width,s.height,s.left,s.top,s.workWidth,s.workHeight,s.dpi})
            key+=L","+to_wstring(n);
        parts.emplace_back(key,s.name+L" · "+to_wstring(s.width)+L"×"+to_wstring(s.height)
                          +L" · "+to_wstring((s.dpi*100+48)/96)+L"%");
    }
    std::sort(parts.begin(),parts.end());
    Topology result{L"v1",screens.size()==1?L"单屏":clone?L"复制":L"扩展"};
    for (auto& p:parts) {
        result.key+=L"|"+p.first;
        result.label+=L" · "+p.second;
    }
    return result;
}
struct Icon { wstring parsing, name; int x,y; };
struct Snapshot { wstring time; std::vector<Icon> icons; };
struct Profile {
    wstring label;
    Snapshot saved, previous, preRestore;
    void backup(const Snapshot& current) { preRestore=current; }
    void save(Snapshot next) { previous=std::move(saved); saved=std::move(next); }
};
struct Store { bool automatic=false; std::map<wstring,Profile> profiles; };
struct Move { size_t index; int x,y; };
enum class Result { Unknown, Arranged, NoUndo, Unchanged, Ready, NoMatch };
struct Plan { Result result; std::vector<Move> moves; };
inline Plan plan(const Profile* p,const Snapshot& current,bool arranged,bool undo=false) {
    if (arranged) return {Result::Arranged,{}};
    if (!p) return {Result::Unknown,{}};
    auto& target=undo?p->preRestore:p->saved;
    if (target.time.empty()) return {Result::NoUndo,{}};
    std::map<wstring,const Icon*> unique;
    for (auto& i:target.icons)
        if (!i.parsing.empty() && !unique.emplace(i.parsing,&i).second) unique[i.parsing]=nullptr;
    std::map<wstring,int> count;
    for (auto& i:current.icons) ++count[i.parsing];
    Plan out{Result::NoMatch,{}};
    for (size_t j=0;j<current.icons.size();++j) {
        auto& i=current.icons[j];
        auto t=unique.find(i.parsing);
        if (count[i.parsing]!=1 || t==unique.end() || !t->second) continue;
        auto& dest=*t->second;
        if (out.result==Result::NoMatch) out.result=Result::Unchanged;
        if (dest.x!=i.x || dest.y!=i.y) {
            out.moves.push_back({j,dest.x,dest.y});
            out.result=Result::Ready;
        }
    }
    return out;
}

enum class State { Idle, Waiting, Restore, Timeout };
struct Gate {
    uint64_t started=0, since=0, last=0;
    bool active=false;
    wstring key;
    void start(uint64_t now) {
        if (!active) started=now;
        active=true; key.clear();
    }
    State sample(uint64_t now,const wstring& readableKey) {
        if (!active) return State::Idle;
        if (now-started>=20000) { active=false; return State::Timeout; }
        if (key!=readableKey || now-last>1000) { key=readableKey; since=now; }
        last=now;
        if (key.empty() || now-since<2000) return State::Waiting;
        active=false;
        return State::Restore;
    }
};

inline wstring quote(const wstring& value) {
    wstring out=L"\"";
    for (wchar_t c:value) {
        if (c<32) {
            const wchar_t* hex=L"0123456789abcdef";
            out+=L"\\u00"; out+=hex[c>>4]; out+=hex[c&15];
        } else {
            if (c==L'"' || c==L'\\') out+=L'\\';
            out+=c;
        }
    }
    return out+L"\"";
}
inline wstring encode(const Snapshot& s) {
    wstring out=L"{\"time\":"+quote(s.time)+L",\"icons\":[";
    for (auto& i:s.icons) {
        if (out.back()!=L'[') out+=L',';
        out+=L"["+quote(i.parsing)+L","+quote(i.name)+L","+to_wstring(i.x)+L","+to_wstring(i.y)+L"]";
    }
    return out+L"]}";
}
inline wstring encode(const Store& db) {
    wstring out=L"{\"version\":1,\"automatic\":";
    out+=db.automatic?L"true":L"false";
    out+=L",\"profiles\":[";
    for (auto& [key,p]:db.profiles) {
        if (out.back()!=L'[') out+=L',';
        out+=L"{\"profileKey\":"+quote(key)+L",\"label\":"+quote(p.label)+L",\"saved\":"+encode(p.saved)
            +L",\"previous\":"+encode(p.previous)+L",\"preRestore\":"+encode(p.preRestore)+L"}";
    }
    return out+L"]}";
}
// Accept only our versioned, canonical format. Never overwrite an unknown schema.
class Reader {
    const wstring& text;
    size_t pos=0;
    bool take(const wchar_t* token) {
        if (text.compare(pos,wcslen(token),token)) return false;
        pos+=wcslen(token);
        return true;
    }
    bool string(wstring& s) {
        if (!take(L"\"")) return false;
        while (pos<text.size()) {
            wchar_t c=text[pos++];
            if (c==L'"') return true;
            if (c<32) return false;
            if (c==L'\\') {
                if (pos==text.size()) return false;
                c=text[pos++];
                if (c==L'u') {
                    if (!take(L"00") || pos+2>text.size()) return false;
                    c=0;
                    for (int n=0;n<2;++n) {
                        wchar_t h=text[pos++];
                        if (h>=L'0' && h<=L'9') c=c*16+h-L'0';
                        else if (h>=L'a' && h<=L'f') c=c*16+h-L'a'+10;
                        else return false;
                    }
                    if (!c || c>=32) return false;
                } else if (c!=L'\\' && c!=L'"') return false;
            }
            s+=c;
        }
        return false;
    }
    bool coordinate(int& n) {
        bool neg=take(L"-");
        size_t begin=pos;
        n=0;
        while (pos<text.size() && text[pos]>=L'0' && text[pos]<=L'9') {
            n=n*10+text[pos++]-L'0';
            if (n>1000000) return false;
        }
        if (neg) n=-n;
        return begin!=pos;
    }
    bool snapshot(Snapshot& s) {
        if (!take(L"{\"time\":") || !string(s.time) || !take(L",\"icons\":[")) return false;
        if (take(L"]}")) return s.time.empty();
        do {
            Icon i{};
            if (!take(L"[") || !string(i.parsing) || !take(L",") || !string(i.name) ||
                !take(L",") || !coordinate(i.x) || !take(L",") || !coordinate(i.y) || !take(L"]")) return false;
            s.icons.push_back(std::move(i));
        } while (take(L","));
        return !s.time.empty() && take(L"]}");
    }
public:
    explicit Reader(const wstring& s):text(s){}
    bool read(Store& db) {
        Store next;
        if (!take(L"{\"version\":1,\"automatic\":")) return false;
        next.automatic=take(L"true");
        if (!next.automatic && !take(L"false")) return false;
        if (!take(L",\"profiles\":[")) return false;
        if (!take(L"]}")) {
            do {
                Profile p;
                wstring key;
                if (!take(L"{\"profileKey\":") || !string(key) || key.empty() ||
                    !take(L",\"label\":") || !string(p.label) || !take(L",\"saved\":") ||
                    !snapshot(p.saved) || p.saved.time.empty() || !take(L",\"previous\":") ||
                    !snapshot(p.previous) || !take(L",\"preRestore\":") || !snapshot(p.preRestore) ||
                    !take(L"}") || !next.profiles.emplace(key,std::move(p)).second) return false;
            } while (take(L","));
            if (!take(L"]}")) return false;
        }
        if (pos!=text.size()) return false;
        db=std::move(next);
        return true;
    }
};
} // namespace desktop

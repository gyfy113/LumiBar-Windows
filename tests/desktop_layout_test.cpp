#include "../src/desktop_layout_model.h"
#include <cassert>
#include <iostream>
using namespace desktop;

static void topologyTests() {
    Screen a{L"panel-a",L"显示器甲",true,2560,1440,0,0,2560,1380,120};
    Screen b{L"panel-b",L"显示器乙",false,2560,1600,-2560,0,2560,1540,144};
    assert(fingerprint({}).key.empty());
    auto single=fingerprint({a});
    assert(single.label==L"单屏 · 显示器甲 · 2560×1440 · 125%");
    auto extended=fingerprint({a,b});
    assert(extended.key==fingerprint({b,a}).key);
    assert(extended.label==fingerprint({b,a}).label);
    assert(extended.key!=single.key && extended.label.find(L"扩展")==0);
    b.left=0;
    assert(fingerprint({a,b}).label.find(L"复制")==0);
    assert(extended.key!=fingerprint({a,b}).key);
    auto other=a;
    other.identity=b.identity;
    assert(single.key!=fingerprint({other}).key);
    other.identity.clear();
    assert(fingerprint({other}).key.empty());
    other=a; other.primary=false;
    assert(single.key!=fingerprint({other}).key);
    for (auto member:{&Screen::width,&Screen::height,&Screen::left,&Screen::top,
                      &Screen::workWidth,&Screen::workHeight,&Screen::dpi}) {
        other=a;
        ++(other.*member);
        assert(single.key!=fingerprint({other}).key);
    }
}

static void matchingTests() {
    Snapshot current{L"now",{{L"one",L"同名",1,2},{L"two",L"同名",3,4},
        {L"new",L"新增",4,5},{L"",L"空",0,0},{L"dup",L"重复",0,0},
        {L"dup",L"重复",1,1},{L"amb",L"歧义",2,3}}};
    Profile p;
    p.save({L"old",{{L"two",L"同名",3,4},{L"one",L"已改显示名",-1,2},
        {L"missing",L"缺失",1,1},{L"",L"空",5,6},{L"dup",L"重复",2,3},
        {L"amb",L"歧义",4,5},{L"amb",L"歧义",6,7}}});
    assert(plan(nullptr,current,false).result==Result::Unknown);
    assert(plan(&p,current,true).result==Result::Arranged);
    assert(plan(&p,current,false,true).result==Result::NoUndo);
    auto moves=plan(&p,current,false);
    assert(moves.result==Result::Ready && moves.moves.size()==1);
    assert(moves.moves[0].index==0 && moves.moves[0].x==-1 && moves.moves[0].y==2);
    p.backup(current);
    current.icons[0].x=-1;
    assert(plan(&p,current,false).result==Result::Unchanged);
    assert(plan(&p,current,false).moves.empty());
    auto undo=plan(&p,current,false,true);
    assert(undo.moves.size()==1 && undo.moves[0].x==1);
    assert(plan(&p,current,true,true).moves.empty());
    current.icons[1].y=9;
    assert(plan(&p,current,false).moves[0].index==1);
    current.icons.erase(current.icons.begin(),current.icons.begin()+2);
    assert(plan(&p,current,false).result==Result::NoMatch);
}

static void storeTests() {
    Store db,copy;
    assert(!db.automatic && Reader(encode(db)).read(copy));
    db.automatic=true;
    Profile& p=db.profiles[L"a"];
    p.label=L"屏幕甲";
    Snapshot s{L"first",{{L"虚构\\条目",L"引号\"\t\n",-12,999}}};
    p.save(s);
    p.backup(s);
    s.time=L"second"; p.save(s);
    s.time=L"third"; p.save(s);
    assert(p.previous.time==L"second" && p.saved.time==L"third" && p.preRestore.time==L"first");
    p.backup(s);
    db.profiles[L"b"].save(s);
    auto json=encode(db);
    assert(Reader(json).read(copy) && encode(copy)==json);
    assert(copy.profiles.at(L"a").preRestore.time==L"third" && copy.automatic);
    assert(copy.profiles.at(L"b").previous.icons.empty());
    for (auto bad:{json.substr(0,json.size()-1),json+L"!",wstring(L"{}"),
                  wstring(L"{\"version\":2,\"automatic\":true,\"profiles\":[]}")}) {
        assert(!Reader(bad).read(copy) && encode(copy)==json);
    }
    auto duplicate=json;
    duplicate.replace(duplicate.find(L"\"b\""),3,L"\"a\"");
    assert(!Reader(duplicate).read(copy));
}
static void timingTests() {
    Gate g;
    assert(g.sample(0,L"A")==State::Idle);
    g.start(0);
    for (int i=0;i<2000;i+=500) assert(g.sample(i,L"A")==State::Waiting);
    assert(g.sample(2000,L"A")==State::Restore);
    assert(g.sample(2500,L"A")==State::Idle);
    g.start(3000);
    uint64_t now=3000;
    for (auto k:{L"A",L"A",L"A",L"B",L"B",L"B",L"",L"B",L"B",L"B",L"B"}) {
        assert(g.sample(now,k)==State::Waiting);
        now+=500;
    }
    assert(g.sample(now,L"B")==State::Restore);
    g.start(10000);
    assert(g.sample(10000,L"A")==State::Waiting);
    assert(g.sample(14000,L"A")==State::Waiting);
    g.start(15000);
    assert(g.sample(29999,L"A")==State::Waiting);
    assert(g.sample(30000,L"A")==State::Timeout && !g.active);
    assert(g.sample(30500,L"A")==State::Idle);
}
int main() {
    topologyTests(); matchingTests(); storeTests(); timingTests();
    std::cout<<"Desktop layout tests passed\n";
}

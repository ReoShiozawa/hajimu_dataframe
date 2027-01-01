// Mutable bounded column store. Nothing here retains caller-owned Hajimu Values.
// Separate validity bits keep SQL NULL distinct from 0, false and the empty string.
#pragma once
#include <variant>
#include <locale>
namespace typed {
using Cell=variant<monostate,double,string,bool>;
constexpr size_t maxCells=1000000, maxText=16u<<20, page=4096, maxPairs=65536;
struct Column {
    string name,kind,unit;
    vector<unsigned char> valid, flags;
    vector<double> numbers;
    vector<string> strings;
    int changed=0;
    Column(string n,string t,string u):name(std::move(n)),kind(std::move(t)),unit(std::move(u)){}
    void reserve(size_t goal){
        if(goal<=valid.capacity()) return;
        // Geometric growth avoids copying every previous page when a CSV stream is appended.
        size_t cap=min(maxCells,max(goal,max(size_t(16),valid.capacity()*2)));
        if(kind=="number") numbers.reserve(cap);
        else if(kind=="bool") flags.reserve(cap);
        else strings.reserve(cap);
        valid.reserve(cap);
    }
    void put(size_t i,Cell& v,bool add=false){
        bool has=v.index()!=0;
        if(add) valid.push_back(has); else valid[i]=has;
        if(kind=="number"){
            auto x=has?get<double>(v):0.; if(add) numbers.push_back(x); else numbers[i]=x;
        }else if(kind=="bool"){
            bool x=has && get<bool>(v); if(add) flags.push_back(x); else flags[i]=x;
        }else{
            string x; if(has) x.swap(get<string>(v)); if(add) strings.push_back(std::move(x)); else strings[i].swap(x);
        }
    }
    Cell getCell(size_t i)const{
        if(!valid[i]) return {};
        if(kind=="number") return numbers[i];
        if(kind=="bool") return bool(flags[i]);
        return strings[i];
    }
    Cell parse(const Value& v)const{
        if(v.type==VALUE_NULL) return {};
        if(kind=="number") return num(v);
        if(kind=="string"){string s=str(v); check(s.size()<=maxText,"文字列が長すぎます"); return s;}
        check(v.type==VALUE_BOOL,"真偽値が必要です"); return bool(v.boolean);
    }
    Cell parseText(const string& s,const string& nullToken)const{
        if(s==nullToken) return {};
        if(kind=="string") return s;
        if(kind=="bool"){check(s=="true" || s=="false","真偽値はtrue/falseです");return s=="true";}
        istringstream in(s); in.imbue(locale::classic()); double v=0;
        check(bool(in>>noskipws>>v) && in.eof() && isfinite(v),"有限の十進数が必要です"); return v;
    }
};
static Value pack(const Cell& v){
    if(v.index()==1) return hajimu_number(get<double>(v));
    if(v.index()==2) return textValue(get<string>(v));
    if(v.index()==3) return hajimu_bool(get<bool>(v));
    return hajimu_null();
}
static size_t bytes(const Cell& v){return v.index()==2?get<string>(v).size():0;}
static void push(Value& a,Value v){hajimu_array_push(&a,v);}
struct Table {
    vector<Column> cols;
    size_t rows=0, text=0;
    int gen=0;
    Column& column(const Value& name){
        string n=str(name);
        for(auto& c:cols) if(n==c.name) return c;
        throw runtime_error("指定された列がありません");
    }
    void expect(const Value& g)const{check(integer(g)==gen && gen<INT32_MAX,"表の世代が違います");}
    // A batch is parsed independently. Reserve all destinations before changing length or contents.
    template<class Read> void add(size_t n,Read read){
        check(n<=page && (rows+n)*cols.size()<=maxCells,"表またはバッチの上限です");
        if(!n) return;
        size_t total=text;
        vector<vector<Cell>> batch(cols.size());
        for(size_t c=0;c<cols.size();++c) batch[c].reserve(n);
        for(size_t r=0;r<n;++r)for(size_t c=0;c<cols.size();++c){
            auto v=read(r,c); total+=bytes(v); check(total<=maxText,"文字列の合計上限です");
            batch[c].push_back(std::move(v));
        }
        for(auto& c:cols)c.reserve(rows+n);
        for(size_t c=0;c<cols.size();++c){
            for(auto& v:batch[c]) cols[c].put(0,v,true);
            cols[c].changed=gen+1;
        }
        text=total; rows+=n; ++gen;
    }
};
static thread_local Handles<Table> tables;
static Value create(int,Args a){
    int n=len(a[0]); check(n>=1 && n<=64 && tables.objects.size()<16,"表または列の上限です");
    Table t; set<string> names;
    for(int i=0;i<n;++i){
        const auto& s=at(a[0],i); check(len(s)==3,"列定義は[名前,型,単位]です");
        string name=str(at(s,0)),kind=str(at(s,1)),unit=str(at(s,2));
        check(!name.empty() && name.size()<=256 && unit.size()<=64 && names.insert(name).second,"列名/単位が不正です");
        check(kind=="string" || kind=="bool" || kind=="number","未対応の列型です");
        t.cols.emplace_back(name,kind,unit);
    }
    return tables.add(std::move(t));
}
static Value info(int,Args a){
    auto& t=tables.get(a[0]); auto out=hajimu_array(),schema=hajimu_array();
    push(out,hajimu_number(t.gen));push(out,hajimu_number(t.rows));
    for(auto& c:t.cols){auto s=hajimu_array(); for(auto* k:{&c.name,&c.kind,&c.unit})push(s,textValue(*k));
        push(s,hajimu_number(c.changed));push(schema,s);}
    push(out,schema);return out;
}
static Value append(int,Args a){
    auto& t=tables.get(a[0]);t.expect(a[1]);
    t.add(len(a[2]),[&](size_t r,size_t c){
        const auto& row=at(a[2],int(r));check(size_t(len(row))==t.cols.size(),"行幅が違います");
        return t.cols[c].parse(at(row,int(c)));
    });return hajimu_number(t.gen);
}
static Value ingest(int,Args a){
    auto& t=tables.get(a[0]); t.expect(a[1]);
    auto& rd=*readers.get(a[2]); int limit=integer(a[3],1,page);string nullToken=str(a[4]);
    check(!rd.failed && !nullToken.empty() && nullToken.size()<=64,"読込状態/欠損記号が不正です");
    check(rd.header.size()==t.cols.size(),"見出しの幅が違います");
    for(size_t i=0;i<t.cols.size();++i)check(rd.header[i]==t.cols[i].name,"見出しの順序が違います");
    // On a parse failure the file cursor cannot be replayed safely. Close and reopen it.
    rd.failed=true;size_t count=0,size=0;vector<vector<string>> batch;
    for(int i=0;i<limit;++i){vector<string> row;if(!rd.next(row,size,count)) break;
        check(row.size()==t.cols.size(),"行幅が違います");batch.push_back(std::move(row));}
    t.add(batch.size(),[&](size_t r,size_t c){return t.cols[c].parseText(batch[r][c],nullToken);});
    rd.failed=false; auto out=hajimu_array();push(out,hajimu_number(t.gen));push(out,hajimu_number(batch.size()));return out;
}
static Value patch(int,Args a){
    auto& t=tables.get(a[0]);t.expect(a[1]);auto& c=t.column(a[2]);int n=len(a[3]);check(n<=int(page),"差分が大きすぎます");
    size_t plus=0,minus=0;set<int> ids;vector<pair<int,Cell>> edits;
    for(int k=0;k<n;++k){
        auto& e=at(a[3],k);check(len(e)==2,"差分は[行番号,値]です");
        int i=integer(at(e,0),0,int(t.rows)-1);check(ids.insert(i).second,"行番号が重複しています");
        Cell v=c.parse(at(e,1));plus+=bytes(v);check(plus<=maxText,"文字列の合計上限です");
        if(c.kind=="string")minus+=c.strings[i].size();
        edits.emplace_back(i,std::move(v));
    }
    check(t.text-minus+plus<=maxText,"文字列の合計上限です");
    if(n){for(auto& e:edits)c.put(e.first,e.second);t.text=t.text-minus+plus;c.changed=++t.gen;}
    return hajimu_number(t.gen);
}
static Value range(int,Args a){
    auto& t=tables.get(a[0]);check(integer(a[1])==t.gen,"表の世代が違います");auto& c=t.column(a[2]);
    size_t start=integer(a[3],0,int(t.rows)),n=integer(a[4],0,page);check(n<=t.rows-start,"終端を超えています");
    auto out=hajimu_array();for(size_t i=start;i<start+n;++i)push(out,pack(c.getCell(i)));return out;
}
static Value join(int,Args a){
    auto& left=tables.get(a[0]);auto& right=tables.get(a[2]);auto& l=left.column(a[1]);auto& r=right.column(a[3]);
    check(l.kind==r.kind && l.unit==r.unit,"キーの型または単位が違います");
    string mode=str(a[4]);check(mode=="left" || mode=="inner","結合はinner/leftです");
    map<Cell,vector<size_t>> index;for(size_t j=0;j<right.rows;++j)if(r.valid[j])index[r.getCell(j)].push_back(j);
    vector<pair<int,int>> pairs;
    for(size_t i=0;i<left.rows;++i){
        auto it=l.valid[i]?index.find(l.getCell(i)):index.end();
        if(it!=index.end()){check(pairs.size()+it->second.size()<=maxPairs,"結合結果の上限です");
            for(auto j:it->second)pairs.emplace_back(i,j);}
        else if(mode=="left"){check(pairs.size()<maxPairs,"結合結果の上限です");pairs.emplace_back(i,-1);}
    }
    auto out=hajimu_array();for(auto [i,j]:pairs){auto p=hajimu_array();push(p,hajimu_number(i));
        push(p,j<0?hajimu_null():hajimu_number(j));push(out,p);}return out;
}
static Value group(int,Args a){
    auto& t=tables.get(a[0]);auto& k=t.column(a[1]);auto& v=t.column(a[2]);check(v.kind=="number","集計には数値列が必要です");
    struct Bucket{Cell key;size_t valid=0,missing=0;double sum=0;};map<Cell,size_t> which;vector<Bucket> groups;
    for(size_t i=0;i<t.rows;++i){auto key=k.getCell(i);auto result=which.emplace(key,groups.size());
        if(result.second){check(groups.size()<maxPairs,"分類数の上限です");groups.push_back({std::move(key)});}
        auto& g=groups[result.first->second];if(!v.valid[i]){++g.missing;continue;}
        ++g.valid;g.sum+=v.numbers[i];check(isfinite(g.sum),"合計が有限範囲外です");}
    auto out=hajimu_array();for(auto& g:groups){auto b=hajimu_array();push(b,pack(g.key));push(b,hajimu_number(g.valid));
        push(b,hajimu_number(g.missing));push(b,g.valid?hajimu_number(g.sum):hajimu_null());push(out,b);}return out;
}
static Value close(int,Args a){return tables.close(a[0]);}
}

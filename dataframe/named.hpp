// Named operations explicitly consume a header; legacy operations never guess.
struct Frame {
    const Value& table;
    vector<string> names;
    map<string,int> index;
    explicit Frame(const Value& t):table(t){
        int w=width(t);
        check(w>0 && len(t)<=1000000/w,"見出しが必要です (最大100万セル)");
        validateCells(t);
        for(int j=0;j<w;j++){
            auto name=str(cell(0,j));
            check(!name.empty() && index.emplace(name,j).second,"空または重複した列名です");
            names.push_back(name);
        }
    }
    const Value& cell(int i,int j)const{return at(at(table,i),j);}
    int resolve(const Value& name)const{
        auto it=index.find(str(name));
        check(it!=index.end(),"列名が見つかりません");
        return it->second;
    }
    vector<int> columns(const Value& list)const{
        vector<int> cols;
        set<int> seen;
        for(int i=0;i<len(list);i++){
            int j=resolve(at(list,i));
            check(seen.insert(j).second,"列が重複しています");
            cols.push_back(j);
        }
        return cols;
    }
};
static Value strings(const vector<string>& names){
    auto out=hajimu_array();
    for(auto& name:names) hajimu_array_push(&out,textValue(name));
    return out;
}
static string typeName(const Value& v){
    return v.type==VALUE_NULL?"null":v.type==VALUE_STRING?"string":
           v.type==VALUE_BOOL?"bool":"number";
}
template<bool inferDates> static Value schema(int,Args a){
    Frame f(a[0]);
    auto out=hajimu_array();
    for(int j=0;j<int(f.names.size());j++){
        string type="null";
        int missing=0;
        for(int i=1;i<len(a[0]);i++){
            auto& cell=f.cell(i,j);
            auto t=typeName(cell);
            if constexpr(inferDates){
                Date date;
                if(t=="string" && Date::parse(str(cell),date)) t="date";
            }
            if(t=="null") missing++;
            else if(type=="null") type=t;
            else if(type!=t) type="mixed";
        }
        auto row=strings({f.names[j],type});
        hajimu_array_push(&row,hajimu_number(missing));
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value namesOf(int,Args a){return strings(Frame(a[0]).names);}
static Value namedColumn(int,Args a){
    Frame f(a[0]);
    int j=f.resolve(a[1]);
    auto out=hajimu_array();
    for(int i=1;i<len(a[0]);i++) hajimu_array_push(&out,copyCell(f.cell(i,j)));
    return out;
}
template<bool header> static Value selectNames(int,Args a){
    Frame f(a[0]);
    auto cols=f.columns(a[1]);
    check(!cols.empty(),"列を指定してください");
    auto out=hajimu_array();
    for(int i=header?0:1;i<len(a[0]);i++){
        auto row=hajimu_array();
        for(int j:cols) hajimu_array_push(&row,copyCell(f.cell(i,j)));
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value castColumn(int,Args a){
    Frame f(a[0]);
    int col=f.resolve(a[1]);
    string type=str(a[2]);
    if(type=="日付") type="date";
    check(type=="number" || type=="bool" || type=="string" || type=="date","未知の型です");
    vector<double> values(len(a[0]));
    for(int i=1;i<len(a[0]);i++){
        auto& v=f.cell(i,col);
        if(v.type==VALUE_NULL) continue;
        if(type=="number") values[i]=asNumber(v);
        if(type=="date") values[i]=Date::from(v).serial();
        if(type=="bool"){
            auto s=scalar(v);
            check(s=="true" || s=="false" || s=="1" || s=="0" || s=="真" || s=="偽","真偽値が不正です");
            values[i]=s=="true" || s=="1" || s=="真";
        }
    }
    auto out=hajimu_array();
    for(int i=0;i<len(a[0]);i++){
        auto row=hajimu_array();
        for(int j=0;j<int(f.names.size());j++){
            auto& v=f.cell(i,j);
            Value x=(!i || j!=col || v.type==VALUE_NULL)?copyCell(v):
                type=="date"?textValue(Date::fromDays(int(values[i])).iso()):
                type=="number"?hajimu_number(values[i]):type=="bool"?hajimu_bool(values[i]):textValue(scalar(v));
            hajimu_array_push(&row,x);
        }
        hajimu_array_push(&out,row);
    }
    return out;
}
struct Summary {
    int count=0;
    double sum=0,lo=0,hi=0;
    void add(const Value& v,const string& op){
        if(v.type==VALUE_NULL) return;
        if(op!="count"){
            double x=num(v);
            lo=count?min(lo,x):x;
            hi=count?max(hi,x):x;
            if(op=="sum" || op=="mean"){
                sum+=x;
                check(isfinite(sum),"合計が範囲外です");
            }
        }
        count++;
    }
    Value result(const string& op)const{
        if(op=="count") return hajimu_number(count);
        if(!count) return hajimu_null();
        return hajimu_number(op=="sum"?sum:op=="mean"?sum/count:op=="min"?lo:hi);
    }
};
static Value aggregate(int,Args a){
    Frame f(a[0]);
    auto keys=f.columns(a[1]);
    vector<string> header,ops;
    vector<int> cols;
    for(int j:keys) header.push_back(f.names[j]);
    set<string> used(header.begin(),header.end());
    check(len(a[2])>0 && keys.size()+len(a[2])<=1000000,"集計指定が不正です");
    for(int j=0;j<len(a[2]);j++){
        auto& spec=at(a[2],j);
        check(len(spec)==3,"[列名,演算,出力名]が必要です");
        cols.push_back(f.resolve(at(spec,0)));
        string op=str(at(spec,1)),name=str(at(spec,2));
        check(op=="sum" || op=="mean" || op=="count" || op=="min" || op=="max","未知の集計です");
        check(!name.empty() && used.insert(name).second,"出力列名が不正です");
        header.push_back(name);
        ops.push_back(op);
    }
    struct Group {int first; vector<Summary> stats;};
    map<vector<Key>,size_t> ids;
    vector<Group> groups;
    for(int i=1;i<len(a[0]);i++){
        vector<Key> key;
        for(int j:keys) key.push_back(keyOf(f.cell(i,j)));
        auto entry=ids.emplace(std::move(key),groups.size());
        if(entry.second){
            check(groups.size()+2<=1000000/header.size(),"集計結果が100万セルを超えます");
            groups.push_back({i,vector<Summary>(ops.size())});
        }
        auto& g=groups[entry.first->second];
        for(size_t j=0;j<ops.size();j++) g.stats[j].add(f.cell(i,cols[j]),ops[j]);
    }
    auto out=hajimu_array();
    hajimu_array_push(&out,strings(header));
    for(auto& g:groups){
        auto row=hajimu_array();
        for(int j:keys) hajimu_array_push(&row,copyCell(f.cell(g.first,j)));
        for(size_t j=0;j<ops.size();j++) hajimu_array_push(&row,g.stats[j].result(ops[j]));
        hajimu_array_push(&out,row);
    }
    return out;
}

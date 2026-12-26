#define PACKAGE_VERSION "0.3.2"
#include "common.hpp"
#include "output.hpp"
#include <numeric>
#include <set>
// 列は0始まり。行ごとに列数が異なる入力は受け付けない。
static int width(const Value& table){
    int n=len(table);
    int w=n?len(at(table,0)):0;
    for(int i=1;i<n;i++) check(len(at(table,i))==w,"列数が一致しません");
    return w;
}
static Value copyCell(const Value& v){
    if(v.type==VALUE_STRING) return textValue(str(v));
    if(v.type==VALUE_BOOL) return hajimu_bool(v.boolean);
    if(v.type==VALUE_NULL) return hajimu_null();
    return hajimu_number(num(v));
}
static Value column(int,Args a){
    int j=integer(a[1],0,width(a[0])-1);
    vector<const Value*> cells;
    for(int i=0;i<len(a[0]);i++){
        auto& v=at(at(a[0],i),j);
        scalar(v);
        cells.push_back(&v);
    }
    auto result=hajimu_array();
    for(auto v:cells) hajimu_array_push(&result,copyCell(*v));
    return result;
}
static Value groupSum(int,Args a){
    int end=width(a[0])-1;
    int key=integer(a[1],0,end),col=integer(a[2],0,end);
    map<string,double> groups;
    for(int i=0;i<len(a[0]);i++){
        auto& row=at(a[0],i);
        double& sum=groups[str(at(row,key))];
        sum+=num(at(row,col));
        check(isfinite(sum),"合計が範囲外です");
    }
    auto result=hajimu_array();
    for(auto& [k,sum]:groups){
        auto row=hajimu_array();
        hajimu_array_push(&row,textValue(k));
        hajimu_array_push(&row,hajimu_number(sum));
        hajimu_array_push(&result,row);
    }
    return result;
}

// 変換エラーが起きた場合に返却用配列を作りかけのまま残さない。
static double asNumber(const Value& v){
    if(v.type==VALUE_NUMBER) return num(v);
    istringstream input(str(v));
    input.imbue(locale::classic());
    double value;
    check(bool(input>>value) && isfinite(value),"数値に変換できません");
    input>>ws;
    check(input.eof(),"数値以外の文字が含まれます");
    return value;
}
static int compare(const Value& a,const Value& b){
    check(a.type==b.type,"比較対象の型を揃えてください");
    if(a.type==VALUE_NUMBER) return (num(a)>num(b))-(num(a)<num(b));
    return scalar(a).compare(scalar(b));
}
enum Action {Select,Filter,Sort,Numeric};
template<Action mode> static Value transformTable(int,Args a){
    auto& table=a[0];
    int w=width(table),n=len(table);
    vector<int> cols,rows;
    int key=-1;
    if(mode==Select){
        for(int i=0;i<len(a[1]);i++) cols.push_back(integer(at(a[1],i),0,w-1));
        check(!cols.empty() && cols.size()*n<=1000000,"選択する列数を確認してください");
    } else {
        key=integer(a[1],0,w-1);
        for(int j=0;j<w;j++) cols.push_back(j);
    }
    string op;
    if(mode==Filter){
        op=str(a[2]);
        check(op=="==" || op=="!=" || op==">" || op=="<" || op==">=" || op=="<=","比較記号が不正です");
    }
    vector<double> converted;
    for(int i=0;i<n;i++){
        auto& row=at(table,i);
        if(mode==Filter){
            int cmp=compare(at(row,key),a[3]);
            bool keep=op=="=="?cmp==0:op=="!="?cmp!=0:op==">"?cmp>0:
                      op=="<"?cmp<0:op==">="?cmp>=0:cmp<=0;
            if(!keep) continue;
        }
        if(mode==Numeric) converted.push_back(asNumber(at(row,key)));
        for(int j:cols) scalar(at(row,j));
        rows.push_back(i);
    }
    if(mode==Sort){
        check(a[2].type==VALUE_BOOL,"降順フラグは真偽値です");
        stable_sort(rows.begin(),rows.end(),[&](int i,int j){
            int cmp=compare(at(at(table,i),key),at(at(table,j),key));
            return a[2].boolean?cmp>0:cmp<0;
        });
    }
    auto result=hajimu_array();
    for(int i:rows){
        auto row=hajimu_array();
        for(int j:cols)
            hajimu_array_push(&row,mode==Numeric && j==key?hajimu_number(converted[i]):copyCell(at(at(table,i),j)));
        hajimu_array_push(&result,row);
    }
    return result;
}
static Value describe(int,Args a){
    int j=integer(a[1],0,width(a[0])-1),n=len(a[0]);
    double lo=num(at(at(a[0],0),j)),hi=lo,sum=0;
    for(int i=0;i<n;i++){
        double x=num(at(at(a[0],i),j));
        lo=min(lo,x);hi=max(hi,x);sum+=x;
    }
    check(isfinite(sum),"合計が範囲外です");
    auto out=hajimu_array();
    for(double x:{double(n),sum,sum/n,lo,hi}) hajimu_array_push(&out,hajimu_number(x));
    return out;
}
// 読み書きで同じ上限・文字コードを保証し、保存できたCSVを再読込可能にする。
static constexpr size_t csvMaxBytes=32u*1024*1024, csvMaxCells=1000000;

static bool isUtf8(const string& s){
    for(size_t i=0;i<s.size();){
        const unsigned char lead=s[i++];
        if(lead<0x80) continue;
        size_t extra=lead>=0xc2 && lead<=0xdf ? 1 : lead>=0xe0 && lead<=0xef ? 2 :
                     lead>=0xf0 && lead<=0xf4 ? 3 : 0;
        if(!extra || extra>s.size()-i) return false;
        const unsigned char second=s[i];
        if((lead==0xe0 && second<0xa0) || (lead==0xed && second>0x9f) ||
           (lead==0xf0 && second<0x90) || (lead==0xf4 && second>0x8f)) return false;
        for(size_t j=0;j<extra;j++) if((static_cast<unsigned char>(s[i++])&0xc0)!=0x80) return false;
    }
    return true;
}
static Value writeCsv(int,Args a){
    int w=width(a[0]);
    size_t rows=len(a[0]), bytes=0;
    check(!rows || w>0,"0列の行はCSVで表現できません");
    check(!w || rows<=csvMaxCells/size_t(w),"100万セルを超えています");
    Output file(str(a[1]));
    for(int i=0;i<len(a[0]);i++){
        string line;
        auto put=[&](char c){
            if(line.size()>=csvMaxBytes-bytes) throw runtime_error("CSVは32MiB以下です");
            line+=c;
        };
        for(int j=0;j<w;j++){
            if(j) put(',');
            put('"');
            string value=scalar(at(at(a[0],i),j));
            check(isUtf8(value),"CSVはUTF-8で指定してください");
            for(char c:value){
                if(c=='"') put('"');
                put(c);
            }
            put('"');
        }
        put('\r'); put('\n');
        bytes+=line.size();
        file.append(line.data(),line.size());
    }
    return file.finish();
}
static Value readCsv(int,Args a){
    ifstream input(fs::u8path(str(a[0])),ios::binary|ios::ate);
    auto size=input.tellg();
    check(size>=0 && size<=std::streamoff(csvMaxBytes),"CSVは32MiB以下です");
    string data(size,'\0');
    check(bool(input.seekg(0).read(data.data(),size)) && data.find('\0')==string::npos,"CSV読込失敗");
    check(isUtf8(data),"CSVはUTF-8で指定してください");
    if(data.compare(0,3,"\xef\xbb\xbf")==0) data.erase(0,3);
    vector<vector<string>> rows;
    vector<string> row;
    string cell;
    bool quoted=false,closed=false;
    size_t count=0;
    // 引用中の改行はセルの一部。末尾の空フィールドも保持する。
    for(size_t i=0;i<=data.size();i++){
        bool eof=i==data.size();
        char c=eof?'\n':data[i];
        if(quoted){
            check(!eof,"引用符が閉じていません");
            if(c!='"') cell+=c;
            else if(data[i+1]=='"'){cell+='"';i++;}
            else {quoted=false;closed=true;}
        } else if(c==',' || c=='\r' || c=='\n'){
            if(eof && row.empty() && cell.empty() && !closed) break;
            check(++count<=csvMaxCells,"100万セルを超えています");
            row.push_back(std::move(cell));
            cell.clear();closed=false;
            if(c!=','){
                check(rows.empty() || rows.front().size()==row.size(),"列数が一致しません");
                rows.push_back(std::move(row));row.clear();
                if(c=='\r' && data[i+1]=='\n') i++;
            }
        } else {
            check(!closed,"閉じ引用符の後に不正な文字があります");
            if(c=='"'){check(cell.empty(),"不正な引用符です");quoted=true;}
            else cell+=c;
        }
    }
    auto out=hajimu_array();
    for(auto& record:rows){
        auto values=hajimu_array();
        for(auto& field:record) hajimu_array_push(&values,textValue(field));
        hajimu_array_push(&out,values);
    }
    return out;
}
static void validateCells(const Value& t){
    for(int i=0;i<len(t);i++){
        auto& row=at(t,i);
        for(int j=0;j<len(row);j++) scalar(at(row,j));
    }
}
template<bool drop> static Value missing(int,Args a){
    int w=width(a[0]),col=integer(a[1],0,w-1);
    validateCells(a[0]);
    if(!drop) scalar(a[2]);
    auto out=hajimu_array();
    for(int i=0;i<len(a[0]);i++){
        auto& src=at(a[0],i);
        auto& v=at(src,col);
        bool empty=v.type==VALUE_NULL || (v.type==VALUE_STRING && !v.string.byte_length);
        if(drop && empty) continue;
        auto row=hajimu_array();
        for(int j=0;j<w;j++)
            hajimu_array_push(&row,copyCell(empty && j==col?a[2]:at(src,j)));
        hajimu_array_push(&out,row);
    }
    return out;
}
// 型を含めて照合し、NULL同士は一致させない。左右の入力順を保つ。
using Key=pair<int,string>;
static Key keyOf(const Value& v){
    return {int(v.type),v.type==VALUE_NUMBER && v.number==0?"0":scalar(v)};
}
template<bool left> static Value joinTables(int,Args a){
    int lw=width(a[0]),rw=width(a[1]);
    int lk=integer(a[2],0,lw-1),rk=integer(a[3],0,rw-1);
    validateCells(a[0]);validateCells(a[1]);
    map<Key,vector<int>> index;
    for(int j=0;j<len(a[1]);j++){
        auto& k=at(at(a[1],j),rk);
        if(k.type!=VALUE_NULL) index[keyOf(k)].push_back(j);
    }
    vector<pair<int,int>> matches;
    size_t limit=1000000/(size_t(lw)+rw-1);
    for(int i=0;i<len(a[0]);i++){
        auto it=index.find(keyOf(at(at(a[0],i),lk)));
        if(it!=index.end()){
            check(matches.size()+it->second.size()<=limit,"結合結果が100万セルを超えます");
            for(int j:it->second) matches.emplace_back(i,j);
        }else if(left){
            check(matches.size()<limit,"結合結果が100万セルを超えます");
            matches.emplace_back(i,-1);
        }
    }
    auto out=hajimu_array();
    for(auto [i,j]:matches){
        auto row=hajimu_array();
        for(int c=0;c<lw;c++) hajimu_array_push(&row,copyCell(at(at(a[0],i),c)));
        for(int c=0;c<rw;c++) if(c!=rk)
            hajimu_array_push(&row,j<0?hajimu_null():copyCell(at(at(a[1],j),c)));
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value pivot(int,Args a){
    int last=width(a[0])-1;
    int r=integer(a[1],0,last),c=integer(a[2],0,last),v=integer(a[3],0,last);
    map<string,map<string,double>> sums;
    set<string> labels;
    for(int i=0;i<len(a[0]);i++){
        auto& row=at(a[0],i);
        auto label=str(at(row,c));
        labels.insert(label);
        double& x=sums[str(at(row,r))][label];
        x+=num(at(row,v));
        check(isfinite(x),"合計が範囲外です");
        check((labels.size()+1)*(sums.size()+1)<=1000000,"集計が100万セルを超えます");
    }
    auto out=hajimu_array(),header=hajimu_array();
    hajimu_array_push(&header,textValue(""));
    for(auto& label:labels) hajimu_array_push(&header,textValue(label));
    hajimu_array_push(&out,header);
    for(auto& [name,group]:sums){
        auto row=hajimu_array();
        hajimu_array_push(&row,textValue(name));
        for(auto& label:labels){
            auto it=group.find(label);
            hajimu_array_push(&row,it==group.end()?hajimu_null():hajimu_number(it->second));
        }
        hajimu_array_push(&out,row);
    }
    return out;
}
PLUGIN("hajimu_dataframe",API("内部結合","inner_join",joinTables<false>,4),
       API("左結合","left_join",joinTables<true>,4),API("ピボット","pivot_sum",pivot,4),
       API("欠損補完","fill_missing",missing<false>,3),API("欠損除去","drop_missing",missing<true>,2),
       API("列","column",column,2),API("分類合計","group_sum",groupSum,3),
       API("列選択","select",transformTable<Select>,2),API("抽出","filter",transformTable<Filter>,4),
       API("並替","sort",transformTable<Sort>,3),API("数値化","numeric",transformTable<Numeric>,2),
       API("統計","describe",describe,2),API("CSV読込","read_csv",readCsv,1),API("CSV保存","write_csv",writeCsv,2))

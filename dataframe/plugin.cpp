#define PACKAGE_VERSION "0.5.0"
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
static string comparisonOp(const Value& value){
    auto op=str(value);
    check(op=="==" || op=="!=" || op==">" || op=="<" || op==">=" || op=="<=","比較記号が不正です");
    return op;
}
static bool matches(int cmp,const string& op){
    return op=="=="?cmp==0:op=="!="?cmp!=0:op==">"?cmp>0:
           op=="<"?cmp<0:op==">="?cmp>=0:cmp<=0;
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
    if(mode==Filter) op=comparisonOp(a[2]);
    vector<double> converted;
    for(int i=0;i<n;i++){
        auto& row=at(table,i);
        if(mode==Filter){
            int cmp=compare(at(row,key),a[3]);
            if(!matches(cmp,op)) continue;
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
template<bool spreadsheet=false> static Value writeCsv(int,Args a){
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
            const auto& cell=at(at(a[0],i),j);
            string value=scalar(cell);
            check(isUtf8(value),"CSVはUTF-8で指定してください");
            // 表計算向けの別出力。接頭辞のブラックリストに頼らず、文字列だけを全て文字扱いにする。
            if(spreadsheet && cell.type==VALUE_STRING && !value.empty()) put(char(39));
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
#include "csv.hpp"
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
#include "dates.hpp"
#include "named.hpp"
#include "operations.hpp"
#include "calendar.hpp"
#include "sqlite.hpp"
#include "typed.hpp"
PLUGIN("hajimu_dataframe",
       API("区切り表を開く","open_delimited",openCsv,2),
       API("型列を作成","typed_create",typed::create,1),API("型列表情報","typed_info",typed::info,1),
       API("型列追加","typed_append",typed::append,3),API("型列分割取込","typed_ingest",typed::ingest,5),
       API("型列差分更新","typed_patch",typed::patch,4),API("型列範囲","typed_range",typed::range,5),
       API("型列安定結合","typed_join_pairs",typed::join,5),API("型列分類集計","typed_group_sum",typed::group,3),
       API("型列を閉じる","typed_close",typed::close,1),
       API("結果表","from_query",fromQuery,1),API("計算列","compute_column",computeColumn,5),
       API("名前抽出","filter_named",filterNamed,4),
       API("CSV開く","open_csv",openCsv,1),API("CSV分割読込","read_csv_chunk",readChunk,2),
       API("CSV閉じる","close_csv",closeCsv,1),
       API("列名","columns",namesOf,1),API("型情報","schema",schema<false>,1),
       API("日付型情報","date_schema",schema<true>,1),
       API("日付要素","date_part",calendarColumn<0>,4),
       API("日付加算","date_add",calendarColumn<1>,4),
       API("日付差","date_diff",calendarColumn<2>,4),
       API("名前列","named_column",namedColumn,2),API("名前選択","select_names",selectNames<true>,2),
       API("行列化","to_matrix",selectNames<false>,2),API("型変換","cast",castColumn,3),
       API("集計","aggregate",aggregate,3),API("SQLite保存","write_sqlite",writeSqlite,3),
       API("SQLite読込","read_sqlite",readSqlite,2),
       API("内部結合","inner_join",joinTables<false>,4),
       API("左結合","left_join",joinTables<true>,4),API("ピボット","pivot_sum",pivot,4),
       API("欠損補完","fill_missing",missing<false>,3),API("欠損除去","drop_missing",missing<true>,2),
       API("列","column",column,2),API("分類合計","group_sum",groupSum,3),
       API("列選択","select",transformTable<Select>,2),API("抽出","filter",transformTable<Filter>,4),
       API("並替","sort",transformTable<Sort>,3),API("数値化","numeric",transformTable<Numeric>,2),
       API("統計","describe",describe,2),API("CSV読込","read_csv",readCsv,1),API("CSV保存","write_csv",writeCsv<false>,2),
       API("表計算用CSV","write_csv_spreadsheet",writeCsv<true>,2))

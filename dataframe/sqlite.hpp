#include <sqlite3.h>
using Database=unique_ptr<sqlite3,decltype(&sqlite3_close)>;
using Statement=unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
static Database openDb(const Value& path,int flags){
    string file=str(path);
    check(!file.empty(),"DBパスが必要です");
    sqlite3* raw=nullptr;
    int rc=sqlite3_open_v2(file.c_str(),&raw,flags,nullptr);
    Database db(raw,sqlite3_close);
    check(rc==SQLITE_OK,"SQLiteを開けません");
    sqlite3_limit(raw,SQLITE_LIMIT_LENGTH,32*1024*1024);
    return db;
}
static Statement prepare(sqlite3* db,const string& sql){
    sqlite3_stmt* raw=nullptr;
    int rc=sqlite3_prepare_v2(db,sql.c_str(),-1,&raw,nullptr);
    Statement stmt(raw,sqlite3_finalize);
    check(rc==SQLITE_OK && raw,sqlite3_errmsg(db));
    return stmt;
}
static string identifier(const string& name){
    check(!name.empty() && isUtf8(name),"SQL名が不正です");
    string out="\"";
    for(char c:name){out+=c;if(c=='"') out+=c;}
    return out+'"';
}
static Value writeSqlite(int,Args a){
    Frame f(a[0]);
    string name=identifier(str(a[2])),ddl="CREATE TABLE "+name+"(",insert="INSERT INTO "+name+" VALUES(";
    for(int j=0;j<int(f.names.size());j++){
        string type;
        for(int i=1;i<len(a[0]);i++){
            auto& v=f.cell(i,j);
            if(v.type==VALUE_NULL) continue;
            check(type.empty() || type==typeName(v),"混在型は変換してください");
            type=typeName(v);
        }
        if(j){ddl+=",";insert+=",";}
        ddl+=identifier(f.names[j]);
        ddl+=type=="bool"?" BOOLEAN":type=="number"?" REAL":type=="string"?" TEXT":"";
        insert+="?";
    }
    auto db=openDb(a[1],SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE);
    auto exec=[&](const string& sql){
        int rc=sqlite3_exec(db.get(),sql.c_str(),nullptr,nullptr,nullptr);
        check(rc==SQLITE_OK,sqlite3_errmsg(db.get()));
    };
    // Closing the connection rolls back any uncommitted DDL and rows.
    exec("BEGIN IMMEDIATE");
    exec(ddl+")");
    auto stmt=prepare(db.get(),insert+")");
    auto s=stmt.get();
    for(int i=1;i<len(a[0]);i++){
        for(int j=0;j<int(f.names.size());j++){
            auto& v=f.cell(i,j);
            if(v.type==VALUE_STRING) check(isUtf8(str(v)),"UTF-8が必要です");
            int rc=v.type==VALUE_NULL?sqlite3_bind_null(s,j+1):
                   v.type==VALUE_BOOL?sqlite3_bind_int(s,j+1,v.boolean):
                   v.type==VALUE_NUMBER?sqlite3_bind_double(s,j+1,v.number):
                   sqlite3_bind_text(s,j+1,v.string.data,v.string.byte_length,SQLITE_TRANSIENT);
            check(rc==SQLITE_OK,"SQLite bind error");
        }
        check(sqlite3_step(s)==SQLITE_DONE,"SQLite insert error");
        sqlite3_reset(s);
    }
    exec("COMMIT");
    return hajimu_bool(true);
}
static Value readSqlite(int,Args a){
    auto db=openDb(a[0],SQLITE_OPEN_READONLY);
    auto stmt=prepare(db.get(),"SELECT * FROM "+identifier(str(a[1])));
    auto s=stmt.get();
    int w=sqlite3_column_count(s);
    vector<string> names;
    vector<bool> boolean;
    for(int j=0;j<w;j++){
        auto name=sqlite3_column_name(s,j),type=sqlite3_column_decltype(s,j);
        check(name && *name && isUtf8(name),"列名が不正です");
        names.emplace_back(name);
        boolean.push_back(type && sqlite3_stricmp(type,"BOOLEAN")==0);
    }
    struct Cell {int kind; double number; string text;};
    vector<Cell> cells;
    size_t bytes=0;
    int rc;
    while((rc=sqlite3_step(s))==SQLITE_ROW){
        check(cells.size()+2*w<=1000000,"100万セルを超えます");
        for(int j=0;j<w;j++){
            int kind=sqlite3_column_type(s,j);
            Cell c{kind,0,{}};
            if(kind==SQLITE_TEXT){
                auto p=sqlite3_column_text(s,j);
                bytes+=sqlite3_column_bytes(s,j);
                check(p && bytes<=csvMaxBytes,"文字列は合計32MiB以下です");
                c.text.assign(reinterpret_cast<const char*>(p),sqlite3_column_bytes(s,j));
                check(isUtf8(c.text) && c.text.find('\0')==string::npos,"UTF-8文字列が必要です");
            }else if(kind!=SQLITE_NULL){
                check(kind!=SQLITE_BLOB,"BLOB非対応");
                if(kind==SQLITE_INTEGER){
                    auto x=sqlite3_column_int64(s,j);
                    check(x>=-9007199254740991LL && x<=9007199254740991LL,"整数精度範囲外です");
                }
                c.number=sqlite3_column_double(s,j);
                check(isfinite(c.number) && (!boolean[j] || c.number==0 || c.number==1),"数値が不正です");
            }
            cells.push_back(std::move(c));
        }
    }
    check(rc==SQLITE_DONE,sqlite3_errmsg(db.get()));
    auto out=hajimu_array();
    hajimu_array_push(&out,strings(names));
    for(size_t i=0;i<cells.size();i+=w){
        auto row=hajimu_array();
        for(int j=0;j<w;j++){
            auto& c=cells[i+j];
            hajimu_array_push(&row,c.kind==SQLITE_NULL?hajimu_null():c.kind==SQLITE_TEXT?
                textValue(c.text):boolean[j]?hajimu_bool(c.number):hajimu_number(c.number));
        }
        hajimu_array_push(&out,row);
    }
    return out;
}

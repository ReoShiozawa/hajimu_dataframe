// The stream stops only at record boundaries, including quoted multiline fields.
struct CsvReader {
    ifstream input;
    vector<string> header;
    bool failed=false;
    char delimiter;
    explicit CsvReader(const string& path,char delimiter=','):input(fs::u8path(path),ios::binary),delimiter(delimiter){
        check(bool(input),"CSV読込失敗");
        char bom[3];
        input.read(bom,3);
        if(input.gcount()!=3 || memcmp(bom,"\xef\xbb\xbf",3)){
            input.clear();
            check(bool(input.seekg(0)),"CSV読込失敗");
        }
    }
    bool next(vector<string>& row,size_t& bytes,size_t& count){
        string cell;
        bool quoted=false,closed=false;
        auto take=[&](){
            if(++bytes>csvMaxBytes) throw runtime_error("CSVは1回32MiB以下です");
            return input.get();
        };
        for(;;){
            bool eof=input.peek()==EOF;
            if(eof) check(input.eof() && !input.bad(),"CSV読込失敗");
            char c=eof?'\n':char(take());
            if(!c) throw runtime_error("NULは使えません");
            if(quoted){
                if(eof) throw runtime_error("引用符が閉じていません");
                if(c!='"') cell+=c;
                else if(input.peek()=='"'){cell+='"';take();}
                else {quoted=false;closed=true;}
            }else if(c==delimiter || c=='\r' || c=='\n'){
                if(eof && row.empty() && cell.empty() && !closed) return false;
                check(++count<=csvMaxCells,"100万セルを超えています");
                check(isUtf8(cell),"CSVはUTF-8で指定してください");
                row.push_back(std::move(cell));
                cell.clear();closed=false;
                if(c!=delimiter){
                    if(c=='\r' && input.peek()=='\n') take();
                    return true;
                }
            }else{
                if(closed) throw runtime_error("閉じ引用符の後に不正な文字があります");
                if(c=='"'){check(cell.empty(),"不正な引用符です");quoted=true;}
                else cell+=c;
            }
        }
    }
    Value read(int limit,size_t bytes=0){
        check(!failed,"読込失敗後は閉じてください");
        failed=true;
        vector<vector<string>> rows;
        size_t count=header.size();
        if(!header.empty()) rows.push_back(header);
        for(int i=0;i<limit;i++){
            vector<string> row;
            if(!next(row,bytes,count)) break;
            check(rows.empty() || rows.front().size()==row.size(),"列数が一致しません");
            rows.push_back(std::move(row));
        }
        auto out=hajimu_array();
        for(auto& record:rows){
            auto values=hajimu_array();
            for(auto& field:record) hajimu_array_push(&values,textValue(field));
            hajimu_array_push(&out,values);
        }
        failed=false;
        return out;
    }
};
static Value readCsv(int,Args a){
    CsvReader reader(str(a[0]));
    return reader.read(1000001,size_t(reader.input.tellg()));
}
static thread_local Handles<unique_ptr<CsvReader>> readers;
static Value openCsv(int n,Args a){
    check(readers.objects.size()<64,"CSVを閉じてください");
    string delimiter=n==2?str(a[1]):",";
    check(delimiter=="," || delimiter=="\t","区切りはカンマまたはタブです");
    auto reader=make_unique<CsvReader>(str(a[0]),delimiter[0]);
    size_t bytes=0,count=0;
    check(reader->next(reader->header,bytes,count),"見出しが必要です");
    set<string> names;
    for(auto& name:reader->header)
        check(!name.empty() && names.insert(name).second,"空または重複した列名です");
    return readers.add(std::move(reader));
}
static Value readChunk(int,Args a){
    return readers.get(a[0])->read(integer(a[1],1,1000000));
}
static Value closeCsv(int,Args a){return readers.close(a[0]);}

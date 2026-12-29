static Value copyRow(const Value& src){
    auto row=hajimu_array();
    for(int j=0;j<len(src);j++) hajimu_array_push(&row,copyCell(at(src,j)));
    return row;
}
static Value fromQuery(int,Args a){
    check(len(a[0])==3,"[列名配列,行配列,変更数]が必要です");
    auto& names=at(a[0],0);
    auto& rows=at(a[0],1);
    int w=len(names),n=len(rows);
    // query_info reports affected rows, not the number of returned records.
    double changes=num(at(a[0],2));
    check(changes>=0 && trunc(changes)==changes,"変更数は非負整数です");
    check(w>0 && n<1000000/w,"列数またはセル数が不正です");
    set<string> seen;
    for(int j=0;j<w;j++){
        string name=str(at(names,j));
        check(!name.empty() && seen.insert(name).second,"空または重複した列名です");
    }
    if(n) check(width(rows)==w,"結果の列数が一致しません");
    validateCells(rows);
    auto out=hajimu_array();
    hajimu_array_push(&out,copyRow(names));
    for(int i=0;i<n;i++) hajimu_array_push(&out,copyRow(at(rows,i)));
    return out;
}
static Value computeColumn(int,Args a){
    Frame f(a[0]);
    string name=str(a[1]),op=str(a[3]);
    check(!name.empty() && !f.index.count(name),"新しい列名が必要です");
    check(len(a[0])<=1000000/int(f.names.size()+1),"100万セルを超えます");
    check(op=="+" || op=="-" || op=="*" || op=="/","演算子が不正です");
    int left=f.resolve(a[2]),right=a[4].type==VALUE_STRING?f.resolve(a[4]):-1;
    if(right<0) num(a[4]);
    vector<double> values(len(a[0]));
    vector<bool> missing(len(a[0]));
    for(int i=1;i<len(a[0]);i++){
        auto& x=f.cell(i,left);
        auto& y=right<0?a[4]:f.cell(i,right);
        if(x.type==VALUE_NULL || y.type==VALUE_NULL){missing[i]=true;continue;}
        double l=num(x),r=num(y);
        check(op!="/" || r!=0,"ゼロ除算です");
        values[i]=op=="+"?l+r:op=="-"?l-r:op=="*"?l*r:l/r;
        check(isfinite(values[i]),"計算範囲外です");
    }
    auto out=hajimu_array();
    for(int i=0;i<len(a[0]);i++){
        auto row=copyRow(at(a[0],i));
        hajimu_array_push(&row,!i?textValue(name):missing[i]?hajimu_null():hajimu_number(values[i]));
        hajimu_array_push(&out,row);
    }
    return out;
}
static Value filterNamed(int,Args a){
    Frame f(a[0]);
    int j=f.resolve(a[1]);
    string op=comparisonOp(a[2]);
    scalar(a[3]);
    check(a[3].type!=VALUE_NULL || op=="==" || op=="!=","nullは等値比較のみです");
    vector<int> keep{0};
    for(int i=1;i<len(a[0]);i++){
        auto& v=f.cell(i,j);
        if(a[3].type==VALUE_NULL){
            if((v.type==VALUE_NULL)==(op=="==")) keep.push_back(i);
        }else if(v.type!=VALUE_NULL && matches(compare(v,a[3]),op)) keep.push_back(i);
    }
    auto out=hajimu_array();
    for(int i:keep) hajimu_array_push(&out,copyRow(at(a[0],i)));
    return out;
}

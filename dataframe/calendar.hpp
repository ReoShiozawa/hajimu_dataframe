template<int mode> static Value calendarColumn(int,Args a){
    Frame f(a[0]);
    string name=str(a[1]);
    check(!name.empty() && !f.index.count(name),"新しい列名が必要です");
    check(len(a[0])<=1000000/int(f.names.size()+1),"100万セルを超えます");
    int col=f.resolve(a[2]),other=0;
    string part;
    if(mode==0){
        part=str(a[3]);
        if(part=="年") part="year";
        if(part=="月") part="month";
        if(part=="日") part="day";
        if(part=="曜日") part="weekday";
        check(part=="year" || part=="month" || part=="day" || part=="weekday","日付要素が不正です");
    }else if(mode==1) other=integer(a[3],-3652058,3652058);
    else other=f.resolve(a[3]);
    vector<int> values(len(a[0]));
    vector<bool> missing(len(a[0]));
    for(int i=1;i<len(a[0]);i++){
        if(f.cell(i,col).type==VALUE_NULL || (mode==2 && f.cell(i,other).type==VALUE_NULL)){
            missing[i]=true;
            continue;
        }
        auto date=Date::from(f.cell(i,col));
        if(mode==0) values[i]=part=="year"?date.year:part=="month"?date.month:
                              part=="day"?date.day:date.serial()%7+1;
        else if(mode==1){
            values[i]=date.serial()+other;
            check(values[i]>=0 && values[i]<Date::start(10000),"日付が範囲外です");
        }else values[i]=date.serial()-Date::from(f.cell(i,other)).serial();
    }
    auto out=hajimu_array();
    for(int i=0;i<len(a[0]);i++){
        auto row=copyRow(at(a[0],i));
        hajimu_array_push(&row,!i?textValue(name):missing[i]?hajimu_null():
            mode==1?textValue(Date::fromDays(values[i]).iso()):hajimu_number(values[i]));
        hajimu_array_push(&out,row);
    }
    return out;
}

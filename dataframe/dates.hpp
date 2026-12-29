// Proleptic Gregorian calendar. Day 0 is 0001-01-01, a Monday.
struct Date {
    int year,month,day;
    static int start(int y){
        int n=y-1;
        return 365*n+n/4-n/100+n/400;
    }
    static int length(int y,int m){
        static constexpr int days[]={0,31,28,31,30,31,30,31,31,30,31,30,31};
        return days[m]+(m==2 && y%4==0 && (y%100!=0 || y%400==0));
    }
    static bool parse(const string& s,Date& date){
        if(s.size()!=10 || (s[4]!='-' && s[4]!='/') || s[7]!=s[4]) return false;
        for(int i=0;i<10;i++) if(i!=4 && i!=7 && (s[i]<'0' || s[i]>'9')) return false;
        auto pair=[&](int i){return 10*(s[i]-'0')+(s[i+1]-'0');};
        date={100*pair(0)+pair(2),pair(5),pair(8)};
        return date.year && date.month>=1 && date.month<=12 && date.day>=1 && date.day<=length(date.year,date.month);
    }
    static Date from(const Value& cell){
        Date date;
        check(parse(str(cell),date),"日付は実在するYYYY-MM-DDまたはYYYY/MM/DDです");
        return date;
    }
    int serial()const{
        int days=start(year)+day-1;
        for(int m=1;m<month;m++) days+=length(year,m);
        return days;
    }
    static Date fromDays(int days){
        check(days>=0 && days<start(10000),"日付が範囲外です");
        int y=1,end=10000;
        while(y+1<end){
            int mid=(y+end)/2;
            if(start(mid)<=days) y=mid;
            else end=mid;
        }
        days-=start(y);
        int m=1;
        while(days>=length(y,m)){days-=length(y,m);m++;}
        return {y,m,days+1};
    }
    string iso()const{
        return to_string(10000+year).substr(1)+"-"+to_string(100+month).substr(1)+"-"+to_string(100+day).substr(1);
    }
};

#pragma once
#include <QtCore/QtCore>
#include <cmath>
#include <list>
#include "spectrum_layout.h"
#include "countries.inc"

namespace dx {
inline int band(qint64 hz) {
    // Bucket the general coverage ranges too, without discarding out-of-band reports.
    static const int edges[]={1800,2001,3500,4001,5250,5451,7000,7301,10100,10151,
        14000,14351,18068,18169,21000,21451,24890,24991,28000,29701,50000,54001};
    return int(std::upper_bound(std::begin(edges),std::end(edges),int(hz/1000))-std::begin(edges));
}
inline QString frequency(qint64 hz) { return QString::number(hz/1000.,'f',3); }
inline bool validCall(const QString &s) {
    static const QRegularExpression call(R"(^[A-Z0-9][A-Z0-9/]{1,17}$)");
    return call.match(s).hasMatch() && s.contains(QRegularExpression("[0-9]")) &&
           s.contains(QRegularExpression("[A-Z]"));
}
inline bool grid(const QString &g) {
    static const QRegularExpression re("^[A-R]{2}[0-9]{2}([A-X]{2})?$");
    return re.match(g).hasMatch();
}
struct Point {
    double lat=91,lon=0;
    bool known() const {return lat<=90 && lat>=-90;}
    static Point fromGrid(QString g) {
        if(!grid(g))return {};
        auto letter=[&](int i){return g.at(i).unicode()-65;};
        double x=letter(0)*20-180+g[2].digitValue()*2;
        double y=letter(1)*10-90+g[3].digitValue();
        return g.size()==6?Point{y+(letter(5)+.5)/24.,x+(letter(4)+.5)/12.}:Point{y+.5,x+1};
    }
    int km(Point b) const {
        if(!known() || !b.known())return -1;
        const double r=.017453292519943295;
        double d=sin(lat*r)*sin(b.lat*r)+cos(lat*r)*cos(b.lat*r)*cos((lon-b.lon)*r);
        return qRound(6371*acos(qBound(-1.,d,1.)));
    }
};
struct Entity {QString name; Point point;QString prefix;};
struct Countries {
    QHash<QString,Entity> table;
    template<typename Visitor> static void eachEntity(Visitor visit){
        for(auto entry:QString::fromLatin1(countryData).split(';')){
            auto a=entry.trimmed().split(':');
            if(a.size()<9 || a[7].trimmed().startsWith('*')) continue;
            Entity e{a[0].trimmed(),{a[4].toDouble(),-a[5].toDouble()},a[7].trimmed()};
            visit(e,a[8]);
        }
    }
    Countries() {
        eachEntity([this](const Entity &e,const QString &aliases){
            for(auto key:aliases.split(',')){
                key=key.trimmed();
                int end=0;
                while(end<key.size() && (key.at(end).isLetterOrNumber() ||
                       key.at(end)=='/' || key.at(end)=='='))++end;
                if(end)table.insert(key.left(end),e);
            }
        });
    }
    Entity lookup(QString call) const {
        call=call.section('-',0,0);
        auto exact=table.constFind("="+call);
        if(exact!=table.constEnd())return *exact;
        for(;!call.isEmpty();call.chop(1)){
            auto it=table.constFind(call);
            if(it!=table.constEnd()) return *it;
        }
        return {};
    }
};

struct Config {
    QString rxCountries,rxStates;
    bool extended=false;
    QString host="ve7cc.net",login,home,watch,ignore;
    QMap<QString,QString> custom;
    QStringList favorites;
    bool history=true;
    QString endpoint() const {return host.toLower()+":"+QString::number(port);}
    int port=23,minutes=30,radius=0,minimum=1;
    bool externalList=false;
    bool startup=false,main=true,sub=true,tap=true,human=true,skimmer=true,
         cw=true,phone=true,rtty=true,ft8=false,ft4=false,other=true,
         onlyWatch=false,hideWorked=false,domestic=true,approx=false;
    QString validate(bool needLogin=true) const {
        if(!QRegularExpression("^[A-Za-z0-9][A-Za-z0-9.-]{0,252}$").match(host).hasMatch() ||
           port<1 || port>65535)return "Check the host name and port";
        if((needLogin || startup || !login.isEmpty()) &&
           !QRegularExpression("^[A-Z0-9/]{2,16}(-[A-Z0-9]{1,4})?$").match(login).hasMatch())
            return "Enter your login callsign";
        if(minutes<5 || minutes>120)return "Set lifetime between 5 and 120 minutes";
        if(minimum<1 || minimum>10)return "Use 1 to 10 confirming spotters";
        if(radius<0 || radius>20040 || (radius && !grid(home)) || (!home.isEmpty() && !grid(home)))
            return "Check your grid and radius (0 to 20040 km)";
        if(onlyWatch && watch.trimmed().isEmpty())return "Add a callsign to the watchlist";
        return {};
    }
    static QString file(){
        return QDir::homePath()+"/.config/k4-dxcluster/settings.json";
    }
    bool settings(bool save) {
        QJsonObject j;
        if(!save){
            QFile f(file());
            if(!f.open(QIODevice::ReadOnly)||f.size()>131072)return false;
            j=QJsonDocument::fromJson(f.readAll()).object();
            if(j.isEmpty())return false;
        }
#define FIELD(key,method) if(save) j[#key]=key; else key=j.value(#key).method(key)
        FIELD(host,toString); FIELD(login,toString); FIELD(home,toString);
        FIELD(watch,toString); FIELD(ignore,toString); FIELD(port,toInt);
        FIELD(minutes,toInt); FIELD(radius,toInt); FIELD(minimum,toInt);
        FIELD(startup,toBool); FIELD(main,toBool); FIELD(sub,toBool); FIELD(tap,toBool);
        FIELD(human,toBool); FIELD(skimmer,toBool); FIELD(cw,toBool); FIELD(phone,toBool);
        FIELD(rtty,toBool); FIELD(ft8,toBool); FIELD(ft4,toBool); FIELD(other,toBool);
        FIELD(onlyWatch,toBool); FIELD(hideWorked,toBool); FIELD(domestic,toBool); FIELD(approx,toBool);
        FIELD(history,toBool);
        FIELD(externalList,toBool);
        FIELD(rxCountries,toString);FIELD(rxStates,toString);FIELD(extended,toBool);
#undef FIELD
        if(save){
            QJsonObject servers;
            for(auto it=custom.begin();it!=custom.end();++it)servers[it.key()]=it.value();
            j["nodes"]=servers;
            j["favorites"]=QJsonArray::fromStringList(favorites);
        }else{
            custom.clear();favorites.clear();
            auto servers=j["nodes"].toObject();
            for(auto it=servers.begin();it!=servers.end();++it)custom[it.key()]=it.value().toString();
            for(auto id:j["favorites"].toArray())favorites.append(id.toString());
        }
        if(!save)return validate(false).isEmpty();
        if(!QDir().mkpath(QFileInfo(file()).absolutePath()))return false;
        QSaveFile f(file());
        auto data=QJsonDocument(j).toJson(QJsonDocument::Compact);
        return data.size()<=131072 && f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.commit();
    }
};

struct Spot {
    QString region;
    QString call,by,note,mode,country,origin,locator;
    qint64 hz=0,seen=0;
    int offset=0,km=-1,reports=1;
    bool robot=false,watched=false,worked=false,needed=false,estimated=false;
};
inline bool parse(const QString &line,qint64 now,Spot &s){
    static const QRegularExpression dx(
        R"(^\s*DX\s+de\s+([a-z0-9/#-]{2,24})\s*:?\s+(\d{2,5}(?:\.\d{1,3})?)\s+([a-z0-9/]{2,18})(?:\s+(.*))?$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression stamp(R"((?:^|\s)([0-2]\d)([0-5]\d)Z(?:\s+([A-R]{2}\d\d(?:[A-X]{2})?|[A-Z]{2}))?\s*$)",QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression mode(R"(\b(FT-?[48]|RTTY|CW|SSB|USB|LSB|PHONE|AM|FM|PSK\d*)\b)");
    static const QRegularExpression split(R"(\b(UP|DN|DOWN)\s*(\d{1,2}(?:\.\d{1,3})?)\b)");
    auto m=dx.match(line);
    if(!m.hasMatch())return false;
    s=Spot{};
    s.by=m.captured(1).toUpper();
    s.call=m.captured(3).toUpper();
    s.hz=qRound64(m.captured(2).toDouble()*1000.);
    if(s.hz<100000 || s.hz>60000000 || !validCall(s.call))return false;
    s.seen=now;
    s.note=m.captured(4).simplified();
    auto utc=stamp.match(s.note);
    if(utc.hasMatch()){
        int hour=utc.captured(1).toInt();
        if(hour>=24)return false;
        int delta=int((now/60)%1440)-hour*60-utc.captured(2).toInt();
        if(delta< -2) delta+=1440;
        if(delta>0)s.seen-=delta*60;
        if(utc.captured(3).size()==2)s.region=utc.captured(3).toUpper();
        else s.locator=utc.captured(3).toUpper();
        s.note=s.note.left(utc.capturedStart()).trimmed();
    }
    s.note.truncate(150);
    auto text=s.note.toUpper();
    s.robot=s.by.contains('#')||text.contains("SKIMMER")||text.contains(" DB ")||text.contains("RBN ");
    s.mode=mode.match(text).captured(1).remove('-');
    if(s.mode.isEmpty())s.mode="Other";
    else if(QStringList{"USB","SSB","LSB","AM","FM","PHONE"}.contains(s.mode))s.mode="Phone";
    auto off=split.match(text);
    if(off.hasMatch())s.offset=qRound(off.captured(2).toDouble()*1000)*(off.captured(1)=="UP"?1:-1);
    return true;
}

// The response to SH/DX is usually frequency-first, unlike live DX de lines.
// Carry the original UTC date through midnight and never refresh a live
// report with an older history record for the same call.
inline bool reportLine(QString line,qint64 now,Spot &s,bool &history){
    static const QRegularExpression past(
        R"(^(\d{2,5}(?:\.\d{1,3})?)\s+([A-Z0-9/]{2,18})\s+(\d{1,2}-[A-Z]{3}(?:-\d{2,4})?)\s+(\d{4})Z?\s*(.*?)\s*<([A-Z0-9/#-]{2,24})>\s*$)",
        QRegularExpression::CaseInsensitiveOption);
    history=false;
    QString freq,call,date,clock,comment,by,region,locator;
    if(line.startsWith("DX",Qt::CaseInsensitive))return parse(line,now,s);
    if(line.startsWith("CC11^") || line.startsWith("CC61^") ||
       line.startsWith("PC11^") || line.startsWith("PC61^")){
        auto fields=line.split('^');
        if(fields.size()<7)return false;
        freq=fields[1].trimmed();call=fields[2].trimmed();date=fields[3].trimmed();
        clock=fields[4].trimmed().toUpper().remove('Z');
        comment=fields[5].trimmed();by=fields[6].trimmed();
        if(fields[0]=="CC11" || fields[0]=="CC61"){
            // CC11 pairs DX then spotter. CC61 can use spotter-first order.
            const bool first=fields[0]=="CC61" &&
                QRegularExpression("^[A-Za-z0-9/#-]*[0-9][A-Za-z0-9/#-]*$").match(comment).hasMatch();
            if(first)comment.swap(by);
            region=fields.value(first?14:15).trimmed().toUpper();
            locator=fields.value(first?18:19).trimmed().toUpper();
        }
    }else{
        auto m=past.match(line);
        if(!m.hasMatch())return false;
        freq=m.captured(1);call=m.captured(2);date=m.captured(3);
        clock=m.captured(4);comment=m.captured(5);by=m.captured(6);
        history=true;
    }
    auto d=date.split('-');
    if(d.size()<2 || d.size()>3 || clock.size()!=4)return false;
    QDate today=QDateTime::fromSecsSinceEpoch(now,Qt::UTC).date();
    int year=d.size()==3?d.last().toInt():today.year();
    if(year<100)year+=2000;
    static const QStringList months=QStringLiteral("JAN FEB MAR APR MAY JUN JUL AUG SEP OCT NOV DEC").split(' ');
    QDate day(year,months.indexOf(d[1].toUpper())+1,d[0].toInt());
    if(d.size()==2 && day>today)day=day.addYears(-1);
    auto at=QDateTime(day,QTime::fromString(clock,"HHmm"),Qt::UTC);
    if(!at.isValid() || at.toSecsSinceEpoch()>now+120)return false;
    if(!parse("DX de "+by+": "+freq+" "+call+" "+comment,now,s))return false;
    if(region.size()==2 && region[0].isLetter() && region[1].isLetter())s.region=region;
    if(grid(locator))s.locator=locator;
    s.seen=qMin(now,at.toSecsSinceEpoch());
    return true;
}

struct Location {
    QStringList countries,states;
    explicit Location(const Config &cfg){
        countries=cfg.rxCountries.toUpper().simplified().split(QRegularExpression("\\s*[,;]+\\s*"),QString::SkipEmptyParts);
        states=cfg.rxStates.toUpper().split(QRegularExpression("[,;\\s]+"),QString::SkipEmptyParts);
    }
    bool accepts(Entity e,const QString &state)const{
        if(!states.isEmpty() && (state.isEmpty() || !states.contains(state)))return false;
        if(countries.isEmpty())return true;
        auto name=e.name.toUpper();
        if(name.isEmpty())return false;
        if(countries.contains(name) || countries.contains(e.prefix))return true;
        if(e.prefix=="K" || e.prefix=="KL" || e.prefix=="KH6")
            return countries.contains("US")||countries.contains("USA")||countries.contains("UNITED STATES");
        if(e.prefix=="VE")return countries.contains("CA")||countries.contains("CAN");
        return false;
    }
};
class Store {
    struct Entry {Spot spot; QHash<QString,Spot> reporters;};
    std::list<Entry> records;
    QHash<QString,std::list<Entry>::iterator> index;
    int totals[24]={};
    static QString key(const Spot &s){return s.call+":"+QString::number(band(s.hz));}
    void erase(std::list<Entry>::iterator it){
        --totals[band(it->spot.hz)];
        index.remove(key(it->spot));
        records.erase(it);
    }
public:
    Countries countries;
    QSet<QString> worked,entities;
    void clear(){records.clear();index.clear();std::fill_n(totals,24,0);}
    int size() const {return int(records.size());}
    void expire(qint64 cutoff){
        for(auto it=records.begin();it!=records.end();){
            auto old=it++;
            if(old->spot.seen<=cutoff)erase(old);
        }
    }
    void add(Spot s,qint64 cutoff,bool history=false){
        if(s.seen<=cutoff)return;
        int b=band(s.hz);
        QString id=key(s);
        auto found=index.find(id);
        if(found!=index.end()){
            auto it=*found;
            if(it->spot.seen>s.seen || (history && it->spot.seen==s.seen)){
                if(qAbs(it->spot.hz-s.hz)<=1000 && !it->reporters.contains(s.by) && it->reporters.size()<10)
                    it->reporters[s.by]=s;
                return;
            }
            if(qAbs(it->spot.hz-s.hz)>1000)it->reporters.clear();
            records.splice(records.begin(),records,it);
        }else{
            records.emplace_front();
            ++totals[b];
            index.insert(id,records.begin());
        }
        auto &e=records.front();
        e.spot=s;
        if(e.reporters.size()>=10 && !e.reporters.contains(s.by)){
            auto oldest=e.reporters.begin();
            for(auto p=e.reporters.begin();p!=e.reporters.end();++p) if(p->seen<oldest->seen)oldest=p;
            e.reporters.erase(oldest);
        }
        e.reporters[s.by]=s;
        if(totals[b]>1000 || size()>5000){
            auto oldest=records.begin();
            bool perBand=totals[b]>1000;
            for(auto it=records.begin();it!=records.end();++it)
                if((!perBand || band(it->spot.hz)==b) && it->spot.seen<=oldest->spot.seen)oldest=it;
            erase(oldest);
        }
    }
    QVector<Spot> visible(const Config &cfg,qint64 now) const {
        QVector<Spot> out;
        auto list=[](const QString &str){return str.toUpper().split(QRegularExpression("[,;\\s]+"),QString::SkipEmptyParts);};
        auto watch=list(cfg.watch), ignore=list(cfg.ignore);
        auto local=countries.lookup(cfg.login).name;
        auto home=Point::fromGrid(cfg.home);
        Location area(cfg);
        for(const auto &e:records){
            Spot s;
            auto cutoff=now-cfg.minutes*60;
            if(e.spot.seen<=cutoff || ignore.contains(e.spot.call))continue;
            int matches=0;
            for(const auto &r:e.reporters){
                if(r.seen<=cutoff || !(r.robot?cfg.skimmer:cfg.human))continue;
                if(!(r.mode=="CW"?cfg.cw:r.mode=="Phone"?cfg.phone:r.mode=="FT8"?cfg.ft8:
                     r.mode=="FT4"?cfg.ft4:r.mode=="RTTY"?cfg.rtty:cfg.other))continue;
                auto origin=countries.lookup(r.by);
                if(!area.accepts(origin,r.region))continue;
                bool estimated=r.locator.isEmpty();
                int km=home.km(estimated?origin.point:Point::fromGrid(r.locator));
                if(cfg.radius && (km<0 || km>cfg.radius || (estimated && !cfg.approx)))continue;
                if(!matches || r.seen>s.seen || (r.seen==s.seen && r.by==e.spot.by)){
                    s=r;s.origin=origin.name;s.km=km;s.estimated=estimated;
                }
                ++matches;
            }
            if(matches<cfg.minimum)continue;
            s.reports=matches;
            s.watched=watch.contains(s.call);
            s.worked=worked.contains(s.call);
            if((cfg.onlyWatch && !s.watched) || (cfg.hideWorked && s.worked))continue;
            s.country=countries.lookup(s.call).name;
            s.needed=!worked.isEmpty() && !s.country.isEmpty() && !entities.contains(s.country);
            if(!cfg.domestic && !local.isEmpty() && s.country==local)continue;
            out.append(s);
        }
        std::stable_sort(out.begin(),out.end(),[](const Spot &a,const Spot &b){return a.seen>b.seen;});
        return out;
    }
};
}

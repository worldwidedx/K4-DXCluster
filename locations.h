#pragma once
#include "spots.h"

namespace dx {
struct Area {
    QString name,code;
    QString title()const{return name+" ("+code+")";}
    bool matches(const QString &term)const{
        if(name.contains(term,Qt::CaseInsensitive) || code.startsWith(term))return true;
        return (code=="US" && (term=="USA" || term=="K" || term=="KL" || term=="KH6"))
            || (code=="VE" && (term=="CA" || term=="CAN"));
    }
};
inline const QVector<Area> &areaList(bool states){
    static const QVector<Area> regions=[]{
        QString data="AL Alabama|AK Alaska|AB Alberta|AZ Arizona|AR Arkansas|BC British Columbia|CA California|"
            "CO Colorado|CT Connecticut|DE Delaware|DC District of Columbia|FL Florida|GA Georgia|HI Hawaii|"
            "ID Idaho|IL Illinois|IN Indiana|IA Iowa|KS Kansas|KY Kentucky|LA Louisiana|ME Maine|MB Manitoba|"
            "MD Maryland|MA Massachusetts|MI Michigan|MN Minnesota|MS Mississippi|MO Missouri|MT Montana|"
            "NE Nebraska|NV Nevada|NB New Brunswick|NH New Hampshire|NJ New Jersey|NM New Mexico|NY New York|"
            "NL Newfoundland and Labrador|NC North Carolina|ND North Dakota|NT Northwest Territories|"
            "NS Nova Scotia|NU Nunavut|OH Ohio|OK Oklahoma|ON Ontario|OR Oregon|PA Pennsylvania|"
            "PE Prince Edward Island|QC Quebec|RI Rhode Island|SK Saskatchewan|SC South Carolina|SD South Dakota|"
            "TN Tennessee|TX Texas|UT Utah|VT Vermont|VA Virginia|WA Washington|WV West Virginia|"
            "WI Wisconsin|WY Wyoming|YT Yukon";
        QVector<Area> items;
        for(auto s:data.split('|'))items.append(Area{s.mid(3),s.left(2)});
        return items;
    }();
    if(states)return regions;
    static const QVector<Area> countries=[]{
        QVector<Area> items;
        Countries::eachEntity([&](const Entity &e,const QString &){
            if(e.prefix!="KL" && e.prefix!="KH6")
                items.append(Area{e.name,e.prefix=="K"?QString("US"):e.prefix});
        });
        std::sort(items.begin(),items.end(),[](const Area &a,const Area &b){return a.name<b.name;});
        return items;
    }();
    return countries;
}

struct AreaSelection {
    QVector<Area> items;
    QStringList selected;
    explicit AreaSelection(const Config &cfg,bool states):items(areaList(states)){
        Location location(cfg);
        for(QString key:states?location.states:location.countries){
            bool known=false;
            if(!states){
                if(key=="USA")key="US";
                if(key=="CA" || key=="CAN")key="VE";
            }
            for(const auto &a:items){
                if(key==a.code || (!states && key==a.name.toUpper())){
                    key=a.code;known=true;break;
                }
            }
            // Preserve narrower legacy DXCC filters and unrecognized saved codes.
            if(!known){
                QString name="Saved filter";
                if(!states && key=="K")name="United States, mainland";
                if(!states && (key=="KL" || key=="ALASKA"))name="Alaska";
                if(!states && (key=="KH6" || key=="HAWAII"))name="Hawaii";
                items.prepend(Area{name,key});
            }
            if(!selected.contains(key))selected.append(key);
        }
    }
    QString summary()const{
        if(selected.isEmpty())return "All locations";
        QStringList names;
        for(const auto &a:items)if(selected.contains(a.code))names.append(a.name=="Saved filter"?a.code:a.name);
        if(names.size()<=2)return names.join(", ");
        return QString("%1 selected   ·   %2").arg(names.size()).arg(names.join(", "));
    }
};
}

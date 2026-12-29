#pragma once
#include "panlink.h"
#include <QApplication>
#include <QScreen>
#include <QWidget>
#include <QPainter>
#include <QWheelEvent>

namespace dx {
inline bool independentOutput(QString name,QRect lcd,QRect screen){
    return (name.startsWith("HDMI") || name.startsWith("DP-")) &&
        lcd.size()==QSize(1024,600) && screen.isValid() && !lcd.intersects(screen);
}
inline QScreen *externalScreen(){
    QRect lcd;
    for(auto s:qApp->screens())if(s->name().startsWith("eDP"))lcd=s->geometry();
    for(auto s:qApp->screens())if(independentOutput(s->name(),lcd,s->geometry()))return s;
    return nullptr;
}
inline QStringList spotTitles(){
    return {"UTC","DX CALL","kHz","MODE","SPOTTER","ST","DX COUNTRY","COMMENTS","AGE"};
}
inline QStringList spotCells(const Spot &v){
    int age=int(qMax<qint64>(0,QDateTime::currentSecsSinceEpoch()-v.seen));
    return {QDateTime::fromSecsSinceEpoch(v.seen,Qt::UTC).toString("HH:mm"),
        (v.watched?"*":"")+v.call+(v.worked?" ~":v.needed?" +":""),frequency(v.hz),
        v.mode,v.by,v.region,v.country,v.note,age<60?QString::number(age)+"s":QString::number(age/60)+"m"};
}
class SpotGrid final:public QWidget {
    PanFrame frame;
    int first=0;
    int rowHeight()const{return qMax(20,qMin(width()/36,height()/22));}
    int rows()const{return qMax(1,height()/rowHeight()-4);}
    void clamp(){first=qBound(0,first,qMax(0,frame.spots.size()-rows()));}
    void wheelEvent(QWheelEvent *e)override{
        first-=3*e->angleDelta().y()/120;
        clamp();update();e->accept();
    }
    void paintEvent(QPaintEvent*)override{
        clamp();
        QPainter p(this);
        const int h=rowHeight(),w=width(),px=h/2;
        p.fillRect(rect(),QColor("#0a141c"));
        auto text=[&](QRect r,QString s,QColor color,int size,bool bold=false){
            QFont f("DejaVu Sans");f.setPixelSize(size);f.setBold(bold);
            p.setFont(f);p.setPen(color);
            p.drawText(r,Qt::AlignLeft|Qt::AlignVCenter,p.fontMetrics().elidedText(s,Qt::ElideRight,r.width()));
        };
        text({h/2,0,6*h,2*h},"DX CLUSTER","#71e5f4",h*3/4,true);
        text({7*h,0,w-12*h,2*h},frame.status+"   ·   "+frame.host,"#c2d4e0",px);
        text({w-5*h,0,5*h,2*h},QDateTime::currentDateTimeUtc().toString("HH:mm 'UTC'"),"#ffcf75",px,true);
        static const int cols[]={10,74,207,316,395,506,570,720,901,960};
        for(int i=-1;i<rows() && first+i<frame.spots.size();++i){
            const int y=(3+i)*h;
            p.fillRect(0,y,w,h,QColor(i<0?"#162732":i%2?"#101f29":"#0a141c"));
            auto cells=i<0?spotTitles():spotCells(frame.spots.at(first+i));
            for(int j=0;j<cells.size();++j){
                int x=w*cols[j]/960;
                text({x,y,w*cols[j+1]/960-x-h/6,h},cells[j],
                    i<0?"#9cb2bf":j==1?"#71e5f4":"#e6eef4",i<0?px*9/10:px,i<0||j==1);
            }
        }
        if(frame.spots.isEmpty())text({h,4*h,w-2*h,h},"No matching spots","#afc6d4",px);
        else text({h/2,height()-h,w-h,h},QString("%1–%2 of %3 spots").arg(first+1)
            .arg(qMin(first+rows(),frame.spots.size())).arg(frame.spots.size())+
            (frame.spots.size()>rows()?"     ·     Scroll to browse":""),"#afc6d4",px);
    }
public:
    explicit SpotGrid(QWidget *parent):QWidget(parent){}
    void receive(const PanFrame &next){frame=next;clamp();update();}
};

// Only cover a stock PAN window wholly inside a separate output.
class Monitor final:public QObject {
    friend struct MonitorTest;
    QPointer<SpotGrid> grid;
    QVector<QPointer<QWidget>> concealed;
    std::function<QRect()> bounds=[]{
        auto s=externalScreen();
        return s?s->geometry():QRect();
    };
    std::function<bool(QWidget*)> pane=[](QWidget *w){return w->inherits("OglRxPan");};
    bool valid(QWidget *w)const{
        return w && w->isVisible() && bounds().contains(QRect(w->mapToGlobal({0,0}),w->size()));
    }
    bool eventFilter(QObject *w,QEvent *e)override{
        if(grid && w==grid->parentWidget() && (e->type()==QEvent::Hide ||
            e->type()==QEvent::Move || e->type()==QEvent::Resize)){
            if(!valid(grid->parentWidget()))release();
            else grid->setGeometry(grid->parentWidget()->rect());
        }
        return false;
    }
    void release(){
        if(grid){
            grid->parentWidget()->removeEventFilter(this);
            grid->hide();grid->deleteLater();grid=nullptr;
        }
        for(auto &w:concealed)if(w)w->show();
        concealed.clear();
    }
public:
    ~Monitor() override{release();}
    bool active()const{return grid;}
    void apply(const PanFrame &frame){
        if(!frame.externalList || !bounds().isValid())return release();
        if(grid && !valid(grid->parentWidget()))release();
        for(auto p:qApp->allWidgets()){
            if(!pane(p) || !p->isVisible())continue;
            auto host=p->window();
            if(!grid){
                if(!valid(host))continue;
                grid=new SpotGrid(host);
                host->installEventFilter(this);
                grid->setGeometry(host->rect());
            }
            if(host!=grid->parentWidget() || p==host)continue;
            while(p->parentWidget()!=host)p=p->parentWidget();
            if(!concealed.contains(p))concealed.append(p);
            p->hide();
        }
        if(grid){grid->receive(frame);grid->show();grid->raise();}
    }
};
}

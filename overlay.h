#pragma once
#include "feed.h"
#include "labels.h"
#include <QApplication>
#include <QOpenGLWidget>
#include <QOpenGLPaintDevice>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QGestureEvent>

namespace dx {
class Overlay final:public QObject {
    struct Pane {
        QPointer<QOpenGLWidget> widget;
        QSize size;
        qint64 center=0;
        int revision=-1,span=0,wf=0;
        QVector<Label> labels;
        QVector<QRect> strokes;
    };
    QVector<Pane> panes;
    QCache<QString,QImage> glyphs{1024*1024};
    QPointer<QObject> client;
    QPointer<QOpenGLWidget> pressed;
    QPoint start;
    Spot target;
    uint receiver=0;
    const bool hdmi;
    int touchId=-1;
    QTimer hold;
    bool nested=false,cancel=false,ready=false;
    qint64 now() const{return QDateTime::currentSecsSinceEpoch();}
    void discover(){
        if(!client || client->thread()!=thread())return;
        auto m=client->metaObject();
        for(auto sig:{"getCtrFrequency(uint)","getPanSpan(uint)","getPanWaterfallHeight(uint,uint)"})
            if(m->indexOfMethod(sig)<0)return;
        QVector<Pane> found;
        for(auto w:qApp->allWidgets()){
            if(!w->inherits("OglRxPan") || !w->property("receiver").isValid())continue;
            auto gl=qobject_cast<QOpenGLWidget*>(w);
            if(!gl || w->property("receiver").toUInt()>1)continue;
            Pane p;p.widget=gl;found.append(p);
        }
        if(found.size()!=4)return;
        panes=found;
        ready=true;
        qApp->removeEventFilter(this);
        for(auto &pane:panes){
            pane.widget->setAttribute(Qt::WA_AcceptTouchEvents);
            pane.widget->installEventFilter(this);
        }
    }
    bool sameTarget() const{
        if(!pressed || !pressed->isVisible() || cancel || now()-target.seen>=cfg.minutes*60)return false;
        for(auto &pane:panes)if(pane.widget==pressed){
            for(auto &l:pane.labels)if(l.box.contains(start) && l.spot.hz==target.hz && l.spot.call==target.call)return true;
        }
        return false;
    }
    void abandon(){
        hold.stop();cancel=true;
    }
    void showHeld(){
        if(!sameTarget())return;
        abandon(); // the eventual release must never tune
        details(target,receiver,pressed->window());
    }
    bool begin(Pane &pane,uint rx,QPoint pos,int finger=-1){
        for(const auto &l:pane.labels)if(l.box.contains(pos)){
            pressed=pane.widget;start=pos;target=l.spot;receiver=rx;
            touchId=finger;cancel=false;
            hold.start(600);
            return true;
        }
        return false;
    }
    void motion(QPoint pos){
        if((pos-start).manhattanLength()>9)abandon();
    }
    void release(QPoint pos){
        motion(pos);hold.stop();
        bool tap=sameTarget();
        auto widget=pressed;
        pressed.clear();
        if(tap){
            if(cfg.tap)tune(target,receiver);
            else details(target,receiver,widget->window());
        }
    }
    bool touch(Pane &pane,uint rx,QTouchEvent *e){
        const auto &points=e->touchPoints();
        if(e->type()==QEvent::TouchBegin){
            if(points.size()!=1 || !begin(pane,rx,points.first().pos().toPoint(),points.first().id()))return false;
        }else{
            if(pressed!=pane.widget || touchId<0)return false;
            if(e->type()==QEvent::TouchCancel || points.size()!=1 || points.first().id()!=touchId){
                abandon();
                if(e->type()!=QEvent::TouchUpdate)pressed.clear();
            }else if(e->type()==QEvent::TouchEnd)release(points.first().pos().toPoint());
            else motion(points.first().pos().toPoint());
        }
        e->accept();
        return true;
    }
    bool mouse(Pane &pane,uint rx,QMouseEvent *e){
        if(pressed==pane.widget && touchId>=0 && e->source()!=Qt::MouseEventNotSynthesized)return true;
        if(e->type()==QEvent::MouseButtonPress || e->type()==QEvent::MouseButtonDblClick){
            if(pressed){abandon();pressed.clear();}
            if(e->button()!=Qt::LeftButton && e->button()!=Qt::RightButton)return false;
            if(!begin(pane,rx,e->pos()))return false;
            if(e->button()==Qt::RightButton)showHeld();
            return true;
        }
        if(pressed!=pane.widget || touchId>=0)return false;
        if(e->type()==QEvent::MouseButtonRelease)release(e->pos());
        else motion(e->pos());
        return true;
    }
    bool paint(Pane &pane,uint rx,QEvent *event){
        auto w=pane.widget;
        if(!w->isValid() || !w->isVisible() || !client || client->thread()!=thread())return false;
        int span=0,wf=-1;
        qlonglong center=0;
        if(!QMetaObject::invokeMethod(client,"getPanSpan",Qt::DirectConnection,Q_RETURN_ARG(int,span),Q_ARG(uint,rx))
           || !QMetaObject::invokeMethod(client,"getCtrFrequency",Qt::DirectConnection,Q_RETURN_ARG(qlonglong,center),Q_ARG(uint,rx))
           || !QMetaObject::invokeMethod(client,"getPanWaterfallHeight",Qt::DirectConnection,Q_RETURN_ARG(int,wf),
                                         Q_ARG(uint,rx),Q_ARG(uint,hdmi?1u:0u))){
            pane.labels.clear();pane.revision=-1;return false;
        }
        if(pane.revision!=snapshot.revision || pane.size!=w->size() || pane.center!=center || pane.span!=span || pane.wf!=wf){
            pane.revision=snapshot.revision;pane.size=w->size();pane.center=center;pane.span=span;pane.wf=wf;
            bool dual=w->objectName().startsWith("ogl_RX_PAN_DUAL_");
            pane.labels=place(snapshot.spots,pane.size,dual,wf,center,span,now(),cfg.minutes,&glyphs);
            pane.strokes=leaders(pane.labels,SpectrumLayout::forPane(dual,w->height(),wf).bottom);
            if(pressed==w && !sameTarget())abandon();
            if(qApp->platformName()=="offscreen"){
                QStringList names;
                for(const auto &l:pane.labels)names<<l.spot.call+"@"+QString::number(l.box.x()+l.box.width()/2);
                qInfo()<<"DX pane"<<rx<<center<<span<<pane.size<<wf<<names;
            }
        }
        if(pane.labels.isEmpty())return false;
        QScopedValueRollback<bool> guard(nested,true);
        QCoreApplication::sendEvent(w,event);
        if(!w || !w->isValid())return true;
        w->makeCurrent();
        if(QOpenGLContext::currentContext()!=w->context())return true;
        {
            QOpenGLPaintDevice device(w->size());
            QPainter painter(&device);
            if(painter.isActive()){
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(235,235,235,155));
                painter.drawRects(pane.strokes);
                for(const auto &l:pane.labels)painter.drawImage(l.box.x(),l.box.y()-2,l.image);
            }
        }
        w->doneCurrent();
        return true;
    }
    bool eventFilter(QObject *o,QEvent *e) override {
        if(!ready){
            if(!client && o->inherits("QKSvrClient"))client=o;
            return false;
        }
        if(nested)return false;
        for(auto &pane:panes)if(pane.widget==o){
            uint rx=o->property("receiver").toUInt();
            // KUI's own hold can arrive before the fallback timer.
            if(e->type()==QEvent::Gesture || e->type()==QEvent::GestureOverride){
                auto gesture=static_cast<QGestureEvent*>(e);
                // Qt can deliver TapStarted before TouchBegin and TapFinished
                // before TouchEnd, including after a completed hold.
                auto tap=gesture->gesture(Qt::TapGesture);
                bool owns=pressed==o;
                if(!owns && tap && tap->state()==Qt::GestureStarted && tap->hasHotSpot()){
                    auto pos=pane.widget->mapFromGlobal(tap->hotSpot().toPoint());
                    for(const auto &l:pane.labels)if(l.box.contains(pos)){owns=true;break;}
                }
                auto native=gesture->gesture(Qt::TapAndHoldGesture);
                if(owns && (native || tap)){
                    if(tap)gesture->accept(tap);
                    if(native)gesture->accept(native);
                    e->accept();
                    if(native && e->type()==QEvent::Gesture && native->state()==Qt::GestureFinished)showHeld();
                    return true;
                }
            }
            if(e->type()==QEvent::Hide || e->type()==QEvent::Resize){
                if(pressed==o){hold.stop();pressed.clear();}
                pane.labels.clear();pane.revision=-1;
            }
            if(pressed==o && (e->type()==QEvent::MouseButtonRelease || e->type()==QEvent::MouseMove))
                return mouse(pane,rx,static_cast<QMouseEvent*>(e));
            if(e->type()==QEvent::TouchUpdate || e->type()==QEvent::TouchEnd || e->type()==QEvent::TouchCancel)
                return touch(pane,rx,static_cast<QTouchEvent*>(e));
            if(rx>1 || !(rx?cfg.sub:cfg.main) || snapshot.spots.isEmpty())return false;
            if(e->type()==QEvent::TouchBegin)return touch(pane,rx,static_cast<QTouchEvent*>(e));
            if(e->type()==QEvent::Paint)return paint(pane,rx,e);
            if(e->type()==QEvent::MouseButtonPress || e->type()==QEvent::MouseButtonDblClick)
                return mouse(pane,rx,static_cast<QMouseEvent*>(e));
        }
        return false;
    }
public:
    Config cfg;
    Snapshot snapshot;
    std::function<void(Spot,uint,QWidget*)> details;
    explicit Overlay(QObject *parent,bool external=false):QObject(parent),hdmi(external){
        qApp->installEventFilter(this);
        hold.setSingleShot(true);
        connect(&hold,&QTimer::timeout,this,[this]{showHeld();});
    }
    bool available()const{return ready && client;}
    bool visiblePan(){
        if(!ready)discover();
        for(const auto &p:panes)if(p.widget && p.widget->isVisible())return true;
        return false;
    }
    void update(const Snapshot &s,bool force=false){
        if(!ready)discover();
        bool change=force || s.revision!=snapshot.revision;
        snapshot=s;
        if(!change)return;
        if(pressed && (snapshot.spots.isEmpty() || force))abandon();
        if(!s.enabled)glyphs.clear();
        for(auto &p:panes)if(p.widget){
            p.revision=-1;
            if(snapshot.spots.isEmpty() || force)p.labels.clear();
            if(p.widget->isVisible())p.widget->update();
        }
    }
    bool tune(const Spot &s,uint rx,bool split=false){
        if(!available() || rx>1 || now()-s.seen>=cfg.minutes*60 ||
           s.hz<100000 || s.hz>60000000 || client->thread()!=thread())return false;
        bool current=false;
        for(const auto &item:snapshot.spots)if(item.hz==s.hz && item.call==s.call){current=true;break;}
        if(!current || client->metaObject()->indexOfMethod("setVfoFrequency(QObject*,uint,qlonglong)")<0)return false;
        if(split && (rx || !s.offset || band(s.hz)!=band(s.hz+s.offset) ||
            client->metaObject()->indexOfMethod("setSplit(QObject*,uchar)")<0))return false;
        auto set=[this](uint r,qlonglong f){
            return QMetaObject::invokeMethod(client,"setVfoFrequency",Qt::DirectConnection,
                Q_ARG(QObject*,this),Q_ARG(uint,r),Q_ARG(qlonglong,f));
        };
        if(!set(rx,s.hz))return false;
        if(!split)return true;
        uchar on=1;
        return set(1,s.hz+s.offset) && QMetaObject::invokeMethod(client,"setSplit",Qt::DirectConnection,
                Q_ARG(QObject*,this),Q_ARG(uchar,on));
    }
};
}

// Offline feasibility test. Injects synthetic frames and tuning events only in the loopback fixture.
#include <QApplication>
#include <QGenericPlugin>
#include <QOpenGLWidget>
#include <QOpenGLPaintDevice>
#include <QTimer>
#include <QDebug>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QTouchEvent>
#include <QTouchDevice>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QScopedValueRollback>
#include <cstdlib>

struct View { qlonglong center; int span; };
struct Spot { qlonglong hz; const char *call; int brightness; };
constexpr Spot spots[]={{14061500,"JA1ABC",255},{14086500,"DL5XYZ",165},
                        {7000000,"W6XYZ",255},{7050000,"K3LR",165}};

class Probe : public QGenericPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "probe.json")
    QPointer<QObject> client;
    View view[2]{};
    bool painting=false, active=false;
    int step=0;
    bool menuTest=false;
    bool hdmi=false;
    const char *names[4]={"single","dual","shift","zoom"};
    void check(bool ok,const char *what) {
        if(!ok) {qCritical()<<"FAILED"<<what; std::_Exit(2);}
    }
public:
    QObject *create(const QString &, const QString &) override {
        if(qApp->platformName()!="offscreen" || !qApp->arguments().contains("ip=127.0.0.44") ||
           qgetenv("DX_RESULT").isEmpty()) return nullptr;
        qApp->installEventFilter(this);
        menuTest=qEnvironmentVariableIsSet("DX_MENU_TEST");
        hdmi=qApp->arguments().contains("PAN");
        if(hdmi)menuTest=false;
        if(qEnvironmentVariableIsSet("DX_HOLD_ONLY"))step=1;
        if(menuTest) { names[2]="fn-open"; names[3]="fn-closed"; }
        QTimer::singleShot(5000,this,[this]{
            qApp->removeEventFilter(this);
            check(client,"QKSvrClient");
            check(connect(client,SIGNAL(spectrumBufferChanged(uint,int,qlonglong,QVector<float>)),
                          this,SLOT(frame(uint,int,qlonglong))),"frame signal");
            qInfo()<<"PROBE"<<qVersion()<<qApp->platformName();
            for(auto w:qApp->allWidgets()) if(w->inherits("OglRxPan")) {
                w->installEventFilter(this);
                qInfo()<<"PAN"<<w->objectName()<<w->property("receiver")<<w->testAttribute(Qt::WA_AlwaysStackOnTop);
            }
            active=qgetenv("DX_APP_TEST").isEmpty();
            if(hdmi){
                // The offscreen fixture has no physical hotplug event.
                for(auto w:qApp->topLevelWidgets())if(w->inherits("QMainWindow")){
                    w->resize(1024,600);w->show();
                }
            }
            request();
        });
        return new QObject(this);
    }
    bool eventFilter(QObject *o,QEvent *e) override {
        if(!client && o->inherits("QKSvrClient")) {
            client=o;
            auto m=o->metaObject();
            for(int i=m->methodOffset();i<m->methodCount();i++){
                auto s=m->method(i).methodSignature();
                if(s.contains("spectrumBuffer")||s.contains("PanFixed")||s.contains("PanCenter")||
                   s.toLower().contains("split") || s.toLower().contains("transmit") ||
                   s.toLower().contains("vfofrequency") || s.toLower().contains("ptt"))
                    qInfo()<<"API"<<s<<m->method(i).typeName()<<m->method(i).parameterNames();
            }
        }
        if(!active || painting || e->type()!=QEvent::Paint || !o->inherits("OglRxPan")) return false;
        auto w=qobject_cast<QOpenGLWidget*>(o);
        if(!w) return false;
        uint rx=w->property("receiver").toUInt();
        if(rx>1 || !w->isValid() || !view[rx].span) return false;
        QScopedValueRollback<bool> guard(painting,true);
        QCoreApplication::sendEvent(o,e); // native spectrum first
        w->makeCurrent();
        int span=0,fixed=0;
        qlonglong center=0,vfo=0;
        check(QMetaObject::invokeMethod(client,"getPanSpan",Qt::DirectConnection,Q_RETURN_ARG(int,span),Q_ARG(uint,rx)),"span");
        check(QMetaObject::invokeMethod(client,"getCtrFrequency",Qt::DirectConnection,Q_RETURN_ARG(qlonglong,center),Q_ARG(uint,rx)),"ctr");
        check(QMetaObject::invokeMethod(client,"getVfoFrequency",Qt::DirectConnection,Q_RETURN_ARG(qlonglong,vfo),Q_ARG(uint,rx)),"vfo");
        check(QMetaObject::invokeMethod(client,"getPanFixedTune",Qt::DirectConnection,Q_RETURN_ARG(int,fixed),Q_ARG(uint,rx)),"fixed");
        qInfo()<<"STATE"<<names[step]<<rx<<span<<center<<vfo<<fixed;
        QOpenGLPaintDevice device(w->size());
        QPainter p(&device);
        p.setFont(QFont("DejaVu Sans",11,QFont::Bold));
        for(auto spot:spots) {
            int x=qRound(w->width()*(0.5+double(spot.hz-(center?center:view[rx].center))/(span?span:view[rx].span)));
            if(x<40 || x>w->width()-40) continue;
            QRect label(x-40,37,80,22);
            p.setPen(Qt::black);
            for(auto delta:{QPoint(-1,0),QPoint(1,0),QPoint(0,1),QPoint(0,-1)})
                p.drawText(label.translated(delta),Qt::AlignCenter,spot.call);
            int b=spot.brightness;
            p.setPen(QColor(b,b,b));
            p.drawText(label,Qt::AlignCenter,spot.call);
            qInfo()<<"LABEL"<<names[step]<<rx<<spot.call<<x;
        }
        p.end();
        w->doneCurrent();
        return true;
    }
private slots:
    void frame(uint rx,int span,qlonglong center){
        check(rx<2 && span>0,"view");
        view[rx]={center,span};
        qInfo()<<"FRAME"<<names[step]<<rx<<span<<center;
    }
private:
    void request() {
        if(menuTest && step>=2) {
            QWidget *button=nullptr;
            for(auto w:qApp->allWidgets())
                if(w->isVisible() && w->objectName()=="b_FN") button=w;
            check(button,"visible Fn");
            const QPoint global=button->mapToGlobal(button->rect().center());
            QPointer<QWidget> target=qApp->widgetAt(global);
            if(!target) target=button;
            check(target==button || button->isAncestorOf(target),"Fn hit");
            auto pt=target->mapFromGlobal(global);
            auto window=target->window()->mapFromGlobal(global);
            QMouseEvent press(QEvent::MouseButtonPress,pt,window,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QCoreApplication::sendEvent(target,&press);
            QTimer::singleShot(60,this,[=]{
                check(target,"Fn release");
                QMouseEvent release(QEvent::MouseButtonRelease,pt,window,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
                QCoreApplication::sendEvent(target,&release);
                QTimer::singleShot(750,this,[this]{
                    if(step==2 && qEnvironmentVariableIsSet("DX_APP_TEST")){
                        auto dx=visible("dxButton");
                        bool pinned=qEnvironmentVariableIsSet("DX_PINNED_FN");
                        if(pinned){
                            // Offline stand-ins for the three other buttons on the LCD.
                            dx->setGeometry(visible("b_FN_4")->geometry());
                            for(int i:{1,2,7}){
                                auto b=new QPushButton(i==1?"FT8":i==2?"PAT":"K4 GAMES",dx->parentWidget());
                                b->setStyleSheet(dx->styleSheet());
                                b->setGeometry(visible("b_FN_"+QString::number(i))->geometry());
                                b->show();
                            }
                        }
                        QTimer::singleShot(100,this,[this,dx,pinned]{
                            int slot=pinned?3:1;
                            check(dx->geometry()==visible("b_FN_"+QString::number(slot))->geometry(),"first free Fn position");
                            check(dx->parentWidget()->childAt(dx->geometry().center())==dx,"Fn hit target");
                            qInfo()<<"FN SLOT"<<slot;
                            render();
                        });
                    }else render();
                });
            });
            return;
        }
        int mode=step==0?0:2;
        const uint display=hdmi?1:0;
        for(uint rx:{0u,1u}) {
            qlonglong vfo=rx?7025000:14074000;
            qlonglong center=vfo+(!rx && step==2?5000:0);
            int span=rx?100000:(step==3?80000:50000);
            int fixed=step==2;
            for(auto pair:{qMakePair(QByteArray("setPanFixedTune"),fixed),qMakePair(QByteArray("setPanSpan"),span)})
                check(QMetaObject::invokeMethod(client,pair.first.constData(),Qt::DirectConnection,Q_ARG(QObject*,this),Q_ARG(uint,rx),Q_ARG(int,pair.second)),"pan setting");
            check(QMetaObject::invokeMethod(client,"setVfoFrequency",Qt::DirectConnection,Q_ARG(QObject*,this),Q_ARG(uint,rx),Q_ARG(qlonglong,vfo)),"set vfo");
            check(QMetaObject::invokeMethod(client,"setCtrFrequency",Qt::DirectConnection,Q_ARG(QObject*,this),Q_ARG(uint,rx),Q_ARG(qlonglong,center)),"set center");
            if(hdmi)check(QMetaObject::invokeMethod(client,"setPanWaterfallHeight",Qt::DirectConnection,
                Q_ARG(QObject*,this),Q_ARG(uint,rx),Q_ARG(uint,display),Q_ARG(int,step?35:60)),"HDMI waterfall");
        }
        check(QMetaObject::invokeMethod(client,"setPanDisplayMode",Qt::DirectConnection,Q_ARG(QObject*,this),
              Q_ARG(uint,0),Q_ARG(uint,display),QGenericArgument("pan_display",&mode)),"display");
        QTimer::singleShot(hdmi?1800:750,this,[this]{render();});
    }
    int waitingForFeed=0;
    void render() {
        // The PAN socket connects only after the fixture shows the window.
        // Allow the LCD process to deliver its first snapshot under emulation.
        if(hdmi && !step && !qApp->property("dxSpotCount").toInt()){
            check(++waitingForFeed<=100,"HDMI spot snapshot");
            QTimer::singleShot(100,this,[this]{render();});
            return;
        }
        int seen=0;
        for(auto w:qApp->allWidgets()) {
            if(!w->inherits("OglRxPan") || !w->isVisible()) continue;
            uint rx=w->property("receiver").toUInt();
            check(rx<2,"receiver");
            seen|=1<<rx;
            qInfo()<<"VIEW"<<names[step]<<w->objectName()<<w->geometry();
            int span=rx?100000:(!menuTest && step==3?80000:50000);
            qlonglong ctr=rx?7025000:(!menuTest && step==2?14079000:14074000);
            QVector<float> data(1024,-108);
            for(int i=0;i<1024;i++) {
                data[i]+=((i*19+step*7)%11);
                for(auto spot:spots) {
                    double delta=(ctr-spot.hz)*1024.0/span+(i-512);
                    data[i]+=qMax(0.,36.-qAbs(delta)*3);
                }
            }
            check(QMetaObject::invokeMethod(client,"spectrumBufferChanged",Qt::DirectConnection,
                Q_ARG(uint,rx),Q_ARG(int,span),Q_ARG(qlonglong,ctr),Q_ARG(QVector<float>,data)),"inject");
            QMetaObject::invokeMethod(w,"updatePanadapterDisplay");
            w->update();
        }
        check(seen==(step?3:1),"visible receivers");
        qputenv("DX_FRAME",qgetenv("DX_RESULT")+"/"+names[step]+".png");
        QTimer::singleShot(150,this,[this]{advance();});
    }
    QWidget *visible(QString name){
        for(auto w:qApp->allWidgets())if(w->isVisible() && w->objectName()==name)return w;
        qCritical()<<"Not visible"<<name;
        std::_Exit(2);
    }
    void click(QString name){
        auto b=qobject_cast<QPushButton*>(visible(name));
        check(b && b->isEnabled(),"button");
        b->click();
    }
    void capture(QString name){
        auto w=visible("dxPanel");
        const QRect safe(22,36,980,540);
        for(auto child:w->findChildren<QWidget*>()){
            if(!child->isVisible() || (!qobject_cast<QLabel*>(child) && !qobject_cast<QAbstractButton*>(child)
               && !qobject_cast<QLineEdit*>(child) && !qobject_cast<QPlainTextEdit*>(child)))continue;
            QRect r(child->mapTo(w,QPoint()),child->size());
            if(!safe.contains(r))qCritical()<<name<<child<<r;
            check(safe.contains(r),"K4 LCD bezel");
        }
        check(w->grab().save(QString::fromUtf8(qgetenv("DX_RESULT"))+"/"+name+".png"),"save app page");
        qInfo()<<"PAGE"<<name;
    }
    void tap(QString pane,Qt::MouseButton button){
        auto w=visible(pane);
        QPoint local(qRound(w->width()*.25),34);
        auto global=w->mapToGlobal(local);
        auto window=w->mapTo(w->window(),local);
        QMouseEvent down(QEvent::MouseButtonPress,local,window,global,button,button,Qt::NoModifier);
        QMouseEvent up(QEvent::MouseButtonRelease,local,window,global,button,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(w,&down);
        QCoreApplication::sendEvent(w,&up);
    }
    void finger(QWidget *w,QEvent::Type type,int x=105){
        static QTouchDevice device;
        device.setType(QTouchDevice::TouchScreen);
        device.setCapabilities(QTouchDevice::Position);
        auto state=type==QEvent::TouchBegin?Qt::TouchPointPressed:
                   type==QEvent::TouchUpdate?Qt::TouchPointMoved:Qt::TouchPointReleased;
        QTouchEvent::TouchPoint point(7);
        QPoint pos(x,34);
        point.setState(state);point.setPos(pos);point.setStartPos({105,34});
        point.setScreenPos(w->mapToGlobal(pos));point.setScenePos(w->mapTo(w->window(),pos));
        QTouchEvent event(type,&device,Qt::NoModifier,state,{point});
        QCoreApplication::sendEvent(w,&event);
        check(event.isAccepted(),"touch consumed");
    }
    void testTouch(){
        auto w=visible("ogl_RX_PAN_DUAL_B");
        check(w->testAttribute(Qt::WA_AcceptTouchEvents),"direct touch enabled");
        finger(w,QEvent::TouchBegin);finger(w,QEvent::TouchUpdate,143);finger(w,QEvent::TouchEnd);
        finger(w,QEvent::TouchBegin);finger(w,QEvent::TouchCancel);
        finger(w,QEvent::TouchBegin);
        QTimer::singleShot(850,this,[=]{
            capture("touch-hold");
            bool correct=false;
            for(auto l:visible("dxPanel")->findChildren<QLabel*>())
                if(l->isVisible() && l->text().startsWith("W6XYZ "))correct=true;
            check(correct,"SUB touch details");
            finger(w,QEvent::TouchEnd);
            click("dxBack");
            testHold();
        });
    }
    void testHold(){
        auto w=visible("ogl_RX_PAN_DUAL_A");
        QPoint local(105,34);
        auto global=w->mapToGlobal(local),window=w->mapTo(w->window(),local);
        QMouseEvent down(QEvent::MouseButtonPress,local,window,global,Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QCoreApplication::sendEvent(w,&down);
        QTimer::singleShot(850,this,[=]{
            QMouseEvent up(QEvent::MouseButtonRelease,local,window,global,Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(w,&up);
            capture("hold");
            click("dxSplit");
            capture("confirm");
            click("dxBack");
            tap("ogl_RX_PAN_DUAL_A",Qt::LeftButton);
            auto sub=visible("ogl_RX_PAN_DUAL_B");
            finger(sub,QEvent::TouchBegin);finger(sub,QEvent::TouchEnd);
            if(qEnvironmentVariableIsSet("DX_CONFIRM_TEST")){
                tap("ogl_RX_PAN_DUAL_A",Qt::RightButton);
                click("dxSplit");click("dxSplit");
                qInfo()<<"EXPLICIT SPLIT TEST";
            }
            QTimer::singleShot(1500,[]{qInfo()<<"COMPLETE";std::_Exit(0);});
        });
    }
    void advance() {
        if(!qgetenv("DX_FRAME").isEmpty()) {
            QTimer::singleShot(100,this,[this]{advance();});
            return;
        }
        if(hdmi && step==1){
            tap("ogl_RX_PAN_DUAL_A",Qt::RightButton);
            capture("external-details");click("dxBack");
            tap("ogl_RX_PAN_DUAL_A",Qt::LeftButton);
            tap("ogl_RX_PAN_DUAL_B",Qt::LeftButton);
            QTimer::singleShot(1500,[]{qInfo()<<"HDMI COMPLETE";std::_Exit(0);});
            return;
        }
        if(!menuTest && (step==1 || step==3)) {
            for(auto w:qApp->allWidgets()) {
                if(!w->inherits("OglRxPan") || !w->isVisible()) continue;
                uint rx=w->property("receiver").toUInt();
                for(int x:{w->width()/4,w->width()*3/4}) {
                    check(w->parentWidget()->childAt(w->pos()+QPoint(x,60))==w,"hit test");
                    qInfo()<<"TUNE"<<rx<<x;
                    check(QMetaObject::invokeMethod(w,"setNewVFOFrequency",Qt::DirectConnection,
                        Q_ARG(uint,rx),Q_ARG(int,x)),"tuning");
                }
            }
        }
        if(qEnvironmentVariableIsSet("DX_APP_TEST")){
            if(step==2){
                click("dxButton");
                capture("spots");
                click("dxUpdateUsb");capture("update");click("dxCheckUsb");click("dxCancelUsb");
                click("dxUninstall");capture("uninstall");click("dxCancelRemove");
                click("dxUninstall");click("dxBack");
                auto scroll=qobject_cast<QScrollBar*>(visible("dxSpotScroll"));
                check(scroll && scroll->maximum()==20 && scroll->value()==0,"spot scrollbar range");
                check(QRect(22,36,980,540).contains(QRect(scroll->mapTo(visible("dxPanel"),{}),scroll->size())),"scrollbar bezel");
                click("dxNext");check(scroll->value()==10,"spot next page");
                scroll->setValue(12);click("dxPrev");check(scroll->value()==2,"spot previous page");
                scroll->setValue(0);
                click("dxRow0");capture("details");click("dxBack");
                click("dxTab1");capture("connection");
                click("Login callsign");capture("keyboard");click("dxDone");
                click("dxTab2");capture("filters");
                click("dxTab5");capture("location");
                click("dxCountries");capture("countries");click("dxBack");
                click("dxStates");capture("states");click("dxFindArea");capture("area-keyboard");
                click("dxBack");click("dxBack");
                click("dxTab4");capture("raw");
                check(visible("dxTerminal")->property("plainText").toString().contains("FT8"),"unfiltered raw");
                click("dxPause");click("dxPause");
                click("dxTab3");capture("lists");
                click("dxLoad");capture("usb");click("dxBack");
                click("dxSave");click("dxBack");
            }else if(step==3 || qEnvironmentVariableIsSet("DX_HOLD_ONLY")){
                tap("ogl_RX_PAN_DUAL_A",Qt::RightButton);
                capture("right-click");click("dxBack");
                testTouch();
                return;
            }
        }
        if(step==3) {
            QTimer::singleShot(1500,[]{qInfo()<<"COMPLETE";std::_Exit(0);});
        } else {
            ++step;
            request();
        }
    }
};
#include "probe.moc"

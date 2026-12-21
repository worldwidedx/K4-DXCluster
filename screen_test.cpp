#include "panel.h"
#include "fnrow.h"
#include "dxbutton.h"
#include <QStyleOptionSlider>
#include <cassert>
using namespace dx;
namespace dx {
struct PanelTest {
    static void verified(Panel &panel){
        panel.updateResult("READY v1.2.0 "+QString(64,'a'));
    }
};
}
// Exercise the real shared row and DX button, with stand-ins for other apps.
static void checkFnSlots(){
    struct App:K4FnApp {
        QWidget *button=nullptr;
        bool cluster=false;
        QWidget *createButton(QWidget *fn,QWidget *row,QWidget *,int)override{
            return button=cluster?new DxButton(fn,row):new QPushButton(row);
        }
    };
    for(int occupied=0;occupied<7;++occupied){
        QWidget lcd;
        lcd.resize(1024,600);
        QWidget fn(&lcd),band(&lcd),toolbar(&lcd);
        fn.setGeometry(155,450,856,58);
        band.move(155,384);toolbar.move(155,528);
        QHBoxLayout layout(&fn);
        layout.setContentsMargins(0,0,0,0);
        for(int i=0;i<7;++i)layout.addWidget(new QPushButton(&fn));
        App previous[6],dx;
        dx.cluster=true;
        QVector<FnEntry> apps;
        for(int i=0;i<occupied;++i)apps.append(FnEntry{&previous[i],0});
        apps.append(FnEntry{&dx,0});
        FnRow row(&fn,&band,&toolbar,apps,"testRow");
        auto settle=[](){for(int i=0;i<4;++i)QApplication::processEvents();};
        lcd.show();settle();
        for(int i=0;i<=occupied;++i){
            auto button=i==occupied?dx.button:previous[i].button;
            assert(button && button->isVisible());
            assert(button->geometry()==layout.itemAt(i)->widget()->geometry());
            assert(lcd.childAt(button->mapTo(&lcd,button->rect().center()))==button);
            if(i)assert(button->x()>previous[i-1].button->geometry().right());
        }
        if(!occupied)continue;
        auto moved=previous[occupied-1].button;
        auto right=layout.itemAt(6)->widget()->geometry();
        auto gap=layout.itemAt(occupied-1)->widget()->geometry();
        auto verifyGap=[&]{
            settle();
            assert(moved->geometry()==right && dx.button->geometry()==gap);
            assert(lcd.childAt(dx.button->mapTo(&lcd,dx.button->rect().center()))==dx.button);
            assert(lcd.childAt(moved->mapTo(&lcd,moved->rect().center()))==moved);
            for(int i=0;i<occupied-1;++i)assert(previous[i].button->geometry()==layout.itemAt(i)->widget()->geometry());
        };
        moved->setGeometry(right);verifyGap();
        fn.hide();settle();fn.show();settle();
        QTimer::singleShot(0,moved,[=]{moved->setGeometry(right);});
        verifyGap();
        if(occupied==3)assert(lcd.grab().save(QDir(qApp->arguments().at(1)).filePath("fn-gap.png")));
        moved->setGeometry(gap);settle();
        assert(dx.button->geometry()==layout.itemAt(occupied)->widget()->geometry());
    }
    puts("PASS Fn slots 1 through 7, right-pinned app, leftmost gap, reopen, positions and hit targets");
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    assert(app.platformName()=="offscreen" && argc==2);
    checkFnSlots();
    QDir result(argv[1]);
    QWidget lcd;
    lcd.resize(1024,600);
    Mailbox box;
    Feed feed(box);feed.init();
    Overlay radio(&lcd);
    radio.cfg.login="K4TEST";
    radio.cfg.host="k2can.us";radio.cfg.port=7373;
    auto &v=radio.snapshot;
    v.revision=1;v.enabled=true;v.ready=true;v.status="Receiving";
    v.raw=QStringList{"Welcome to the test node","> SH/DX"};
    Countries countries;
    for(auto call:QStringList{"JA1ABC","W6XYZ","VE7DX","K3LR","DL5XYZ","F5ABC","VK2XYZ","EA5DX","ZL2ABC","VE2XYZ","G4XYZ"}){
        int i=v.spots.size();
        Spot s;s.seen=QDateTime::currentSecsSinceEpoch()-i*65;s.call=call;
        s.by=i%2?"VE7XX":"K6ABC";s.region=i%2?"BC":"CA";
        s.country=countries.lookup(s.call).name;s.origin=countries.lookup(s.by).name;
        s.hz=14061500-i*2100;s.mode=i%3?"CW":"Phone";s.note=i%2?"CQ DX":"UP 2";s.offset=i%2?0:2000;
        v.spots.append(s);v.raw.append("DX de "+s.by+":    "+frequency(s.hz)+"   "+s.call+"    "+s.mode+"   "+s.note);
    }
    v.stored=v.spots.size();v.reports=v.stored;v.regions=v.stored;
    Panel panel(&lcd,radio,&feed);
    auto hit=[&](QString name){
        auto b=panel.findChild<QAbstractButton*>(name);
        if(!b || !b->isVisible() || !b->isEnabled())qFatal("Missing %s",qPrintable(name));
        b->click();
    };
    auto edit=[&](QString key,QString value){
        hit(key);auto e=panel.findChild<QLineEdit*>();assert(e && e->isVisible());e->setText(value);hit("dxDone");
    };
    auto snapshot=[&](QString name){
        for(auto child:panel.findChildren<QWidget*>()){
            if(!child->isVisible() || (!qobject_cast<QLabel*>(child) && !qobject_cast<QAbstractButton*>(child)
                && !qobject_cast<QLineEdit*>(child) && !qobject_cast<QPlainTextEdit*>(child)
                && !qobject_cast<QScrollBar*>(child)))continue;
            QRect r(child->mapTo(&panel,QPoint()),child->size());
            if(!QRect(22,36,980,540).contains(r))qFatal("bezel: %s",qPrintable(child->objectName()));
        }
        assert(panel.grab().save(result.filePath(name+".png")));
    };
    panel.open();
    auto scroll=panel.findChild<QScrollBar*>("dxSpotScroll");
    auto row=[&](int i){return static_cast<Line*>(panel.findChild<QPushButton*>("dxRow"+QString::number(i)));};
    auto firstCall=[&]{return row(0)->values.at(1);};
    assert(scroll && scroll->isVisible() && scroll->maximum()==1 && scroll->pageStep()==10);
    assert(scroll->width()==19 && row(0)->geometry().right()<scroll->x());
    hit("dxNext");assert(firstCall()=="W6XYZ" && row(9)->values.at(1)=="G4XYZ");
    hit("dxPrev");assert(firstCall()=="JA1ABC");
    const auto original=v.spots;
    for(int i=0;i<35;++i){
        Spot extra=original.last();extra.call="N"+QString::number(i)+"DX";v.spots.append(extra);
    }
    v.stored=v.reports=v.spots.size();
    ++v.revision;panel.refresh();snapshot("spots");
    auto install=panel.findChild<QPushButton*>("dxInstallUsb");
    hit("dxUpdateUsb");snapshot("update");assert(install && !install->isEnabled());
    PanelTest::verified(panel);assert(install->isEnabled());snapshot("update-ready");
    hit("dxCheckUsb");assert(!install->isEnabled());hit("dxCancelUsb");
    hit("dxUpdateUsb");PanelTest::verified(panel);hit("dxInstallUsb");
    assert(!install->isEnabled());hit("dxBack");
    puts("PASS USB update, confirmation, retry, Cancel, Back and offscreen install blocked");
    hit("dxUninstall");snapshot("uninstall");hit("dxCancelRemove");
    hit("dxUninstall");hit("dxBack");
    hit("dxUninstall");hit("dxConfirmRemove");hit("dxBack");
    assert(scroll->isVisible() && scroll->value()==0);
    puts("PASS uninstall confirmation, Cancel, Back, and offscreen removal blocked");
    QStyleOptionSlider opt;
    opt.initFrom(scroll);opt.orientation=Qt::Vertical;opt.minimum=0;opt.maximum=scroll->maximum();
    opt.pageStep=scroll->pageStep();opt.singleStep=1;opt.sliderPosition=opt.sliderValue=0;
    auto thumb=scroll->style()->subControlRect(QStyle::CC_ScrollBar,&opt,QStyle::SC_ScrollBarSlider,scroll);
    auto drag=[&](QEvent::Type type,QPoint pos){
        QMouseEvent e(type,pos,scroll->mapToGlobal(pos),type==QEvent::MouseMove?Qt::NoButton:Qt::LeftButton,
                      type==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(scroll,&e);
    };
    drag(QEvent::MouseButtonPress,thumb.center());
    assert(scroll->isSliderDown());
    drag(QEvent::MouseMove,QPoint(9,scroll->height()-5));
    drag(QEvent::MouseButtonRelease,QPoint(9,scroll->height()-5));
    assert(scroll->value()==36 && row(9)->values.at(1)=="N34DX");
    QPoint pos=row(0)->rect().center();
    QWheelEvent wheel(pos,row(0)->mapToGlobal(pos),QPoint(),QPoint(0,120),Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);
    QApplication::sendEvent(row(0),&wheel);
    assert(scroll->value()<36 && firstCall()==v.spots.at(scroll->value()).call);
    scroll->setValue(5);hit("dxNext");assert(scroll->value()==15);hit("dxPrev");
    assert(scroll->value()==5 && firstCall()=="F5ABC");
    hit("dxFreeze");
    auto fresh=original.first();fresh.call="ZL3DX";v.spots.prepend(fresh);++v.revision;panel.refresh();
    scroll->setValue(7);assert(firstCall()=="EA5DX" && scroll->maximum()==36);
    hit("dxRow0");
    bool correct=false;
    for(auto l:panel.findChildren<QLabel*>())if(l->isVisible() && l->text().startsWith("EA5DX "))correct=true;
    assert(correct);hit("dxBack");assert(scroll->value()==7);
    hit("dxFreeze");assert(scroll->maximum()==37 && scroll->value()==8 && firstCall()=="EA5DX");
    v.spots.removeFirst();++v.revision;panel.refresh();
    assert(scroll->value()==7 && firstCall()=="EA5DX");
    v.spots=original.mid(0,10);++v.revision;panel.refresh();
    assert(!scroll->isVisible() && scroll->value()==0 && firstCall()=="JA1ABC");
    while(v.spots.size()<5000){
        auto extra=original.last();extra.call="N"+QString::number(v.spots.size())+"DX";
        v.spots.append(extra);
    }
    ++v.revision;panel.refresh();
    row(0)->setDown(true);scroll->setValue(scroll->maximum());
    assert(!row(0)->isDown() && firstCall()=="N4990DX" && row(9)->values.at(1)=="N4999DX");
    v.spots.clear();++v.revision;panel.refresh();
    assert(!scroll->isVisible() && !row(0)->isVisible() && scroll->maximum()==0);
    v.spots=original;v.stored=v.reports=original.size();++v.revision;panel.refresh();
    puts("PASS spot scrollbar, thumb drag, wheel, paging, paused navigation, row details, live updates and shrink");
    hit("dxRow0");snapshot("details");hit("dxBack");
    hit("dxTab4");snapshot("raw");hit("dxPause");hit("dxPause");
    hit("dxTab2");snapshot("filters");hit("dxTab3");snapshot("lists");
    hit("dxLoad");snapshot("usb");hit("dxBack");
    Config old;
    old.rxCountries="USA, Canada;Japan,KL,XX";old.rxStates="CA NV; BC";
    assert(AreaSelection(old,false).selected==QStringList({"US","VE","JA","KL","XX"}));
    assert(AreaSelection(old,true).selected==QStringList({"CA","NV","BC"}));
    assert(areaList(true).size()==64 && areaList(false).size()>300);
    hit("dxTab5");hit("dxCountries");snapshot("countries");
    hit("dxAreaNext");hit("dxAreaPrev");hit("dxAll");
    auto first=static_cast<Line*>(panel.findChild<QPushButton*>("dxArea0"));
    assert(first->selected);hit("dxArea0");assert(!first->selected);
    hit("dxAreaNext");assert(first->selected);hit("dxNone");assert(!first->selected);
    auto select=[&](QString query,QString title){
        edit("dxFindArea",query);
        auto row=static_cast<Line*>(panel.findChild<QPushButton*>("dxArea0"));
        assert(row->isVisible() && row->values.at(1)==title && !row->selected);
        hit("dxArea0");assert(row->selected);
    };
    select("US","United States (US)");select("Canada","Canada (VE)");
    snapshot("country-search");hit("dxAreasDone");
    hit("dxStates");hit("dxFindArea");snapshot("area-keyboard");hit("dxBack");
    select("CA","California (CA)");select("Nevada","Nevada (NV)");select("BC","British Columbia (BC)");
    hit("dxResetArea");snapshot("states");hit("dxAreasDone");
    hit("dxStates");hit("dxNone");hit("dxBack");
    snapshot("location");
    hit("dxTab1");snapshot("nodes");
    edit("dxSearch","VE7CC");hit("dxNode0");hit("dxFavorite");hit("dxResetSearch");
    edit("dxNew","cluster.example");edit("Node name","My node");edit("Port","9000");hit("dxFavorite");
    hit("Login callsign");snapshot("keyboard");hit("dxBack");hit("dxSave");
    Config saved;
    assert(saved.settings(false) && saved.endpoint()=="cluster.example:9000");
    assert(saved.favorites.size()==2 && saved.custom.value(saved.endpoint())=="My node");
    assert(saved.rxStates=="CA, NV, BC" && saved.rxCountries=="US, VE");
    Location picked(saved);
    assert(picked.accepts(countries.lookup("VE7XX"),"BC"));
    assert(picked.accepts(countries.lookup("K6ABC"),"CA"));
    assert(!picked.accepts(countries.lookup("JA1ABC"),"CA"));
    assert(!picked.accepts(countries.lookup("K6ABC"),""));
    hit("dxTab5");hit("dxClearArea");hit("dxSave");
    assert(saved.settings(false) && saved.rxCountries.isEmpty() && saved.rxStates.isEmpty());
    hit("dxTab1");
    hit("dxScope");hit("dxScope");snapshot("custom");
    hit("dxRemove");hit("dxSave");
    assert(saved.settings(false) && saved.custom.isEmpty() && saved.favorites.size()==1);
    puts("PASS bezel, all pages, paging, search, favorites, custom nodes, multi-select location, legacy filters and keyboard");
}

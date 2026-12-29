#include "feed.h"
#include "labels.h"
#include "directory.h"
#include <QApplication>
#include <cassert>
#include <QTcpServer>
using namespace dx;
static void checkLines(const QVector<Label> &labels,int bottom,qint64 center,int span,int width){
    auto strokes=leaders(labels,bottom);
    QSet<int> ends;
    for(const auto &r:strokes){
        assert(r.width()==1 && r.height()>0 && r.bottom()<bottom-2);
        bool anchored=false;
        for(const auto &l:labels){
            assert(!l.box.adjusted(-1,-1,1,1).intersects(r));
            double x=width*(.5+double(l.spot.hz-center)/span);
            if(r.x()==qRound(x) && r.top()>l.box.bottom())anchored=true;
        }
        assert(anchored);
        if(r.bottom()==bottom-3){
            assert(!ends.contains(r.x()));
            ends.insert(r.x());
        }
    }
    for(const auto &l:labels)assert(ends.contains(l.frequencyX()));
}
static void replay(){
    Store store;
    Config cfg;
    QCache<QString,QImage> glyphs(1024*1024);
    int frames=0;
    qint64 start=86400*100;
    for(int i=0;i<36000;i++){
        int k=i%1200;
        int khz=(k%2?7000:14000)+(k*17%251);
        QString line=QString("DX de W3LPL: %1.%2 K%3DX CW CQ").arg(khz).arg(i%10).arg(k);
        Spot s;
        qint64 time=start+i/10;
        assert(parse(line,time,s));
        store.add(s,time-1800);
        if(i%150!=149)continue;
        store.expire(time-1800);
        assert(store.size()==qMin(1200,i+1));
        auto spots=store.visible(cfg,time);
        assert(spots.size()==store.size());
        for(auto center:{7125000,14125000}){
            int height=frames%3?274:132;
            int wf=frames%2?50:65;
            auto labels=place(spots,{420,height},true,wf,center,250000,time,30,&glyphs);
            assert(labels.size()<=SpectrumLayout::forPane(true,height,wf).capacity());
            checkLines(labels,height*(100-wf)/100,center,250000,420);
            for(auto &v:labels){
                assert(qAbs(v.spot.hz-center)<=125000);
                assert(v.box.bottom()<height*(100-wf)/100);
            }
            assert(glyphs.totalCost()<=1048576);
            ++frames;
        }
    }
    store.expire(start+5400);
    assert(!store.size());
    printf("PASS accelerated 60 min, 36000 reports, 1200 stations, %d pane layouts, expiry and 1 MiB glyph limit\n",frames);
}
static void externalPan(){
    auto until=[](std::function<bool()> check){
        QElapsedTimer wait;wait.start();
        while(!check() && wait.elapsed()<5000)QCoreApplication::processEvents(QEventLoop::AllEvents,20);
        assert(check());
    };
    Config cfg;
    cfg.host="node.example";cfg.minutes=45;cfg.main=false;cfg.tap=false;
    Spot a;
    assert(parse("DX de W3LPL: 14061.5 JA1ABC CW UP 2",86400,a));
    a.watched=a.worked=true;
    PanFrame received;
    PanReader reader;
    reader.changed=[&](const PanFrame &frame){received=frame;};
    reader.follow(true); // HDMI can start before the front LCD.
    QCoreApplication::processEvents();
    {
        PanSource front;
        front.publish({a},cfg);
        reader.follow(true);
        until([&]{return received.spots.size()==1;});
        assert(received.host==cfg.host && !received.main && received.sub && !received.tap && received.minutes==45);
        const auto spot=received.spots.first();
        assert(spot.call==a.call && spot.hz==a.hz && spot.seen==a.seen && spot.by==a.by &&
               spot.watched && spot.worked && spot.note==a.note && spot.offset==2000);
        cfg.main=true;cfg.sub=false;cfg.tap=true;
        front.publish(QVector<Spot>(5000,a),cfg);
        until([&]{return received.spots.size()==5000;});
        assert(received.main && !received.sub && received.tap);
        assert(!received.externalList);
        cfg.externalList=true;
        front.publish({},cfg,"Disconnected");
        until([&]{return received.spots.isEmpty();});
        assert(received.externalList && received.status=="Disconnected");
        reader.follow(false);
        front.publish({a},cfg);
        reader.follow(true);
        until([&]{return received.spots.size()==1;});
    }
    until([&]{return received.spots.isEmpty();});
    PanSource replacement;
    replacement.publish({a},cfg);
    reader.follow(true);
    until([&]{return received.spots.size()==1;});
    auto raw=received.encode();
    assert(!PanFrame{}.decode(raw.mid(4,raw.size()-5)));
    puts("PASS HDMI late join, settings, details, 5000 spots, clearing, hide/show and LCD restart");
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    assert(app.platformName()=="offscreen");
    externalPan();
    replay();
    Config cfg;
    cfg.host="127.0.0.1";cfg.login="K4TEST";
    cfg.custom["node.example:9000"]="Local";cfg.favorites.append("node.example:9000");
    cfg.rxCountries="USA, Canada";cfg.rxStates="CA NV BC";
    assert(cfg.settings(true));
    Config read;
    assert(read.settings(false) && read.login==cfg.login);
    assert(nodes(read).size()==33 && read.favorites==cfg.favorites && read.custom==cfg.custom);
    assert(read.rxCountries==cfg.rxCountries && read.rxStates==cfg.rxStates);
    Spot s;
    qint64 now=86400*100+60;
    bool history=false;
    assert(reportLine("14020.1 JA1DX 10-Apr-1970 2359Z CW <K4ZZ>",now,s,history));
    assert(history && s.seen==now-120 && s.hz==14020100 && s.by=="K4ZZ");
    assert(!reportLine("14020.1 JA1DX 31-Feb-1970 2359Z CW <K4ZZ>",now,s,history));
    assert(reportLine("CC11^14020.1^JA1DX^10-APR-1970^2359Z^CW^K4ZZ^1^^RBN^45^25^6^3^^CA^JA^K^PM95^DM14^",now,s,history));
    assert(!history && s.seen==now-120 && s.call=="JA1DX" && s.region=="CA" && s.locator=="DM14");
    Spot cc61;
    assert(reportLine("CC61^14020.1^JA1DX^10-APR-1970^2359Z^VE7XX^CQ CW^1^^RBN^2^3^45^25^BC^^VE^JA^CN89^PM95^",now,cc61,history));
    assert(cc61.by=="VE7XX" && cc61.region=="BC" && cc61.locator=="CN89" && cc61.mode=="CW");
    Store regional;
    regional.add(s,now-1800);
    auto later=s;later.by="W1ABC";later.region="NY";later.seen=now;
    regional.add(later,now-1800);
    assert(regional.visible(cfg,now).size()==1 && regional.visible(cfg,now)[0].by=="K4ZZ");
    cfg.rxCountries="Canada";assert(regional.visible(cfg,now).isEmpty());
    later.by="VE7XX";later.region="BC";later.seen=now+1;regional.add(later,now-1800);
    assert(regional.visible(cfg,now).size()==1 && regional.visible(cfg,now)[0].by=="VE7XX");
    cfg.rxStates="ON";assert(regional.visible(cfg,now).isEmpty());
    cfg.rxStates.clear();cfg.rxCountries="JA";assert(regional.visible(cfg,now).isEmpty());
    cfg.rxCountries.clear();cfg.rxStates="CA";regional.clear();
    later.region.clear();regional.add(later,now-1800);
    assert(regional.visible(cfg,now).isEmpty());
    cfg.rxStates.clear();
    puts("PASS saved directory, countries, state and province, missing location, competing spotters");
    assert(parse("DX de K3GMQ-#:  14031.02  K0RX  CW 18 dB 24 WPM CQ 2359Z FM19",now,s));
    assert(s.robot && s.mode=="CW" && s.locator=="FM19" && s.hz==14031020 && s.seen==now-120);
    assert(!parse("DX de FAKE: 10000000 BAD 0000Z",now,s));
    Store store;
    assert(store.countries.lookup("K3LR").name=="United States");
    assert(store.countries.lookup("JA1ABC").name=="Japan");
    store.add(s,now-1800);
    auto t=s;t.by="W3LPL";t.seen=now;t.hz+=100;
    store.add(t,now-1800);
    store.add(s,now-1800);
    cfg.minimum=2;
    auto spots=store.visible(cfg,now);
    assert(spots.size()==1 && spots[0].hz==t.hz);
    cfg.home="FM19";cfg.radius=50;
    assert(store.visible(cfg,now).size()==1);
    cfg.home="PM95";assert(store.visible(cfg,now).isEmpty());
    cfg.radius=0;
    assert(readLog("<EOH><CALL:4>K0RX<COMMENT:5><EOR><EOR>",store)==1);
    assert(store.visible(cfg,now)[0].worked);
    cfg.hideWorked=true;assert(store.visible(cfg,now).isEmpty());
    cfg.hideWorked=false;cfg.ignore="K0RX";assert(store.visible(cfg,now).isEmpty());
    cfg.ignore.clear();cfg.minimum=1;
    store.expire(now);assert(!store.size());
    const int bands[]={1800,3500,5300,7010,10100,14010};
    for(int b=0;b<6;++b)for(int i=0;i<1010;++i){
        s.call="A"+QString::number(i);s.hz=bands[b]*1000;
        store.add(s,now-1800);
        assert(store.size()<=1000*(b+1));
    }
    assert(store.size()==5000);
    QVector<Spot> crowd;
    for(int i=0;i<30;i++){
        s.call="K"+QString::number(i)+"DX";s.seen=now-i*50;
        s.hz=14000000;
        crowd.append(s);
    }
    for(int wf=0;wf<=100;wf+=5)for(int height:{132,196,274}){
        auto labels=place(crowd,{420,height},true,wf,14000000,50000,now,30);
            checkLines(labels,height*(100-wf)/100,14000000,50000,420);
            assert(leaders(labels,height*(100-wf)/100).size()==(labels.isEmpty()?0:1));
        assert(labels.size()==SpectrumLayout::forPane(true,height,wf).rows);
        for(int i=0;i<labels.size();++i){
            assert(labels[i].spot.call==crowd[i].call);
            assert(labels[i].box.bottom()<height*(100-wf)/100);
            for(int j=0;j<i;++j)assert(!labels[j].box.intersects(labels[i].box));
        }
    }
    for(bool dual:{true,false}){
        int w=dual?420:856;
        auto layout=SpectrumLayout::forPane(dual,274,50);
        for(int i=0;i<crowd.size();++i){
            double x=72+(w-114.)*layout.testSlot(i%layout.limit)/(layout.limit-1);
            crowd[i].hz=14000000+qRound(50000*(x/w-.5));
        }
        for(int h:{132,274}){
            auto labels=place(crowd,{w,h},dual,50,14000000,50000,now,30);
            checkLines(labels,h/2,14000000,50000,w);
            assert(labels.size()==SpectrumLayout::forPane(dual,h,50).capacity());
            for(int j=0;j<labels.size();++j)assert(labels[j].spot.call==crowd[j].call);
        }
        assert(place(crowd,{w,274},dual,50,7000000,50000,now,30).isEmpty());
    }
    puts("PASS offscreen placement, collisions, newest priority, waterfall, viewport, exact frequency strokes and stacking");
    Decoder decoder;
    QStringList lines;
    auto emitLine=[&](QByteArray l){lines.append(l);};
    decoder.consume(QByteArray::fromHex("fffb"),emitLine);
    assert(decoder.consume("\x01",emitLine).toHex()=="fffe01");
    decoder.consume(QByteArray(4096,'a')+"\r\n\x1b[32mDX de A",emitLine);
    decoder.consume("B7\a\r\n",emitLine);
    assert(lines==QStringList{"DX de AB7"});
    puts("PASS core, midnight, memory limits, config, worked status, geography, Telnet");
    Mailbox box;
    Feed feed(box);feed.init();
    QTcpServer node;
    assert(node.listen(QHostAddress::LocalHost,0));
    cfg.port=node.serverPort();
    cfg.extended=true;
    int n=0,historyRequests=0,extendedRequests=0;
    QObject::connect(&node,&QTcpServer::newConnection,[&]{
        auto c=node.nextPendingConnection();
        ++n;
        c->write("log");
        QTimer::singleShot(25,c,[c]{c->write("in: ");});
        QObject::connect(c,&QTcpSocket::readyRead,c,[&,c]{
            if(!c->canReadLine())return;
            auto command=c->readLine();
            if(command=="SET/VE7CC\r\n"){
                assert(++extendedRequests==1);
                for(int i=0;i<340;++i)c->write("node message "+QByteArray::number(i)+"\r\n");
                return;
            }
            if(command=="SH/DX\r\n"){
                assert(++historyRequests==1);
                auto stamp=QLocale::c().toString(QDateTime::currentDateTimeUtc().addSecs(-120),"dd-MMM-yyyy HHmm");
                c->write("  7099.5 W1DX "+stamp.toLatin1()+"Z SSB <W3LPL>\r\n");
                return;
            }
            assert(command=="K4TEST\r\n");
            if(n==1)c->disconnectFromHost();
            else c->write("Welcome\r\nDX de W3LPL: 14036.5 JA1ABC CW UP 2\r\n");
        });
    });
    feed.configure(cfg,true);
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&]{
        auto v=box.read();
        if(v.spots.size()<2)return;
        assert(historyRequests==1 && v.spots[1].call=="W1DX" && v.spots[1].hz==7099500);
        assert(extendedRequests==1 && v.raw.size()==300 && !v.raw.contains("node message 0"));
        assert(v.raw.contains("node message 339") && v.raw.contains("> SH/DX") && v.raw.join("").contains("W1DX"));
        assert(n==2 && v.spots[0].offset==2000 && v.spots[0].hz==14036500);
        feed.configure(cfg,false);
        assert(!box.read().enabled && box.read().spots.isEmpty());
        feed.clearRaw();
        assert(box.read().raw.isEmpty());
        puts("PASS login, reconnect, SET/VE7CC, SH/DX history, live spots, 300-line raw feed, disconnect and cache clear");
        app.quit();
    });
    timer.start(100);
    QTimer::singleShot(15000,&app,[&]{qFatal("timeout");});
    return app.exec();
}

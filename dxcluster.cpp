#include <QGenericPlugin>
#include "fnapp.h"
#include "panel.h"
#include "dxbutton.h"

class DxCluster final:public QGenericPlugin, public K4FnApp {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QGenericPluginFactoryInterface_iid FILE "dxcluster.json")
    Q_INTERFACES(K4FnApp)
    dx::Mailbox box;
    QThread worker;
    dx::Feed *feed=nullptr;
    dx::Overlay *overlay=nullptr;
    QPointer<dx::Panel> panel;
    QTimer tick;
    dx::Monitor monitor;
    dx::PanFrame latest;
    void followFrontDisplay(){
        auto reader=new dx::PanReader(this);
        reader->changed=[this](const dx::PanFrame &frame){
            latest=frame;
            monitor.apply(latest);
            auto &cfg=overlay->cfg;
            bool changed=cfg.main!=frame.main || cfg.sub!=frame.sub || cfg.tap!=frame.tap;
            cfg.main=frame.main;cfg.sub=frame.sub;cfg.tap=frame.tap;
            cfg.minutes=frame.minutes;cfg.host=frame.host;
            dx::Snapshot next;
            next.revision=overlay->snapshot.revision+1;
            next.spots=frame.spots;
            next.stored=frame.spots.size();
            next.status="External panadapter";
            overlay->update(next,changed);
            if(qApp->platformName()=="offscreen")qApp->setProperty("dxSpotCount",next.stored);
            if(panel && panel->isVisible()){
                if(next.spots.isEmpty() || monitor.active())panel->hide();
                else panel->refresh();
            }
        };
        connect(&tick,&QTimer::timeout,this,[this,reader]{
            if(latest.externalList)monitor.apply(latest);
            reader->follow(monitor.active() || overlay->visiblePan());
        });
        tick.start(500);
    }
    dx::Panel *page(QWidget *host){
        if(!panel)panel=new dx::Panel(host,*overlay,feed);
        return panel;
    }
    void shutdown(){
        tick.stop();
        delete panel.data();
        if(worker.isRunning()){
            worker.quit();
            worker.wait();
        }
    }
public:
    DxCluster(){
        if(!qApp || QByteArray(qVersion())!="5.14.2")return;
        const bool hdmi=qApp->arguments().contains("PAN");
        overlay=new dx::Overlay(this,hdmi);
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{shutdown();});
        overlay->details=[this](dx::Spot spot,uint,QWidget *host){page(host)->showDetail(spot,true);};
        if(hdmi){
            followFrontDisplay();
            return;
        }
        dx::Config config;
        if(!config.settings(false))config=dx::Config{};
        overlay->cfg=config;
        feed=new dx::Feed(box);
        feed->moveToThread(&worker);
        connect(&worker,&QThread::started,feed,[this,config]{
            feed->init(true);
            if(config.startup || config.externalList)feed->configure(config,config.startup);
        });
        connect(&worker,&QThread::finished,feed,&QObject::deleteLater);
        connect(&tick,&QTimer::timeout,this,[this]{
            overlay->update(box.read());
            if(panel && panel->isVisible())panel->refresh();
        });
        worker.start();
        tick.start(250);
    }
    ~DxCluster() override {shutdown();}
    QObject *create(const QString &,const QString &) override{return nullptr;}
    QWidget *createButton(QWidget *fn,QWidget *row,QWidget *factory,int) override{
        if(!feed)return nullptr;
        auto b=new DxButton(fn,row);
        b->setFont(factory->font());
        b->setStyleSheet(factory->styleSheet());
        connect(b,&QPushButton::clicked,fn,[this,fn]{page(fn->window())->open();});
        return b;
    }
};
#include "dxcluster.moc"

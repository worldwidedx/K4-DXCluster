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
        if(!qApp || qApp->arguments().contains("PAN") || QByteArray(qVersion())!="5.14.2")return;
        overlay=new dx::Overlay(this);
        dx::Config config;
        if(!config.settings(false))config=dx::Config{};
        overlay->cfg=config;
        feed=new dx::Feed(box);
        feed->moveToThread(&worker);
        connect(&worker,&QThread::started,feed,[this,config]{
            feed->init();
            if(config.startup)feed->configure(config,true);
        });
        connect(&worker,&QThread::finished,feed,&QObject::deleteLater);
        connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{shutdown();});
        overlay->details=[this](dx::Spot spot,uint,QWidget *host){page(host)->showDetail(spot,true);};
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
        if(!overlay)return nullptr;
        auto b=new DxButton(fn,row);
        b->setFont(factory->font());
        b->setStyleSheet(factory->styleSheet());
        connect(b,&QPushButton::clicked,fn,[this,fn]{page(fn->window())->open();});
        return b;
    }
};
#include "dxcluster.moc"

#pragma once
#include "spots.h"
#include <QDataStream>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <functional>

// The R40 runs the external panadapter in a second KUI process. The LCD
// remains the only cluster client, filter engine, log reader and settings owner.
namespace dx {
inline QString panEndpoint(){
    const auto dir=QGuiApplication::platformName()=="offscreen"?QDir::homePath():QStringLiteral("/run");
    return dir+"/k4-dxcluster-pan-v1.sock";
}

struct PanFrame {
    QVector<Spot> spots;
    bool main=true,sub=true,tap=true;
    int minutes=30;
    QString host;
    bool externalList=false;
    QString status;

    QByteArray encode() const {
        QByteArray bytes;
        QDataStream out(&bytes,QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_5_12);
        out<<quint32(0)<<main<<sub<<tap<<minutes<<host<<quint32(spots.size());
        for(const auto &s:spots){
            out<<s.call<<s.hz<<s.seen<<s.watched<<s.worked<<s.needed
               <<s.by<<s.mode<<s.country<<s.region<<s.origin<<s.locator<<s.note
               <<s.offset<<s.km<<s.reports<<s.robot<<s.estimated;
        }
        if(externalList)out<<status;
        out.device()->seek(0);
        out<<quint32(bytes.size()-4);
        return bytes;
    }
    bool decode(const QByteArray &payload){
        QDataStream in(payload);
        in.setVersion(QDataStream::Qt_5_12);
        quint32 count=0;
        in>>main>>sub>>tap>>minutes>>host>>count;
        if(count>5000 || minutes<5 || minutes>120)return false;
        spots.resize(int(count));
        for(auto &s:spots){
            in>>s.call>>s.hz>>s.seen>>s.watched>>s.worked>>s.needed
              >>s.by>>s.mode>>s.country>>s.region>>s.origin>>s.locator>>s.note
              >>s.offset>>s.km>>s.reports>>s.robot>>s.estimated;
            if(in.status()!=QDataStream::Ok || !validCall(s.call))return false;
        }
        // Legacy panadapter frames end immediately after the last spot.
        externalList=!in.atEnd();
        if(externalList)in>>status;
        return in.status()==QDataStream::Ok && in.atEnd();
    }
};

// Runs on the LCD feed thread. Retain one implicitly shared snapshot and
// coalesce further updates if the external display is still reading.
class PanSource final:public QObject {
    QLocalServer server;
    QLocalSocket *peer=nullptr;
    PanFrame latest;
    bool pending=false;
    void sendLatest(){
        if(!peer || !pending || peer->bytesToWrite())return;
        pending=false;
        peer->write(latest.encode());
    }
public:
    explicit PanSource(QObject *parent=nullptr):QObject(parent){
        server.setSocketOptions(QLocalServer::UserAccessOption);
        connect(&server,&QLocalServer::newConnection,this,[this]{
            while(server.hasPendingConnections()){
                auto next=server.nextPendingConnection();
                if(peer){peer->disconnect(this);peer->deleteLater();}
                peer=next;
                peer->setReadBufferSize(1);
                connect(peer,&QLocalSocket::disconnected,this,[this,next]{
                    if(peer==next)peer=nullptr;
                    next->deleteLater();
                });
                connect(peer,&QLocalSocket::bytesWritten,this,[this]{sendLatest();});
                pending=true;
                sendLatest();
            }
        });
        // A previous LCD may have been stopped by the radio without cleanup.
        const auto path=panEndpoint();
        if(!server.listen(path) && server.serverError()==QAbstractSocket::AddressInUseError){
            QLocalServer::removeServer(path);
            server.listen(path);
        }
    }
    void publish(const QVector<Spot> &spots,const Config &cfg,QString status={}){
        latest={spots,cfg.main,cfg.sub,cfg.tap,cfg.minutes,cfg.host,cfg.externalList,status};
        pending=true;
        sendLatest();
    }
};

class PanReader final:public QObject {
    QLocalSocket channel;
    quint32 size=0;
    void read(){
        while(channel.bytesAvailable()){
            if(!size){
                if(channel.bytesAvailable()<4)return;
                QDataStream header(&channel);
                header>>size;
                if(!size || size>16*1024*1024){channel.abort();return;}
            }
            if(channel.bytesAvailable()<size)return;
            PanFrame frame;
            if(!frame.decode(channel.read(size))){channel.abort();return;}
            size=0;
            changed(frame);
        }
    }
public:
    std::function<void(const PanFrame&)> changed;
    ~PanReader() override {channel.disconnect(this);}
    explicit PanReader(QObject *parent=nullptr):QObject(parent){
        channel.setReadBufferSize(16*1024*1024+4);
        connect(&channel,&QLocalSocket::readyRead,this,[this]{read();});
        connect(&channel,&QLocalSocket::disconnected,this,[this]{
            size=0;
            changed(PanFrame{});
        });
    }
    void follow(bool visible){
        if(!visible){
            if(channel.state()!=QLocalSocket::UnconnectedState)channel.abort();
        }else if(channel.state()==QLocalSocket::UnconnectedState){
            channel.connectToServer(panEndpoint(),QIODevice::ReadOnly);
        }
    }
};
}

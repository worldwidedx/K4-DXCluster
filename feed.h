#pragma once
#include "spots.h"
#include "panlink.h"
#include <QTcpSocket>
#include <QLocalSocket>

namespace dx {
// Decode Telnet before line framing. Reject optional negotiations, including
// echo, and discard subnegotiation and terminal styling across reads.
class Decoder {
    enum {Text,Iac,Option,Sub,SubIac,Esc,Csi} state=Text;
    uchar option=0;
    bool overflow=false;
public:
    QByteArray line;
    template<typename Emit>
    QByteArray consume(const QByteArray &data,Emit deliver) {
        QByteArray answer;
        for(uchar c:data) {
            switch(state){
            case Iac:
                if(c==250)state=Sub;
                else if(c>=251 && c<=254){option=c;state=Option;}
                else state=Text;
                continue;
            case Option:
                if(option==251 || option==253)answer.append(char(255)).append(char(option==251?254:252)).append(char(c));
                state=Text;continue;
            case Sub: if(c==255)state=SubIac;continue;
            case SubIac:state=c==240?Text:Sub;continue;
            case Esc:state=c=='['?Csi:Text;continue;
            case Csi:if(c>=64 && c<=126)state=Text;continue;
            case Text: break;
            }
            if(c==255){state=Iac;continue;}
            if(c==27){state=Esc;continue;}
            if(c=='\n'||c=='\r'){
                if(!overflow && !line.isEmpty())deliver(line);
                overflow=false;
                line.clear();
            }else if(!overflow && (c==9 || (c>=32 && c<127))){
                if(line.size()>=1024){line.clear();overflow=true;}
                else line.append(char(c));
            }
        }
        return answer;
    }
};

inline int readLog(const QByteArray &data,Store &store) {
    QSet<QString> worked,entities;
    QString call;
    int i=0;
    while((i=data.indexOf('<',i))>=0){
        int end=data.indexOf('>',++i);
        if(end<0)break;
        if(end-i>64){i=end+1;continue;}
        auto tag=data.mid(i,end-i).toUpper().split(':');
        i=end+1;
        if(tag[0]=="EOH")call.clear();
        if(tag[0]=="EOR"){
            if(validCall(call)){
                worked.insert(call);
                auto country=store.countries.lookup(call).name;
                if(!country.isEmpty())entities.insert(country);
            }
            call.clear();
            if(worked.size()>100000)return -1;
        }
        if(tag.size()<2)continue;
        bool ok=false;
        int len=tag[1].toInt(&ok);
        if(!ok || len<0 || len>data.size()-i)return -1;
        if(tag[0]=="CALL" && len<=18)call=QString::fromLatin1(data.mid(i,len)).trimmed().toUpper();
        i+=len;
    }
    if(worked.isEmpty())return 0;
    store.worked.swap(worked);
    store.entities.swap(entities);
    return store.worked.size();
}
struct Snapshot {
    QVector<Spot> spots;
    QStringList raw;
    QString partial;
    quint64 serial=0;
    bool ready=false;
    QString status="Disconnected",log="No log loaded";
    int stored=0,revision=0,reports=0,unparsed=0,regions=0;
    bool enabled=false;
    QMap<QString,QString> usbFiles;
    QString usbMessage;
    int scan=0;
};
struct Mailbox {
    QMutex lock;
    Snapshot latest;
    Snapshot read(){QMutexLocker guard(&lock);return latest;}
};

// All socket, cache, prefix and ADIF work runs in the worker event loop.
// Publish only the latest snapshot so a busy LCD never queues old updates.
class Feed final:public QObject {
    Mailbox &box;
    Config cfg;
    Snapshot state;
    std::unique_ptr<Store> store;
    QTcpSocket *socket=nullptr;
    QLocalSocket *usb=nullptr;
    PanSource *external=nullptr;
    QTimer *retry=nullptr,*deadline=nullptr;
    Decoder decoder;
    int backoff=2;
    bool logged=false,dirty=false,requested=false,rawChanged=false;
    void append(QString line){
        if(line.isEmpty())return;
        if(state.raw.size()>=300)state.raw.removeFirst();
        state.raw.append(line);
        ++state.serial;
        rawChanged=true;
    }
    qint64 now()const{return QDateTime::currentSecsSinceEpoch();}
    void publish(){
        if(dirty){
            state.spots=store->visible(cfg,now());
            state.stored=store->size();
            ++state.revision;
            dirty=false;
            if(external)external->publish(state.spots,cfg,state.status);
        }
        rawChanged=false;
        QMutexLocker guard(&box.lock);
        box.latest=state;
    }
    void status(QString text){
        state.status=text;
        if(external && cfg.externalList && !dirty)external->publish(state.spots,cfg,text);
        publish();
    }
    void close(){
        state.ready=false;
        deadline->stop();
        retry->stop();
        if(socket){
            auto *old=socket;
            socket=nullptr;
            old->disconnect(this);
            old->abort();
            old->deleteLater();
        }
    }
    void fail(QString why,bool permanent=false){
        close();
        if(permanent){state.enabled=false;store->clear();dirty=true;status(why);return;}
        int seconds=backoff;
        backoff=qMin(backoff*2,120);
        retry->start(seconds*1000);
        status(why+"  ·  retry in "+QString::number(seconds)+" s");
    }
    void login(){
        if(logged || !socket)return;
        socket->write(cfg.login.toLatin1()+"\r\n");
        logged=true;
        deadline->start(45000);
        status("Login sent");
    }
    void recent(){
        if(requested || !socket || !logged)return;
        state.ready=true;
        requested=true;
        if(cfg.extended){
            socket->write("SET/VE7CC\r\n");
            append("> SET/VE7CC");
        }
        auto session=socket;
        QTimer::singleShot(1200,session,[this,session]{
            if(socket==session && cfg.history)requestHistory();
        });
    }
    void line(QByteArray data,bool complete){
        if(!socket)return;
        if(complete)append(QString::fromLatin1(data));
        static const QRegularExpression prompt(R"((?:^|\b)(?:login|call\s*(?:sign)?|user\s*name)\s*[:>]\s*$)",QRegularExpression::CaseInsensitiveOption);
        QString s=QString::fromLatin1(data).trimmed();
        if(s.isEmpty())return;
        if(complete){
            int attached=s.indexOf("DX de ",0,Qt::CaseInsensitive);
            if(attached>0 && s.left(attached).trimmed().endsWith('>'))s=s.mid(attached);
            Spot spot;
            bool history=false;
            auto t=now();
            if(reportLine(s,t,spot,history)){
                logged=true;
                deadline->stop();
                backoff=2;
                ++state.reports;
                if(!spot.region.isEmpty())++state.regions;
                state.status="Receiving";
                store->add(spot,t-cfg.minutes*60,history);
                dirty=true;
                recent();
                return;
            }
            if(attached==0 || s.startsWith("CC11^") || s.startsWith("CC61^")){
                ++state.unparsed;dirty=true;return;
            }
        }
        if(s.endsWith("password:",Qt::CaseInsensitive) || s.contains("login incorrect",Qt::CaseInsensitive)
           || s.contains("invalid callsign",Qt::CaseInsensitive)){
            fail("Login refused or password required",true);return;
        }
        if(prompt.match(s).hasMatch()){
            if(logged && complete)fail("Check login callsign",true);
            else if(!logged)login();
            return;
        }
        if(logged && (complete || s.endsWith('>')) && state.status=="Login sent"){
            deadline->stop();
            recent();
            status("Connected");
        }
    }
    void receive(){
        if(!socket)return;
        auto *session=socket;
        auto answer=decoder.consume(session->read(16384),[this](QByteArray bytes){line(bytes,true);});
        if(!socket)return;
        if(!answer.isEmpty()){
            if(socket->bytesToWrite()>8192){fail("Negotiation overflow");return;}
            socket->write(answer);
        }
        if(!decoder.line.isEmpty()){
            bool before=logged;
            line(decoder.line,false);
            if(before!=logged){append(QString::fromLatin1(decoder.line));decoder.line.clear();}
        }
        if(state.partial!=QString::fromLatin1(decoder.line)){
            state.partial=QString::fromLatin1(decoder.line);
            ++state.serial;rawChanged=true;
        }
        if(socket && socket->bytesAvailable())QTimer::singleShot(0,session,[this]{receive();});
    }
    void open(){
        close();
        decoder=Decoder{};
        state.partial.clear();++state.serial;
        logged=false;
        requested=false;
        state.reports=state.unparsed=state.regions=0;
        socket=new QTcpSocket(this);
        socket->setReadBufferSize(65536);
        connect(socket,&QTcpSocket::connected,this,[this]{
            socket->setSocketOption(QAbstractSocket::KeepAliveOption,1);
            deadline->start(6000);
            status("Waiting for login");
        });
        connect(socket,&QTcpSocket::readyRead,this,[this]{receive();});
        connect(socket,&QTcpSocket::disconnected,this,[this]{fail("Disconnected");});
        connect(socket,QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this,[this](QAbstractSocket::SocketError){fail(socket->errorString());});
        status("Connecting");
        deadline->start(20000);
        socket->connectToHost(cfg.host,quint16(cfg.port));
    }
public:
    explicit Feed(Mailbox &box):box(box){}
    void requestHistory(){
        if(state.ready && socket && socket->state()==QTcpSocket::ConnectedState){
            socket->write("SH/DX\r\n");
            append("> SH/DX");
        }
    }
    void clearRaw(){
        state.raw.clear();state.partial.clear();++state.serial;publish();
    }
    void init(bool shareDisplay=false){
        if(shareDisplay)external=new PanSource(this);
        store.reset(new Store);
        retry=new QTimer(this);retry->setSingleShot(true);
        deadline=new QTimer(this);deadline->setSingleShot(true);
        connect(retry,&QTimer::timeout,this,[this]{open();});
        connect(deadline,&QTimer::timeout,this,[this]{
            if(socket && socket->state()==QTcpSocket::ConnectedState && !logged)login();
            else fail("Connection timed out");
        });
        auto batch=new QTimer(this);
        connect(batch,&QTimer::timeout,this,[this]{if(dirty || rawChanged)publish();});
        batch->start(500);
        auto sweep=new QTimer(this);
        connect(sweep,&QTimer::timeout,this,[this]{
            if(store->size()){store->expire(now()-cfg.minutes*60);dirty=true;}
        });
        sweep->start(15000);
    }
    void configure(Config next,bool enable){
        if(!next.validate(enable).isEmpty()){status(next.validate(enable));return;}
        bool restart=!state.enabled || cfg.host!=next.host || cfg.port!=next.port || cfg.login!=next.login ||
                     cfg.extended!=next.extended;
        cfg=next;
        state.enabled=enable;
        dirty=true;
        if(!enable || restart){
            close();
            store->clear();
            if(enable){state.raw.clear();state.partial.clear();++state.serial;}
            backoff=2;
            if(enable)open();
            else status("Disconnected");
        }else{store->expire(now()-cfg.minutes*60);publish();}
    }
    void usbRequest(QString id){
        if(usb)return;
        usb=new QLocalSocket(this);
        auto data=QSharedPointer<QByteArray>::create();
        const bool listing=id=="LIST";
        auto finish=[this,data,listing](QString error){
            if(!usb)return;
            usb->disconnect(this);usb->abort();usb->deleteLater();usb=nullptr;
            if(data->startsWith("ERROR\n"))error=QString::fromUtf8(data->mid(6,200));
            if(listing){
                state.usbFiles.clear();
                if(error.isEmpty() && data->startsWith("LIST\n")){
                    auto object=QJsonDocument::fromJson(data->mid(5)).object();
                    for(auto it=object.begin();it!=object.end();++it)
                        if(it.key().size()==64)state.usbFiles.insert(it.value().toString(),it.key());
                }
                state.usbMessage=error;
                ++state.scan;
            }else{
                int n=error.isEmpty() && data->startsWith("ADIF\n")?readLog(data->mid(5),*store):-1;
                state.log=n>0?QString::number(n)+" worked calls in RAM":error.isEmpty()?"Import failed. Previous log kept":error;
                dirty=true;
            }
            publish();
        };
        connect(usb,&QLocalSocket::connected,this,[this,id]{usb->write(id.toLatin1()+"\n");});
        connect(usb,&QLocalSocket::readyRead,this,[this,data,finish]{
            data->append(usb->readAll());
            if(data->size()>8388613)finish("USB file exceeds 8 MiB");
        });
        connect(usb,&QLocalSocket::disconnected,this,[finish]{finish({});});
        connect(usb,QOverload<QLocalSocket::LocalSocketError>::of(&QLocalSocket::error),this,
                [finish](QLocalSocket::LocalSocketError err){
            if(err!=QLocalSocket::PeerClosedError)finish("Front USB reader unavailable");
        });
        auto current=usb;
        QTimer::singleShot(30000,usb,[this,current,finish]{if(usb==current)finish("Front USB reader timed out");});
        usb->connectToServer("/run/k4-dxcluster-usb.sock");
    }
    void importLog(QString file){
        if(file.startsWith("usb:")){usbRequest(file.mid(4));return;}
        if(file.isEmpty()){
            store->worked.clear();store->entities.clear();state.log="No log loaded";
        }else{
            QFile f(file);
            const int max=8*1024*1024;
            if(!QFileInfo(f).isFile()||!f.open(QIODevice::ReadOnly)||f.size()>max){
                state.log="Select an ADIF file up to 8 MiB";
            }else{
                auto data=f.read(max+1);
                int n=data.size()==f.size() && data.size()<=max?readLog(data,*store):-1;
                state.log=n>0?QString::number(n)+" worked calls in RAM":"Import failed. Previous log kept";
            }
        }
        dirty=true;publish();
    }
};
}

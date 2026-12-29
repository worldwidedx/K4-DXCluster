#pragma once
#include "overlay.h"
#include "monitor.h"
#include "directory.h"
#include "locations.h"
#include <QPushButton>
#include <QCheckBox>
#include <QLineEdit>
#include <QLabel>
#include <QKeyEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QWheelEvent>
#include <QProcess>
#include "maintenance.inc"
#include <QRegularExpression>
#include <QStorageInfo>

namespace dx {
// A flat table line with one hit area and individually clipped columns.
class Line final:public QPushButton {
public:
    QVector<int> columns;
    QStringList values;
    bool selected=false,alternate=false,heading=false;
    int highlight=-1;
    explicit Line(QWidget *p):QPushButton(p){setFocusPolicy(Qt::NoFocus);}
    void set(QStringList content,bool active=false){
        if(content==values && active==selected)return;
        values=content;selected=active;update();
    }
    void paintEvent(QPaintEvent *) override{
        QPainter p(this);
        p.fillRect(rect(),isDown()?"#20495c":selected?"#153e4e":heading?"#162732":alternate?"#101c25":"#0a141c");
        if(selected)p.fillRect(0,0,3,height(),QColor("#56dfed"));
        for(int i=0;i<values.size() && i<columns.size();++i){
            int x=columns[i],end=i+1<columns.size()?columns[i+1]:width();
            QFont f("DejaVu Sans");f.setPixelSize(heading?14:16);
            f.setBold(heading || i==highlight);
            p.setFont(f);
            p.setPen(QColor(heading?"#9cb2bf":i==highlight?"#71e5f4":i==0?"#a7bac6":"#e6eef4"));
            p.drawText(QRect(x,0,end-x-5,height()),Qt::AlignVCenter|Qt::AlignLeft,
                p.fontMetrics().elidedText(values[i],Qt::ElideRight,end-x-6));
        }
    }
};

// Forward wheel input over the flat table to Qt's normal scrollbar handling.
class SpotScroll final:public QScrollBar {
public:
    explicit SpotScroll(QWidget *parent):QScrollBar(Qt::Vertical,parent){}
    bool eventFilter(QObject *obj,QEvent *e)override{
        if(e->type()==QEvent::Wheel && isVisible()){
            wheelEvent(static_cast<QWheelEvent*>(e));
            return true;
        }
        return QScrollBar::eventFilter(obj,e);
    }
};

class Panel final:public QWidget {
    friend struct PanelTest;
    Overlay &radio;
    Feed *feed;
    Config draft;
    enum {spots=0,servers,filterPage,lists,raw,areaPage,displayPage,detailsPage,keyboard,usb,picker,removal,updatePage,pageCount};
    static constexpr int spotCount=10,nodeCount=8;
    static constexpr int hostInputLength=253+8+1; // Allow https:// and a final slash before validation.
    QWidget *pages[pageCount]={};
    QPushButton *tabs[detailsPage]={},*link=nullptr,*save=nullptr,*back=nullptr;
    QLabel *monitorStatus=nullptr;
    QPushButton *uninstall=nullptr;
    QPushButton *updateUsb=nullptr,*installUsb=nullptr;
    QLabel *usbResult=nullptr;
    QString ticket;
    QProcess *maintenance=nullptr;
    QLabel *state=nullptr,*note=nullptr,*log=nullptr,*summary=nullptr,*detail=nullptr,*subhead=nullptr;
    QPushButton *files[5]={},*split=nullptr,*previous=nullptr,*next=nullptr,*pause=nullptr,*recent=nullptr;
    QPushButton *findNode=nullptr,*star=nullptr,*removeNode=nullptr,*scope=nullptr,*older=nullptr,*newer=nullptr;
    QLabel *nodeSummary=nullptr,*nodeInfo=nullptr,*rawInfo=nullptr,*empty=nullptr;
    QPlainTextEdit *terminal=nullptr;
    Line *rows[spotCount]={},*choices[nodeCount]={};
    static constexpr int pageSize=16;
    Line *areaRows[pageSize]={};
    QPushButton *findArea=nullptr,*areaPrev=nullptr,*areaNext=nullptr;
    QLabel *areaCount=nullptr;
    AreaSelection selection{Config{},true};
    QVector<Area> matches;
    bool selectingStates=false;
    int areaOffset=0;
    QString areaQuery;
    QLineEdit *edit=nullptr;
    SpotScroll *spotScroll=nullptr;
    QVector<Spot> listed;
    QVector<Node> found;
    QStringList paths;
    QMap<QString,QString> front;
    int reading=-1;
    QVector<std::function<void()>> refreshers;
    std::function<void(QString)> commit;
    int current=0,last=0,revision=-1,fileOffset=0,nodeOffset=0,scopeIndex=0;
    bool fromPan=false,confirm=false,paused=false,frozen=false;
    quint64 serial=~quint64(0);
    QString search,alias,original;
    Spot chosen;
    qint64 until=0;
    QLabel *label(QWidget *p,QString text,int x,int y,int w,int h,QString color="#acbfcb",int size=16){
        auto *l=new QLabel(text,p);l->setTextFormat(Qt::PlainText);
        l->setGeometry(x,y,w,h);
        l->setStyleSheet(QString("color:%1;font-size:%2px;background:transparent;border:none;").arg(color).arg(size));
        return l;
    }
    QPushButton *button(QWidget *p,QString text,int x,int y,int w,int h,std::function<void()> action,QString name={}){
        auto *b=new QPushButton(text,p);b->setObjectName(name);
        b->setGeometry(x,y,w,h);b->setFocusPolicy(Qt::NoFocus);
        connect(b,&QPushButton::clicked,this,[action]{action();});
        return b;
    }
    Line *line(QWidget *p,int y,int w,int h,QVector<int> columns,int accent,int index,QString name={}){
        auto b=new Line(p);b->setObjectName(name);b->setGeometry(0,y,w,h);
        b->columns=columns;b->heading=index<0;b->highlight=accent;b->alternate=index%2==1;
        if(index<0)b->setAttribute(Qt::WA_TransparentForMouseEvents);
        return b;
    }
    void rule(QWidget *p,int x,int y,int w,int h){
        auto r=new QWidget(p);r->setGeometry(x,y,w,h);r->setStyleSheet("background:#263c49;");
    }
    void report(QString text){
        until=QDateTime::currentMSecsSinceEpoch()+4200;note->setText(text);
    }
    void showPage(int n){
        current=n;
        for(int i=0;i<pageCount;++i)pages[i]->setVisible(n==i);
        for(int i=0;i<detailsPage;++i){tabs[i]->setChecked(i==n);tabs[i]->setVisible(n<detailsPage);}
        subhead->setVisible(n>=detailsPage);
        subhead->setText(n==keyboard?"EDIT FIELD":n==usb?"IMPORT ADIF":"SPOT DETAILS");
        uninstall->setVisible(n==spots);
        updateUsb->setVisible(n==spots);
        note->resize(n==spots?598:748,42);
        if(n==updatePage)subhead->setText("UPDATE FROM FRONT USB");
        if(n==removal)subhead->setText("UNINSTALL");
        if(n==picker){
            subhead->setText(selectingStates?"STATES AND PROVINCES   /   United States and Canada":"COUNTRIES   /   Receiving station");
            renderAreas();
        }
        save->setVisible((n>=servers && n<=lists) || n==areaPage || n==displayPage);
        link->setVisible(n<detailsPage);
        back->setText(n<detailsPage?"Close":"Back");
        confirm=false;until=0;revision=-1;
        if(n==keyboard)edit->setFocus();else setFocus();
        if(n==servers)directory();
        refresh();
    }
    void leave(){
        if(maintenance)return;
        if(current==removal || current==updatePage)showPage(spots);
        else if(current==keyboard || current==usb)showPage(last);
        else if(current==picker)showPage(areaPage);
        else if(current==detailsPage && !fromPan)showPage(spots);
        else {hide();if(parentWidget())parentWidget()->activateWindow();}
    }
    void keyPressEvent(QKeyEvent *e) override{
        if(e->key()==Qt::Key_Escape)leave();else QWidget::keyPressEvent(e);
    }
    void refreshDraft(){for(auto f:refreshers)f();}
    void enter(QString title,QString value,std::function<void(QString)> setter,int length){
        last=current;commit=setter;
        pages[keyboard]->findChild<QLabel*>("editTitle")->setText(title);
        edit->setMaxLength(length);edit->setText(value);showPage(keyboard);edit->selectAll();
    }
    void field(QWidget *p,QString title,int x,int y,int w,std::function<QString()> value,
               std::function<void(QString)> setter,int length=64){
        label(p,title,x,y,w,21,"#a8bfcc",15);
        auto b=button(p,"",x,y+23,w,38,[=]{enter(title,value(),setter,length);},title);
        b->setProperty("field",true);
        refreshers.append([=]{
            auto v=value();
            b->setText(v.isEmpty()?QString("—"):b->fontMetrics().elidedText(v,Qt::ElideRight,w-22));
        });
    }
    void toggle(QWidget *p,QString title,int x,int y,int w,bool Config::*key){
        auto b=new QCheckBox(title,p);b->setGeometry(x,y,w,39);
        b->setObjectName(title);b->setFocusPolicy(Qt::NoFocus);
        connect(b,&QCheckBox::clicked,this,[=](bool checked){draft.*key=checked;});
        refreshers.append([=]{b->setChecked(draft.*key);});
    }
    bool changedNode()const{
        return draft.endpoint()!=radio.cfg.endpoint() || draft.login!=radio.cfg.login;
    }
    void apply(bool connectNow){
        bool enable=connectNow||radio.snapshot.enabled;
        auto error=draft.validate(enable);
        if(!error.isEmpty()){report(error);return;}
        bool builtin=false;
        for(auto n:nodes(Config{}))if(n.id()==draft.endpoint())builtin=true;
        const bool reveal=original.isEmpty() || (!builtin && !radio.cfg.custom.contains(draft.endpoint()));
        if(!builtin){
            if(!original.isEmpty() && original!=draft.endpoint() && draft.custom.contains(original)){
                draft.custom.remove(original);
                if(draft.favorites.removeAll(original))draft.favorites.append(draft.endpoint());
            }
            draft.custom[draft.endpoint()]=alias.isEmpty()?draft.host:alias;
        }
        if(!draft.settings(true)){report("Cannot save settings");return;}
        radio.cfg=draft;
        radio.update(radio.snapshot,true);
        auto c=draft;
        auto f=feed;
        QMetaObject::invokeMethod(f,[f,c,enable]{f->configure(c,enable);},Qt::QueuedConnection);
        if(reveal || current==servers){selectNode();directory(reveal);}
        if(connectNow)showPage(spots);
        else if(current==servers)refresh();
        report("Settings saved");
    }
    void selectNode(){
        original=draft.endpoint();alias.clear();
        for(const auto &n:nodes(draft))if(n.id()==original){alias=n.name;break;}
        refreshDraft();
    }
    void selectAt(int i){
        if(i>=found.size())return;
        const auto n=found.at(i);
        draft.host=n.host;draft.port=n.port;selectNode();directory();refresh();
    }
    void setHost(QString value){
        value=value.trimmed().toLower();
        if(value.startsWith("https://"))value.remove(0,8);
        else if(value.startsWith("http://"))value.remove(0,7);
        while(value.endsWith('/'))value.chop(1);
        draft.host=value;
    }
    void newNode(){
        original.clear();alias.clear();draft.host.clear();draft.port=7300;
        refreshDraft();directory();
        enter("Host name or IP","",[this](QString v){setHost(v);},hostInputLength);
    }
    void directory(bool reveal=false){
        const auto id=draft.endpoint();
        const auto all=nodes(draft);
        auto matches=[&](const Node &n){return (n.name+" "+n.id()+" "+n.kind).contains(search,Qt::CaseInsensitive);};
        auto inScope=[&](const Node &n){
            return scopeIndex==0 || (scopeIndex==1 ? draft.favorites.contains(n.id()) : n.kind=="Custom");
        };
        // Drop only filters that hide the saved row, then locate its page in the filtered list.
        if(reveal)for(const auto &n:all)if(n.id()==id){
            if(!matches(n))search.clear();
            if(!inScope(n))scopeIndex=0;
            break;
        }
        found.clear();
        for(const auto &n:all){
            if(!inScope(n) || !matches(n))continue;
            if(reveal && n.id()==id)nodeOffset=(found.size()/nodeCount)*nodeCount;
            found.append(n);
        }
        if(nodeOffset>=found.size())nodeOffset=0;
        for(int i=0;i<nodeCount;++i){
            auto b=choices[i];int index=nodeOffset+i;
            b->setVisible(index<found.size());
            if(index>=found.size())continue;
            const auto &n=found.at(index);
            b->set({draft.favorites.contains(n.id())?"★":"",n.name,n.host,QString::number(n.port),n.kind},n.id()==id);
        }
        bool favorite=draft.favorites.contains(id);
        star->setText(favorite?"★  Favorite":"☆  Favorite");
        star->setEnabled(!draft.host.isEmpty());
        removeNode->setEnabled(draft.custom.contains(id));
        auto names=QStringList{"All nodes","Favorites","Custom"};
        scope->setText(names[scopeIndex]+"  ›");
        findNode->setText(search.isEmpty()?"Search name, host or type":search);
        older->setEnabled(nodeOffset>0);
        newer->setEnabled(nodeOffset+nodeCount<found.size());
        nodeSummary->setText(found.isEmpty()?"No matches":QString("%1–%2 of %3").arg(nodeOffset+1).arg(qMin(nodeOffset+nodeCount,found.size())).arg(found.size()));
        nodeInfo->setText(draft.host.isEmpty()?"NEW NODE":draft.custom.contains(id)?"CUSTOM NODE":"SELECTED NODE");
    }
    void connection(){
        auto p=pages[servers];
        findNode=button(p,"",0,0,330,38,[this]{
            enter("Find a node",search,[this](QString v){search=v;nodeOffset=0;},48);
        },"dxSearch");
        findNode->setProperty("field",true);
        button(p,"×",333,0,40,38,[this]{search.clear();nodeOffset=0;directory();},"dxResetSearch");
        scope=button(p,"",382,0,134,38,[this]{scopeIndex=(scopeIndex+1)%3;nodeOffset=0;directory();},"dxScope");
        button(p,"+ New",525,0,84,38,[this]{newNode();},"dxNew");
        const QVector<int> columns{6,32,150,401,471};
        line(p,46,609,26,columns,-1,-1)->set({"","NODE","HOST","PORT","TYPE"});
        for(int i=0;i<nodeCount;++i){
            choices[i]=line(p,72+i*35,609,35,columns,1,i,"dxNode"+QString::number(i));
            connect(choices[i],&QPushButton::clicked,this,[=]{selectAt(nodeOffset+i);});
        }
        nodeSummary=label(p,"",0,359,200,38);
        older=button(p,"Previous",375,359,114,38,[this]{nodeOffset=qMax(0,nodeOffset-nodeCount);directory();});
        newer=button(p,"Next",495,359,114,38,[this]{nodeOffset+=nodeCount;directory();});
        rule(p,623,0,1,396);
        nodeInfo=label(p,"",640,0,338,23,"#efc560",15);
        field(p,"Node name",640,31,340,[this]{return alias;},[this](QString v){alias=v;},32);
        field(p,"Host name or IP",640,100,340,[this]{return draft.host;},[this](QString v){setHost(v);},hostInputLength);
        field(p,"Port",640,170,102,[this]{return QString::number(draft.port);},[this](QString v){draft.port=v.toInt();},5);
        field(p,"Login callsign",752,170,228,[this]{return draft.login;},[this](QString v){draft.login=v.toUpper();},21);
        toggle(p,"Recent spots on login",640,239,340,&Config::history);
        toggle(p,"Connect at startup",640,279,340,&Config::startup);
        star=button(p,"",640,350,178,44,[this]{
            auto id=draft.endpoint();if(!draft.favorites.removeAll(id))draft.favorites.append(id);
            directory();report("Save to keep your favorites");
        },"dxFavorite");
        removeNode=button(p,"Remove",828,350,152,44,[this]{
            auto id=draft.endpoint();draft.custom.remove(id);draft.favorites.removeAll(id);
            draft.host="ve7cc.net";draft.port=23;selectNode();directory();report("Removed from draft. Save to keep changes.");
        },"dxRemove");
    }

    void filters(){
        auto p=pages[filterPage];
        auto heading=[this,p](QString caption,int x,int y){
            label(p,caption,x,y,300,25,"#eec363",15);
        };
        rule(p,320,0,1,396);rule(p,642,0,1,396);
        heading("SPOT SOURCES",0,0);
        toggle(p,"Human reports",0,33,300,&Config::human);
        toggle(p,"Skimmer / RBN",0,77,300,&Config::skimmer);
        toggle(p,"Include domestic DX",0,121,300,&Config::domestic);
        toggle(p,"Hide worked calls",0,165,300,&Config::hideWorked);
        heading("MODES",0,226);
        toggle(p,"CW",0,258,145,&Config::cw);toggle(p,"Phone",149,258,150,&Config::phone);
        toggle(p,"RTTY",0,303,145,&Config::rtty);toggle(p,"Other",149,303,150,&Config::other);
        toggle(p,"FT8",0,348,145,&Config::ft8);toggle(p,"FT4",149,348,150,&Config::ft4);
        heading("SPOTTER LOCATION",342,0);
        field(p,"Your grid",342,39,278,[this]{return draft.home;},[this](QString v){draft.home=v.toUpper();},6);
        field(p,"Radius in km (0 for all)",342,119,278,[this]{return QString::number(draft.radius);},[this](QString v){
            bool ok=false;int d=v.toInt(&ok);draft.radius=v.isEmpty()?0:ok?d:-1;
        },5);
        toggle(p,"Allow country estimates",342,192,283,&Config::approx);
        label(p,"Use the country center when\nthe spotter grid is missing.",342,236,278,54);
        field(p,"Minimum spotters (1–10)",342,318,278,[this]{return QString::number(draft.minimum);},[this](QString v){draft.minimum=v.toInt();},2);
        heading("PANADAPTERS",666,0);
        toggle(p,"MAIN   ·   VFO A",666,33,309,&Config::main);
        toggle(p,"SUB     ·   VFO B",666,77,309,&Config::sub);
        toggle(p,"Tap a label to tune",666,121,309,&Config::tap);
        label(p,"Hold any label for details.\nHidden panes still collect spots.",666,172,310,64);
        heading("SPOT AGE",666,258);
        field(p,"Lifetime in minutes (5–120)",666,318,308,[this]{return QString::number(draft.minutes);},[this](QString v){draft.minutes=v.toInt();},3);
    }
    void import(QString path){
        auto f=feed;
        QMetaObject::invokeMethod(f,[f,path]{f->importLog(path);},Qt::QueuedConnection);
        showPage(lists);report(path.isEmpty()?"Log cleared":"Reading ADIF into RAM");
    }
    void scan(){
        paths.clear();front.clear();fileOffset=0;
        last=lists;showPage(usb);
        if(QFileInfo::exists("/run/k4-dxcluster-usb.sock")){
            reading=radio.snapshot.scan;
            auto f=feed;
            QMetaObject::invokeMethod(f,[f]{f->usbRequest("LIST");},Qt::QueuedConnection);
            fileRows();
            return;
        }
        for(const auto &storage:QStorageInfo::mountedVolumes()){
            QString root=storage.rootPath();
            if(!storage.isReady() || !(root=="/mnt" || root.startsWith("/mnt/") ||
               root=="/media" || root.startsWith("/media/") || root.startsWith("/run/media/")))continue;
            QDir d(root);
            for(auto file:d.entryList(QDir::Files|QDir::NoSymLinks|QDir::Readable,QDir::Name)){
                if(file.endsWith(".adi",Qt::CaseInsensitive)||file.endsWith(".adif",Qt::CaseInsensitive))paths<<d.filePath(file);
                if(paths.size()>=128)break;
            }
            if(paths.size()>=128)break;
        }
        fileRows();
    }
    void fileRows(){
        for(int i=0;i<5;i++){
            auto *b=files[i];
            b->setEnabled(fileOffset+i<paths.size());
            b->setText(b->isEnabled()?b->fontMetrics().elidedText(paths.at(fileOffset+i),Qt::ElideMiddle,960):QString());
        }
        if(paths.isEmpty())files[0]->setText(reading>=0?"Scanning the front USB drive":
            radio.snapshot.usbMessage.isEmpty()?QString("No ADIF files found at the root of a mounted drive"):radio.snapshot.usbMessage);
    }

    void logPage(){
        auto p=pages[lists];
        label(p,"CALLSIGN FILTERS",0,0,500,25,"#eec363",15);
        field(p,"Watchlist   ·   Separate calls with spaces",0,44,570,[this]{return draft.watch;},[this](QString s){draft.watch=s.toUpper();},512);
        toggle(p,"Show only calls on this list",0,113,560,&Config::onlyWatch);
        field(p,"Ignore list",0,190,570,[this]{return draft.ignore;},[this](QString s){draft.ignore=s.toUpper();},512);
        label(p,"Ignored calls stay hidden even when watched.",0,261,570,32);
        rule(p,596,0,1,394);
        label(p,"WORKED STATIONS",619,0,356,25,"#eec363",15);
        log=label(p,"",619,42,358,66,"#e9f4fc",18);log->setWordWrap(true);
        button(p,"Load ADIF from USB",619,122,222,44,[this]{scan();},"dxLoad");
        button(p,"Clear log",850,122,126,44,[this]{import({});});
        label(p,"Up to 8 MiB   ·   Session only",619,173,356,37);
        label(p,"*     Watched call\n~    Worked call\n+    New country in this log",619,231,356,109,"#dfeaf3",18);
        p=pages[usb];
        label(p,"Choose a file from the root of the USB drive",0,0,980,30);
        for(int i=0;i<5;i++)files[i]=button(p,"",0,40+58*i,980,52,[=]{
            QString file=paths.at(fileOffset+i);
            import(front.contains(file)?"usb:"+front.value(file):file);
        });
        button(p,"Previous",0,346,220,45,[this]{fileOffset=qMax(0,fileOffset-5);fileRows();});
        button(p,"Rescan",380,346,220,45,[this]{scan();});
        button(p,"Next",760,346,220,45,[this]{if(fileOffset+5<paths.size())fileOffset+=5;fileRows();});
    }
    void keyboardPage(){
        auto p=pages[keyboard];
        label(p,"",0,1,970,27,"#ffd259")->setObjectName("editTitle");
        edit=new QLineEdit(p);edit->setGeometry(0,35,980,52);
        auto done=[this]{commit(edit->text().trimmed());refreshDraft();showPage(last);};
        connect(edit,&QLineEdit::returnPressed,this,done);
        QStringList letters={"1234567890","QWERTYUIOP","ASDFGHJKL-","ZXCVBNM./,"};
        for(int r=0;r<4;r++)for(int c=0;c<10;c++){
            auto ch=letters[r].mid(c,1);
            button(p,ch,c*98,97+r*60,93,54,[=]{edit->insert(ch);});
        }
        button(p,"Clear",0,341,164,55,[this]{edit->clear();});
        button(p,"Space",174,341,291,55,[this]{edit->insert(" ");});
        button(p,"Delete",475,341,220,55,[this]{edit->backspace();});
        button(p,"Done",706,341,274,55,done,"dxDone");
    }

    void removalPage(){
        uninstall=button(this,"Uninstall",855,534,147,42,[this]{showPage(removal);},"dxUninstall");
        auto p=pages[removal];
        label(p,"Remove DX Cluster from this K4?",50,32,875,55,"#f2f7fa",26);
        label(p,"This removes the app, its Fn button and its USB log reader.\n"
                "Your saved settings, the shared k4user account and other apps will stay in place.",
                50,97,878,85,"#d6e4ec",18);
        label(p,"The cluster connection will close and the display will restart.\n"
                "Removing the last app on a dedicated Fn row also restarts the radio service.",
                50,183,878,77,"#f3ce80",17);
        button(p,"Cancel",50,295,235,62,[this]{leave();},"dxCancelRemove");
        button(p,"Uninstall DX Cluster",505,295,313,62,[this]{runMaintenance("--remove");},"dxConfirmRemove");
    }
    void updateControls(){
        updateUsb=button(this,"Update from USB",635,534,207,42,[this]{
            showPage(updatePage);runMaintenance("--scan");
        },"dxUpdateUsb");
        auto p=pages[updatePage];
        label(p,QString("DX Cluster   %1").arg(dxVersion),50,9,880,53,"#f2f7fa",26);
        label(p,"Copy K4-DXCluster-Install.zip to the top level of a FAT32 drive.\n"
                "Leave the ZIP intact and insert the drive in the front USB port.",
                50,65,880,70,"#d6e4ec",19);
        rule(p,50,150,880,1);
        usbResult=label(p,"",50,160,880,70,"#69e9fa",20);
        usbResult->setWordWrap(true);
        label(p,"Installing restarts the front display. Your settings and other apps stay in place.",
                50,237,880,44,"#f3ce80",17);
        button(p,"Cancel",50,304,188,60,[this]{leave();},"dxCancelUsb");
        button(p,"Check USB",348,304,217,60,[this]{runMaintenance("--scan");},"dxCheckUsb");
        installUsb=button(p,"Install update",616,304,314,60,[this]{
            if(!ticket.isEmpty())runMaintenance("--update");
        },"dxInstallUsb");
        installUsb->setEnabled(false);
    }
    void updateResult(QString result){
        ticket.clear();
        auto match=QRegularExpression("^READY (v[0-9.]+(?:-beta)?) ([a-f0-9]{64})$").match(result);
        if(match.hasMatch()){
            ticket=match.captured(2);
            result="Verified DX Cluster "+match.captured(1)+"   ·   Ready to install";
        }
        installUsb->setEnabled(!ticket.isEmpty());
        usbResult->setText(result);
    }
    void runMaintenance(QString action){
        bool remove=action=="--remove", scan=action=="--scan";
        if(maintenance || current!=(remove?removal:updatePage))return;
        QStringList args={"--wait","--quiet","--pipe","--collect","--unit=k4-dxcluster-maintenance"};
        if(!remove)args<<"--property=PrivateMounts=yes";
        args<<"/usr/bin/python3"<<"-I"<<"-B"<<"-"<<action<<QString::number(QCoreApplication::applicationPid());
        if(!remove && !scan)args<<ticket;
        if(qApp->platformName()=="offscreen"){
            if(remove)report("Removal disabled in the simulator");
            else updateResult("Insert one FAT32 flash drive in the front USB port.");
            return;
        }
        auto job=maintenance=new QProcess(this);
        pages[current]->setEnabled(false);back->setEnabled(false);
        if(remove)report("Removing DX Cluster…");
        else updateResult(scan?"Checking front USB…":"Installing update…");
        auto finish=[this,job,remove,scan](bool ok){
            if(maintenance!=job)return;
            if(ok && !scan){report("Restarting display…");return;}
            QString result=QString::fromUtf8(job->readAllStandardOutput()).trimmed();
            maintenance=nullptr;job->deleteLater();
            pages[current]->setEnabled(true);back->setEnabled(true);
            if(remove)report("Removal failed. Check that the radio is idle or use the USB installer.");
            else if(result.startsWith("ERROR "))updateResult(result.mid(6));
            else if(ok && result.startsWith("READY "))updateResult(result);
            else updateResult("Could not complete the update. Check the drive and try again.");
        };
        connect(job,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError error){
            if(error==QProcess::FailedToStart)finish(false);
        });
        connect(job,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,
                [finish](int code,QProcess::ExitStatus status){finish(!code && status==QProcess::NormalExit);});
        connect(job,&QProcess::started,this,[job]{
            job->write(maintenanceScript,sizeof(maintenanceScript)-1);
            job->closeWriteChannel();
        });
        job->start("/usr/bin/systemd-run",args);
    }
    void displayOptions(){
        auto p=pages[displayPage];
        label(p,"External display",12,6,950,46,"#edf5fb",22);
        monitorStatus=label(p,"",12,54,950,38,"#eec363",17);
        auto choice=[this,p](int y,bool list,QString title,QString description){
            auto b=button(p,title,12,y,285,62,[this,list]{
                draft.externalList=list;refreshDraft();
            },list?"dxList":"dxPan");
            b->setCheckable(true);
            refreshers.append([this,b,list]{b->setChecked(draft.externalList==list);});
            label(p,description,320,y,650,62,"#c2d4e0",17);
        };
        choice(111,false,"K4 default","Keep the K4 panadapter and its DX labels.");
        choice(195,true,"DX Cluster","Show the live, filtered spot list on the monitor.");
        label(p,"Use external panadapter mode on the K4. Set WSPR / WorldView to K4 default.",12,288,950,42);
        label(p,"The front panel stays available for radio controls.",12,336,950,42,"#71e5f4",17);
    }
    void spotPage(){
        auto p=pages[spots];
        const int scrollWidth=19,tableWidth=p->width()-scrollWidth;
        spotScroll=new SpotScroll(p);
        spotScroll->setObjectName("dxSpotScroll");
        spotScroll->setGeometry(tableWidth,0,scrollWidth,26+33*spotCount);
        spotScroll->setStyleSheet("QScrollBar:vertical {width:19px;}");
        spotScroll->setPageStep(spotCount);
        spotScroll->setSingleStep(1);
        spotScroll->setRange(0,0);
        spotScroll->hide();
        connect(spotScroll,&QScrollBar::valueChanged,this,[this]{renderSpots();});
        const QVector<int> x={9,74,202,316,395,506,570,720,901};
        line(p,0,tableWidth,26,x,-1,-1)->set(spotTitles());
        for(int i=0;i<spotCount;i++){
            rows[i]=line(p,26+33*i,tableWidth,33,x,1,i,"dxRow"+QString::number(i));
            rows[i]->installEventFilter(spotScroll);
            connect(rows[i],&QPushButton::clicked,this,[=]{
                int index=spotScroll->value()+i;
                if(index<listed.size())showDetail(listed.at(index),false);
            });
        }
        empty=label(p,"",12,51,951,100,"#b3ccd8",18);
        summary=label(p,"",0,359,480,39);
        button(p,"Raw feed",481,359,118,38,[this]{showPage(raw);});
        previous=button(p,"Previous",724,359,127,38,[this]{spotScroll->triggerAction(QAbstractSlider::SliderPageStepSub);},"dxPrev");
        next=button(p,"Next",859,359,121,38,[this]{spotScroll->triggerAction(QAbstractSlider::SliderPageStepAdd);},"dxNext");
        auto freeze=button(p,"Pause",607,359,109,38,[this]{frozen=!frozen;revision=-1;refresh();},"dxFreeze");
        freeze->setCheckable(true);
    }
    void rawPage(){
        auto p=pages[raw];
        terminal=new QPlainTextEdit(p);
        terminal->setObjectName("dxTerminal");
        terminal->setGeometry(0,0,980,345);
        terminal->setReadOnly(true);
        terminal->setUndoRedoEnabled(false);
        terminal->setMaximumBlockCount(301);
        terminal->setStyleSheet("QPlainTextEdit{background:#050b10;color:#d9e9ed;font:16px 'DejaVu Sans Mono';border:1px solid #223845;padding:4px;selection-background-color:#1b5362;} QScrollBar:vertical{width:26px;background:#14232d;} QScrollBar::handle:vertical{background:#527586;min-height:32px;}");
        rawInfo=label(p,"",0,351,324,45);
        pause=button(p,"Pause",337,351,116,44,[this]{paused=!paused;serial=~quint64(0);refresh();},"dxPause");
        for(int i=0;i<2;i++)button(p,i?"Newer":"Older",461+103*i,351,96,44,[=]{
            paused=true;auto bar=terminal->verticalScrollBar();
            bar->triggerAction(i?QAbstractSlider::SliderPageStepAdd:QAbstractSlider::SliderPageStepSub);
            refresh();
        });
        button(p,"Clear",669,351,97,44,[this]{
            auto f=feed;paused=false;terminal->clear();
            QMetaObject::invokeMethod(f,[f]{f->clearRaw();},Qt::QueuedConnection);
        });
        recent=button(p,"Recent spots",774,351,206,44,[this]{
            auto f=feed;paused=false;
            QMetaObject::invokeMethod(f,[f]{f->requestHistory();},Qt::QueuedConnection);
            report("Requested recent reports with SH/DX");
        },"dxRecent");
    }
    void runTune(uint rx,bool useSplit){
        if(radio.tune(chosen,rx,useSplit)){
            hide();if(parentWidget())parentWidget()->activateWindow();
        }else report("Spot expired, moved or unavailable");
    }
    void detailPage(){
        auto p=pages[detailsPage];
        detail=label(p,"",5,0,970,303,"#edf6fd",20);
        detail->setWordWrap(true);
        button(p,"Tune MAIN  A",0,325,232,57,[this]{runTune(0,false);});
        button(p,"Tune SUB  B",243,325,232,57,[this]{runTune(1,false);});
        split=button(p,"",486,325,494,57,[this]{
            if(confirm){runTune(0,true);return;}
            confirm=true;
            split->setText("Confirm split   ·   B "+frequency(chosen.hz+chosen.offset)+" kHz");
            report("Tunes A to the spot and enables split on B");
        },"dxSplit");
    }

    void renderAreas(){
        matches.clear();
        for(const auto &a:selection.items)if(a.matches(areaQuery)){
            if(a.code==areaQuery || a.name.toUpper()==areaQuery)matches.prepend(a);
            else matches.append(a);
        }
        if(areaOffset>=matches.size())areaOffset=0;
        for(int i=0;i<pageSize;++i){
            int index=areaOffset+i;
            auto row=areaRows[i];
            row->setVisible(index<matches.size());
            if(index>=matches.size())continue;
            const auto &a=matches.at(index);
            bool on=selection.selected.contains(a.code);
            row->set({on?"✓":"·",a.title()},on);
        }
        findArea->setText(areaQuery.isEmpty()?"Search by name or code":findArea->fontMetrics().elidedText(areaQuery,Qt::ElideRight,370));
        areaPrev->setEnabled(areaOffset>0);
        areaNext->setEnabled(areaOffset+pageSize<matches.size());
        QString range=matches.isEmpty()?"No matches":QString("%1–%2 of %3").arg(areaOffset+1).arg(qMin(areaOffset+pageSize,matches.size())).arg(matches.size());
        areaCount->setText(range+"     ·     "+(selection.selected.isEmpty()?QString("Unrestricted"):QString("%1 selected").arg(selection.selected.size())));
    }
    void areaPicker(){
        auto p=pages[picker];
        findArea=button(p,"",0,0,400,41,[this]{
            enter(selectingStates?"Find a state or province":"Find a country",areaQuery,[this](QString s){
                areaQuery=s.toUpper();areaOffset=0;
            },40);
        },"dxFindArea");
        findArea->setProperty("field",true);
        button(p,"×",405,0,46,41,[this]{areaQuery.clear();areaOffset=0;renderAreas();},"dxResetArea");
        button(p,"Select All",655,0,158,41,[this]{
            selection.selected.clear();
            for(const auto &a:selection.items)selection.selected.append(a.code);
            renderAreas();
        },"dxAll");
        button(p,"Clear All",822,0,158,41,[this]{selection.selected.clear();renderAreas();},"dxNone");
        for(int i=0;i<pageSize;++i){
            auto row=areaRows[i]=line(p,49+37*(i%8),484,37,{10,42},0,i,"dxArea"+QString::number(i));
            row->move(496*(i/8),row->y());
            connect(row,&QPushButton::clicked,this,[=]{
                if(areaOffset+i>=matches.size())return;
                QString code=matches.at(areaOffset+i).code;
                if(!selection.selected.removeAll(code))selection.selected.append(code);
                renderAreas();
            });
        }
        areaCount=label(p,"",0,352,421,45);
        areaPrev=button(p,"Previous",430,352,140,45,[this]{areaOffset=qMax(0,areaOffset-pageSize);renderAreas();},"dxAreaPrev");
        areaNext=button(p,"Next",579,352,140,45,[this]{areaOffset+=pageSize;renderAreas();},"dxAreaNext");
        button(p,"Done",775,352,205,45,[this]{
            (selectingStates?draft.rxStates:draft.rxCountries)=selection.selected.join(", ");
            refreshDraft();showPage(areaPage);
        },"dxAreasDone");
    }
    void areaField(QWidget *p,bool states,int y){
        label(p,states?"States or provinces":"Countries",0,y,485,26);
        auto b=button(p,"",0,y+30,486,53,[=]{
            selectingStates=states;selection=AreaSelection(draft,states);
            areaQuery.clear();areaOffset=0;showPage(picker);
        },states?"dxStates":"dxCountries");
        b->setProperty("field",true);
        refreshers.append([=]{
            QString v=AreaSelection(draft,states).summary();
            b->setText("›   "+b->fontMetrics().elidedText(v,Qt::ElideRight,432).replace("&","&&"));
        });
    }
    void location(){
        auto p=pages[areaPage];
        label(p,"RECEIVING STATION",0,0,480,28,"#eec363",15);
        areaField(p,false,48);
        areaField(p,true,166);
        button(p,"Clear both",0,302,157,44,[this]{
            draft.rxStates.clear();draft.rxCountries.clear();refreshDraft();
        },"dxClearArea");
        rule(p,514,0,1,395);
        label(p,"LOCATION DATA",540,0,425,28,"#eec363",15);
        auto guide=label(p,"Filters apply to the station that heard the DX. Leave either field empty for all locations in that group. When both are set, both must match.",540,36,429,111);
        guide->setWordWrap(true);
        toggle(p,"Request extended spots (SET/VE7CC)",540,162,440,&Config::extended);
        auto tip=label(p,"Use on compatible nodes to request spotter locations. The state filter excludes reports with no state or province. A callsign alone cannot identify a US state.",540,206,429,131);
        tip->setWordWrap(true);
        label(p,"The radius in Filters also applies.",540,346,425,42,"#76d0dc");
    }
public:
    Panel(QWidget *host,Overlay &radio,Feed *feed):QWidget(host,Qt::Tool|Qt::FramelessWindowHint|Qt::NoDropShadowWindowHint),radio(radio),feed(feed){
        setObjectName("dxPanel");
        setFixedSize(1024,600);
        setStyleSheet(R"(
            QWidget#dxPanel {background:#09131b;color:#edf6fd;}
            QLabel,QPushButton,QLineEdit,QCheckBox {font-family:"DejaVu Sans";font-size:16px;}
            QPushButton {background:#1e3342;color:#edf5fb;border:1px solid #38515f;border-radius:3px;font-weight:bold;}
            QPushButton:pressed,QPushButton:checked {background:#22536a;color:white;}
            QPushButton[tab="true"] {font-size:17px;background:transparent;color:#a7bac8;border:none;border-bottom:2px solid #263c49;border-radius:0;}
            QPushButton[tab="true"]:checked {color:#72e7f1;border-bottom:3px solid #53d9e9;}
            QPushButton[field="true"] {text-align:left;background:#101e29;color:white;font-weight:normal;padding-left:8px;border:none;border-bottom:1px solid #7892a3;border-radius:0;}
            QPushButton[field="true"]:pressed {background:#214052;}
            QPushButton#dxInstallUsb:enabled, QPushButton#dxSave, QPushButton#dxConnect {color:#69edff;border-color:#287385;background:#103744;}
            QPushButton#dxUninstall {color:#d6adb0;background:transparent;border:1px solid #66434a;}
            QPushButton#dxConfirmRemove {color:white;background:#81363b;border:1px solid #dc727b;}
            QPushButton:disabled {color:#6c8495;border-color:#223442;background:#14212a;}
            QCheckBox {color:#e7f0f9;spacing:10px;background:transparent;}
            QCheckBox::indicator {width:22px;height:22px;background:#101e28;border:1px solid #758997;border-radius:3px;}
            QCheckBox::indicator:checked {background:#59d5e5;border:5px solid #1d5360;width:14px;height:14px;}
            QLineEdit {background:#17252f;border:1px solid #54dfee;color:white;font-size:25px;padding:4px;}
        )");
        label(this,"DX CLUSTER",22,36,177,44,"#f0f6fc",23);
        state=label(this,"",202,36,517,44,"#69e9fa",17);
        back=button(this,"Close",899,36,103,44,[this]{leave();},"dxBack");
        QStringList titles={"Spots","Nodes","Filters","Lists && log","Raw feed","Location","Display"};
        const int left[]={22,137,257,382,542,697,852,1002};
        for(int i=0;i<detailsPage;++i){
            tabs[i]=button(this,titles[i],left[i],83,left[i+1]-left[i],41,[=]{showPage(i);},"dxTab"+QString::number(i));
            tabs[i]->setProperty("tab",true);tabs[i]->setCheckable(true);
        }
        subhead=label(this,"",22,83,980,41,"#eec363",16);
        for(auto &p:pages){p=new QWidget(this);p->setGeometry(22,130,980,398);}
        note=label(this,"",22,534,748,42,"#afc6d4",16);
        save=button(this,"Save",801,534,201,42,[this]{apply(false);},"dxSave");
        link=button(this,"Connect",728,36,160,44,[this]{
            if(!this->radio.snapshot.enabled){
                if(draft.login.isEmpty() && current!=servers){showPage(servers);report("Enter your login callsign");return;}
                apply(true);return;
            }
            auto f=this->feed;auto c=this->radio.cfg;
            QMetaObject::invokeMethod(f,[f,c]{f->configure(c,false);},Qt::QueuedConnection);
        },"dxConnect");
        keyboardPage();connection();filters();logPage();spotPage();detailPage();rawPage();location();areaPicker();removalPage();updateControls();displayOptions();
    }
    void open(){
        if(maintenance)return;
        spotScroll->setValue(0);draft=radio.cfg;
        paused=frozen=false;serial=~quint64(0);nodeOffset=scopeIndex=0;search.clear();
        selectNode();
        if(draft.custom.contains(draft.endpoint()))directory(true);
        showPage(draft.login.isEmpty()?servers:spots);
        present();
    }
    void present(){
        move(parentWidget()->mapToGlobal({0,0}));
        show();raise();activateWindow();
    }
    void showDetail(Spot s,bool direct){
        if(maintenance)return;
        fromPan=direct;chosen=s;
        showPage(detailsPage);
        split->setVisible(s.offset!=0 && band(s.hz)==band(s.hz+s.offset));
        split->setText("Split   ·   "+frequency(s.hz+s.offset)+" kHz");
        auto dist=s.km<0?QString():QString("   %1%2 km").arg(s.estimated?"~":"").arg(s.km);
        QString info=s.call+"     "+frequency(s.hz)+" kHz     "+s.mode+"     "+s.country+
            "\n\nReported by "+s.by+"   "+s.region+"   "+s.origin+"   "+s.locator+dist+
            "\n"+QDateTime::fromSecsSinceEpoch(s.seen,Qt::UTC).toString("HH:mm 'UTC'")+"     "+
            QString::number(s.reports)+(s.reports==1?" spotter     ":" spotters     ")+(s.robot?"Skimmer":"Human")+
            (s.watched?"     Watched":"")+(s.worked?"     Worked":s.needed?"     New country":"")+
            "\n\n"+s.note;
        detail->setText(info);
        present();
    }

    void refresh(){
        if(current==displayPage){
            auto s=externalScreen();
            monitorStatus->setText(s?QString("%1   ·   %2 × %3").arg(s->name()).arg(s->size().width()).arg(s->size().height()):
                "No separate monitor detected. The saved view starts when one is available.");
        }
        const auto &s=radio.snapshot;
        if(reading>=0 && s.scan!=reading){
            reading=-1;front=s.usbFiles;paths=front.keys();fileRows();
        }
        auto status=s.status+"   ·   "+radio.cfg.host+"   ·   "+QString::number(s.stored)+" cached";
        state->setText(state->fontMetrics().elidedText(status,Qt::ElideRight,state->width()));
        link->setText(s.enabled?"Disconnect":"Connect");
        save->setText(s.enabled&&changedNode()?"Save and switch":"Save settings");
        log->setText(s.log);
        if(QDateTime::currentMSecsSinceEpoch()>until){
            QString hint;
            if(current==displayPage)hint="Tap Save to apply the display choice.";
            else if(current==updatePage)hint="Keep the drive connected until the check or update finishes.";
            else if(current==removal)hint=maintenance?"Removing DX Cluster…":"Cancel or Back keeps DX Cluster installed.";
            else if(!radio.available())hint="Panadapter interface unavailable";
            else if(current==spots){
                hint=QString("%1 matching   ·   %2 reports   ·   %3").arg(s.spots.size()).arg(s.reports)
                     .arg((radio.cfg.rxCountries.isEmpty() && radio.cfg.rxStates.isEmpty())?"All spotter locations":"Location filter active");
                if(!radio.cfg.rxStates.isEmpty() && !s.regions && s.reports)hint="No spotter states received. Check Location and the raw feed.";
            }else if(current==raw)hint="Incoming lines before filtering   ·   Latest 300 in memory";
            else if(current==servers)hint=QString("%1 nodes   ·   %2 favorites   ·   %3 custom").arg(nodes(draft).size()).arg(draft.favorites.size()).arg(draft.custom.size());
            else if(current==detailsPage)hint="Tune to the exact reported frequency";
            else if(current==keyboard)hint="Done accepts the entry. Back cancels.";
            else if(current==areaPage)hint=QString("%1 reports with a state or province").arg(s.regions);
            else if(current==picker)hint="Empty selection allows all locations. Back discards changes.";
            else if(current==filterPage)hint="Other includes reports with no stated mode.";
            note->setText(hint);
        }
        if(current==raw){
            recent->setEnabled(s.ready);
            pause->setText(paused?"Resume":"Pause");
            rawInfo->setText(QString("%1   ·   %2 lines   ·   %3 spots").arg(paused?"Paused":s.ready?"Live":"Idle").arg(s.raw.size()).arg(s.reports));
            if(!paused && serial!=s.serial){
                auto lines=s.raw;
                if(!s.partial.isEmpty())lines.append(s.partial);
                terminal->setPlainText(lines.join('\n'));
                auto b=terminal->verticalScrollBar();b->setValue(b->maximum());
                serial=s.serial;
            }
            return;
        }
        if(current!=spots)return;
        for(auto b:rows)if(b->isDown())return;
        if(!s.enabled)frozen=false;
        auto freeze=pages[spots]->findChild<QPushButton*>("dxFreeze");
        freeze->setText(frozen?"Resume":"Pause");freeze->setChecked(frozen);
        if(frozen || (s.enabled && spotScroll->isSliderDown()))return;
        if(revision!=s.revision){
            revision=s.revision;
            // Follow new reports at the top. Otherwise keep the first visible
            // station in place if other stations are added or expire above it.
            int top=spotScroll->value();
            if(top>0 && top<listed.size()){
                const auto &anchor=listed.at(top);
                for(int i=0;i<s.spots.size();++i){
                    const auto &candidate=s.spots.at(i);
                    if(candidate.call==anchor.call && candidate.hz==anchor.hz){top=i;break;}
                }
            }
            listed=s.spots;
            QSignalBlocker block(spotScroll);
            spotScroll->setRange(0,qMax(0,listed.size()-spotCount));
            spotScroll->setValue(top);
            spotScroll->setVisible(spotScroll->maximum()>0);
            empty->setVisible(listed.isEmpty());
            empty->setText(!s.enabled?"Select a node and connect to start receiving spots.":
                s.stored?"All cached spots are hidden by the current filters. Check Filters and Location.":
                s.reports?"No reports within the configured lifetime.":
                s.unparsed?"Spot format unrecognized. Check Raw feed.":"Waiting for reports from the node. Open Raw feed to see the session.");
        }
        renderSpots();
    }
private:
    void renderSpots(){
        const int top=spotScroll->value();
        previous->setEnabled(top>0);
        next->setEnabled(top<spotScroll->maximum());
        summary->setText(listed.isEmpty()?"0 matching spots":
            QString("%1–%2 of %3   ·   Tap a row for details").arg(top+1).arg(qMin(top+spotCount,listed.size())).arg(listed.size()));
        for(int i=0;i<spotCount;i++){
            auto b=rows[i];b->setVisible(top+i<listed.size());
            // Scrolling during a press must not open a different station.
            if(b->isDown())b->setDown(false);
            if(top+i>=listed.size())continue;
            b->set(spotCells(listed.at(top+i)));
        }
    }
};
}

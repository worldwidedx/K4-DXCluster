#pragma once
#include <QLayout>
#include <QPointer>
#include <QPushButton>
#include <QStylePainter>
#include <QStyleOptionButton>
#include <QTimer>

class DxButton final:public QPushButton {
    QPointer<QWidget> fn;
    bool pending=false;
    void place(){
        if(!fn || !fn->layout() || !isVisible())return;
        const auto peers=parentWidget()->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly);
        for(int i=0;i<7 && i<fn->layout()->count();++i){
            auto key=fn->layout()->itemAt(i)->widget();
            if(!key || key->geometry().isEmpty())continue;
            const auto slot=key->geometry();
            bool used=false;
            for(auto peer:peers){
                if(peer!=this && !peer->isHidden() && peer->geometry().intersects(slot)){
                    used=true;break;
                }
            }
            if(!used){
                if(geometry()!=slot)setGeometry(slot);
                return;
            }
        }
        // Never cover another app if every slot is occupied.
        resize(0,0);
    }
    void schedule(){
        if(pending || !isVisible())return;
        pending=true;
        QTimer::singleShot(0,this,[this]{pending=false;place();});
    }
    void showEvent(QShowEvent *event)override{
        QPushButton::showEvent(event);
        // The host assigns consecutive slots, but peers can subsequently
        // move themselves or reserve a position such as the K4 Games key.
        for(auto peer:parentWidget()->findChildren<QWidget*>(QString(),Qt::FindDirectChildrenOnly))
            if(peer!=this)peer->installEventFilter(this);
        schedule();
    }
    bool eventFilter(QObject *object,QEvent *event)override{
        switch(event->type()){
        case QEvent::Move:case QEvent::Resize:case QEvent::Show:case QEvent::Hide:
            schedule();break;
        default:break;
        }
        return QPushButton::eventFilter(object,event);
    }
    void moveEvent(QMoveEvent *event)override{
        QPushButton::moveEvent(event);
        schedule();
    }
public:
    DxButton(QWidget *fn,QWidget *row):QPushButton("DX CLUSTER",row),fn(fn){
        setObjectName("dxButton");
    }
    void paintEvent(QPaintEvent *) override {
        QStyleOptionButton face;
        initStyleOption(&face);
        face.text.clear();
        QStylePainter p(this);
        p.drawControl(QStyle::CE_PushButton,face);
        QFont f("DejaVu Sans");
        f.setBold(true);
        f.setPixelSize(16);
        while(f.pixelSize()>10 && QFontMetrics(f).horizontalAdvance(text())>width()-8)
            f.setPixelSize(f.pixelSize()-1);
        p.setFont(f);p.setPen(Qt::white);
        p.drawText(rect(),Qt::AlignCenter,text());
    }
};

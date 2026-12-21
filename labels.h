#pragma once
#include "spots.h"
#include <QPainter>
namespace dx {
struct Label {
    Spot spot;
    QRect box;
    QImage image;
    int frequencyX()const{return box.x()+box.width()/2;}
};
// Build narrow strokes once per layout. Skip the padded text on lower rows
// and share one stroke for calls that fall on the same frequency pixel.
inline QVector<QRect> leaders(const QVector<Label> &labels,int bottom){
    QVector<QRect> strokes;
    QMap<int,int> starts;
    for(const auto &l:labels){
        auto &y=starts[l.frequencyX()];
        y=qMax(y,l.box.bottom()+2);
    }
    const int end=bottom-SpectrumLayout::gap; // exclusive
    for(auto it=starts.cbegin();it!=starts.cend();++it){
        int x=it.key(),y=it.value();
        while(y<end){
            int stop=end,resume=end;
            for(const auto &l:labels){
                auto r=l.box.adjusted(-1,-1,1,1);
                if(x<r.left() || x>r.right() || r.bottom()<y || r.top()>=stop)continue;
                stop=r.top();resume=r.bottom()+1;
            }
            if(stop>y)strokes.append(QRect(x,y,1,stop-y));
            y=resume;
        }
    }
    return strokes;
}
inline QVector<Label> place(const QVector<Spot> &spots,QSize size,bool dual,int wf,qint64 center,
                            int span,qint64 now,int minutes,QCache<QString,QImage> *cache=nullptr){
    QVector<Label> labels;
    auto layout=SpectrumLayout::forPane(dual,size.height(),wf);
    if(!layout.rows || span<=0 || center<=0)return labels;
    int used[5]={};
    QFont font("DejaVu Sans");
    font.setPixelSize(15);font.setBold(true);
    QFontMetrics metrics(font);
    for(const auto &s:spots){
        if(labels.size()>=layout.capacity())break;
        if(qAbs(s.hz-center)*2>span || now-s.seen>=minutes*60)continue;
        int x=qRound(size.width()*(.5+double(s.hz-center)/span));
        QString text=(s.watched?"*":"")+s.call+(s.worked?" ~":s.needed?" +":"");
        int w=metrics.horizontalAdvance(text)+6;
        if(x-w/2<32 || x+(w+1)/2>size.width()-3)continue;
        for(int row=0;row<layout.rows;++row){
            if(used[row]>=layout.perRow())continue;
            int y=layout.y(row*layout.perRow());
            QRect box(x-w/2,y+2,w,17);
            bool free=true;
            for(const auto &l:labels) if(l.box.adjusted(-3,0,3,0).intersects(box)){free=false;break;}
            if(!free)continue;
            double age=qBound(0.,double(now-s.seen)/(minutes*60),1.);
            int brightness=255-qRound(127*qMax(0.,(age*6-1)/5));
            auto key=text+":"+QString::number(brightness);
            if(cache){
                if(auto image=cache->object(key)){
                    labels.append(Label{s,box,*image});
                    ++used[row];
                    break;
                }
            }
            QImage img(w,22,QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.setFont(font);
            p.setPen(Qt::black);
            for(int a=-1;a<=1;a++)for(int b=-1;b<=1;b++)
                if(a || b)p.drawText(img.rect().translated(a,b),Qt::AlignCenter,text);
            p.setPen(QColor(brightness,brightness,brightness));
            p.drawText(img.rect(),Qt::AlignCenter,text);
            p.end();
            if(cache)cache->insert(key,new QImage(img),int(img.sizeInBytes()));
            labels.append(Label{s,box,img});
            ++used[row];
            break;
        }
    }
    return labels;
}
}

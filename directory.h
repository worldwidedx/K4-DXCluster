#pragma once
#include "spots.h"

namespace dx {
struct Node {
    QString name,host,kind;
    int port;
    QString id() const{return host.toLower()+":"+QString::number(port);}
};
// Offline starting directory. Sources and date are recorded in APP.md.
inline QVector<Node> nodes(const Config &cfg){
    QVector<Node> result{
        {"VE7CC","ve7cc.net","CC",23},{"W3LPL","dxc.w3lpl.net","Spider",7373},
        {"K2CAN","k2can.us","CC",7373},{"AE5E","dxspots.com","CC",23},
        {"GB7DXG","gb7dxg.lebs.org.uk","Spider",7300},{"IK7NXU-6","ik7nxu.dyndns.org","Spider",7300},
        {"IT9OBK-6","it9obk.org","Spider",41112},{"LA3WAA-6","la3waa.ddns.net","CC",8000},
        {"MX0NCA-2","dxc.mx0nca.uk","Spider",7373},{"N4ZKF-1","dxc.n4zkf.com","CC",7373},
        {"NX9G","dxc.f2f.us","Spider",7300},{"OE3XHQ-1","dxcluster.oevsv.at","Spider",7300},
        {"OH2J","ham.connect.fi","Spider",7300},{"ON0DXK-5","on0dxk.dyndns.org","CC",8000},
        {"PA0ESH-3","dxcluster.pa0esh.nl","Spider",7300},{"S50CLX","s50clx.infrax.si","Spider",41112},
        {"VA3SDX","va3sdx.va3cw.ca","Spider",7300},{"VE2HEW-5","dx.ve2hew.com","Spider",7300},
        {"VE3EID-1","cluster.ve3eid.com","CC",9000},{"VE3EY-7","dx.fireroute.com","Spider",7300},
        {"VE6DXC","dxc.middlebrook.ca","Spider",8000},{"VK2AZ-2","dx.vkspotter.com","Spider",7300},
        {"VK5GR-2","gate.vk5gr.id.au","Spider",7300},{"W0MU-1","w0mu.net","CC",7373},
        {"W1DX","dxc.dxusa.net","Spider",7373},{"W3GQ","w3gq.no-ip.com","CC",7373},
        {"W4MYA","dxc.w4mya.us","CC",7373},{"W6RFU","ucsbdx.ece.ucsb.edu","Spider",7300},
        {"W6RK-2","cluster.w6rk.com","Spider",7300},{"W8WTS-3","dxc.w8wts.net","CC",7373},
        {"W9AEK","dx.svs.com","Spider",7300},{"W9TY-1","dxc.metrodxclub.com","Spider",7300}
    };
    for(auto it=cfg.custom.cbegin();it!=cfg.custom.cend();++it){
        auto k=it.key();
        result.prepend({it.value(),k.section(':',0,0),"Custom",k.section(':',1).toInt()});
    }
    return result;
}
}

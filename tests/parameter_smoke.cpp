#include "Vehicle.h"
#include <QCoreApplication>
#include <QDebug>
#include <QNetworkDatagram>
#include <cstring>
#include <algorithm>

int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    QUdpSocket sender,probe;
    if(!sender.bind(QHostAddress::LocalHost,quint16(0)) || !probe.bind(QHostAddress::LocalHost,quint16(0))) return 1;
    auto port=probe.localPort(); probe.close();
    Vehicle vehicle; vehicle.openUdp(port);
    auto *store=vehicle.parameters();
    auto *ftp=qobject_cast<MavFtp*>(vehicle.ftpObject());if(!ftp)return 1;
    auto send=[&](const mavlink_message_t &m){uint8_t b[MAVLINK_MAX_PACKET_LEN];int n=mavlink_msg_to_send_buffer(b,&m);sender.writeDatagram(reinterpret_cast<const char*>(b),n,QHostAddress::LocalHost,port);};
    auto hb=[&]{mavlink_message_t m{};mavlink_msg_heartbeat_pack_chan(42,1,MAVLINK_COMM_1,&m,MAV_TYPE_QUADROTOR,MAV_AUTOPILOT_ARDUPILOTMEGA,MAV_MODE_FLAG_CUSTOM_MODE_ENABLED,5,MAV_STATE_ACTIVE);send(m);};
    auto param=[&](uint8_t sys,const char *name,float value,uint8_t type,uint16_t index){char id[16]{};std::memcpy(id,name,std::min<size_t>(16,std::strlen(name)));mavlink_message_t m{};mavlink_msg_param_value_pack_chan(sys,1,MAVLINK_COMM_1,&m,id,value,type,3,index);send(m);};
    bool listRequested=false, recovered=false, illegal=false;
    QObject::connect(&sender,&QUdpSocket::readyRead,&app,[&]{
        while(sender.hasPendingDatagrams()) {
            auto d=sender.receiveDatagram(); mavlink_message_t m{};mavlink_status_t st{};
            for(unsigned char c:d.data()) if(mavlink_parse_char(MAVLINK_COMM_2,c,&m,&st)==MAVLINK_FRAMING_OK) {
                if(m.msgid==MAVLINK_MSG_ID_PARAM_REQUEST_LIST) {mavlink_param_request_list_t x{};mavlink_msg_param_request_list_decode(&m,&x);listRequested=x.target_system==42 && x.target_component==1;}
                if(m.msgid==MAVLINK_MSG_ID_PARAM_SET) illegal=true;
                if(m.msgid==MAVLINK_MSG_ID_PARAM_REQUEST_READ) {mavlink_param_request_read_t x{};mavlink_msg_param_request_read_decode(&m,&x);if(x.target_system==42 && x.target_component==1 && x.param_index==1) {recovered=true;param(42,"ATC_RAT_PIT_P",0.125f,MAV_PARAM_TYPE_REAL32,1);}}
            }
        }
    });
    QTimer heartbeat; QObject::connect(&heartbeat,&QTimer::timeout,&app,hb);heartbeat.start(500); hb();
    QTimer::singleShot(200,&app,[&]{if(!vehicle.connected()){app.exit(2);return;}vehicle.refreshParameters();});
    QTimer::singleShot(450,&app,[&]{
        if(!listRequested){qCritical()<<"PARAM_REQUEST_LIST not received";app.exit(3);return;}
        param(42,"SYSID_THISMAV",42,MAV_PARAM_TYPE_INT16,0);
        param(42,"SYSID_THISMAV",42,MAV_PARAM_TYPE_INT16,0); // duplicate
        param(42,"ABCDEFGHIJKLMNOP",-7,MAV_PARAM_TYPE_INT8,2); // full 16 bytes, no terminator
        param(99,"WRONG_SYSTEM",99,MAV_PARAM_TYPE_INT16,1);
    });
    QTimer::singleShot(1000,&app,[&]{if(!ftp->blocked()||vehicle.canRefreshParameters()||store->received()!=2||store->total()!=3||!store->busy()||store->complete()){qCritical()<<"Duplicate / source filtering failed";app.exit(4);}});
    QTimer::singleShot(5000,&app,[&]{
        if(ftp->blocked()||!vehicle.canRefreshParameters()||!recovered||illegal||!store->complete()||store->busy()||store->received()!=3||store->rows().size()!=3){qCritical()<<"Recovery failed"<<store->status()<<store->rows();app.exit(5);return;}
        auto rows=store->rows();
        if(rows[0].toMap().value("name").toString()!="ABCDEFGHIJKLMNOP" || rows[0].toMap().value("value").toString()!="-7" || rows[1].toMap().value("value").toString()!="0.125") {qCritical()<<"Parameter decoding failed"<<rows;app.exit(6);return;}
        vehicle.refreshParameters(); store->cancel();
        if(store->busy()||store->complete()){app.exit(7);return;}
        vehicle.disconnectVehicle();
        if(store->received()!=0||store->total()!=0||!store->rows().isEmpty()){app.exit(8);return;}
        qInfo()<<"Read-only parameter download, recovery, cancellation and reset OK";app.quit();
    });
    QTimer::singleShot(8000,&app,[&]{app.exit(9);});
    return app.exec();
}

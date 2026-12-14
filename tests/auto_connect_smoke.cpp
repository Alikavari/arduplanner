#include "Vehicle.h"
#include <QCoreApplication>
#include <QDebug>

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    QUdpSocket sender, reserve;
    if(!sender.bind(QHostAddress::LocalHost,quint16(0)) || !reserve.bind(QHostAddress::LocalHost,quint16(0)))return 1;
    const quint16 port=reserve.localPort();reserve.close();
    Vehicle vehicle;
    // Never open real USB devices in this automated test.
    vehicle.setAutoDiscovery(true,port,false);
    if(vehicle.active() || !vehicle.autoDiscovery())return 2;
    auto hb=[&](uint8_t sys,uint8_t autopilot,uint8_t type){
        mavlink_message_t m{};
        mavlink_msg_heartbeat_pack_chan(sys,1,MAVLINK_COMM_1,&m,type,autopilot,0,0,MAV_STATE_ACTIVE);
        uint8_t b[MAVLINK_MAX_PACKET_LEN];const int n=mavlink_msg_to_send_buffer(b,&m);
        sender.writeDatagram(reinterpret_cast<const char*>(b),n,QHostAddress::LocalHost,port);
    };
    auto valid=[&]{hb(42,MAV_AUTOPILOT_ARDUPILOTMEGA,MAV_TYPE_QUADROTOR);};
    // Coarse timers may coalesce the heartbeat and assertion 200 ms apart.
    QTimer::singleShot(50,Qt::PreciseTimer,&app,[&]{hb(255,MAV_AUTOPILOT_INVALID,MAV_TYPE_GCS);});
    QTimer::singleShot(150,Qt::PreciseTimer,&app,[&]{if(vehicle.active()||vehicle.connected()){app.exit(3);return;}valid();});
    QTimer::singleShot(350,Qt::PreciseTimer,&app,[&]{if(!vehicle.connected()||vehicle.data().value("system").toInt()!=42||!vehicle.linkDescription().contains("UDP")){app.exit(4);return;}});
    // No further heartbeat: auto discovery should restart after the 3.5 s timeout.
    QTimer::singleShot(4300,Qt::PreciseTimer,&app,[&]{if(vehicle.connected()||!vehicle.autoDiscovery()||!vehicle.data().isEmpty()){app.exit(5);return;}});
    QTimer::singleShot(5300,Qt::PreciseTimer,&app,valid);
    QTimer::singleShot(5500,Qt::PreciseTimer,&app,[&]{if(!vehicle.connected()){app.exit(6);return;}vehicle.disconnectVehicle();valid();});
    QTimer::singleShot(5800,Qt::PreciseTimer,&app,[&]{if(vehicle.active()||vehicle.autoDiscovery()){app.exit(7);return;}vehicle.setAutoDiscovery(true,port,false);valid();});
    QTimer::singleShot(6100,Qt::PreciseTimer,&app,[&]{if(!vehicle.connected()){app.exit(8);return;}vehicle.disconnectVehicle();vehicle.openUdp(port);valid();});
    QTimer::singleShot(6400,Qt::PreciseTimer,&app,[&]{if(!vehicle.connected()||vehicle.autoDiscovery()){app.exit(9);return;}qInfo()<<"Auto discovery, heartbeat filtering, reconnect, manual pause and manual UDP OK";app.quit();});
    QTimer::singleShot(9500,Qt::PreciseTimer,&app,[&]{app.exit(10);});
    return app.exec();
}

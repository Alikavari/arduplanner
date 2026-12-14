#include "Vehicle.h"
#include <QCoreApplication>
#include <QDebug>
#include <cmath>
#include <cstring>

int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    QUdpSocket sender, probe;
    if(!sender.bind(QHostAddress::LocalHost,quint16(0)) || !probe.bind(QHostAddress::LocalHost,quint16(0)))return 1;
    const quint16 port=probe.localPort();probe.close();
    Vehicle vehicle;vehicle.openUdp(port);if(!vehicle.active())return 2;
    auto send=[&](const mavlink_message_t &m){uint8_t b[MAVLINK_MAX_PACKET_LEN];const int n=mavlink_msg_to_send_buffer(b,&m);sender.writeDatagram(reinterpret_cast<const char*>(b),n,QHostAddress::LocalHost,port);};
    auto hb=[&](uint8_t sys,uint8_t autopilot,uint8_t type){mavlink_message_t m{};mavlink_msg_heartbeat_pack_chan(sys,1,MAVLINK_COMM_1,&m,type,autopilot,MAV_MODE_FLAG_CUSTOM_MODE_ENABLED,5,MAV_STATE_ACTIVE);send(m);};
    QTimer::singleShot(20,&app,[&]{hb(255,MAV_AUTOPILOT_INVALID,MAV_TYPE_GCS);});
    QTimer::singleShot(100,&app,[&]{if(vehicle.connected()){qCritical()<<"GCS heartbeat accepted";app.exit(3);return;}hb(42,MAV_AUTOPILOT_ARDUPILOTMEGA,MAV_TYPE_QUADROTOR);});
    QTimer::singleShot(200,&app,[&]{mavlink_message_t m{};mavlink_msg_attitude_pack_chan(42,1,MAVLINK_COMM_1,&m,0,0.2f,-0.1f,0,0,0,0);send(m);mavlink_msg_global_position_int_pack_chan(42,1,MAVLINK_COMM_1,&m,0,350000000,510000000,1200000,12300,300,400,-100,9000);send(m);});
    QTimer::singleShot(220,&app,[&]{
        mavlink_message_t m{};mavlink_scaled_imu2_t imu{};imu.xacc=-42;
        mavlink_msg_scaled_imu2_encode_chan(42,1,MAVLINK_COMM_1,&m,&imu);send(m);
        imu.xacc=99;mavlink_msg_scaled_imu2_encode_chan(43,1,MAVLINK_COMM_1,&m,&imu);send(m);
    });
    QTimer::singleShot(440,&app,[&]{
        if(vehicle.statusRaw().value("scaled_imu2.xacc").toString()!="-42 mG"||vehicle.data().value("imu2_ax").toInt()!=-42){
            qCritical()<<"Status diagnostic target filtering failed";app.exit(18);
        }
    });
    auto battery = [&](int id, int mv) {
        mavlink_battery_status_t packet{};
        packet.id = id;
        for (int i = 0; i < 10; ++i) packet.voltages[i] = UINT16_MAX;
        if (mv) packet.voltages[0] = mv;
        packet.voltages_ext[0] = mv ? 4000 : 0;
        packet.temperature = mv ? 2370 : INT16_MAX;
        packet.current_battery = mv ? 380 : -1;
        packet.battery_remaining = mv ? 75 : -1;
        mavlink_message_t m{};
        mavlink_msg_battery_status_encode_chan(42,1,MAVLINK_COMM_1,&m,&packet);
        send(m);
    };
    QTimer::singleShot(250,&app,[&]{battery(0,40000); battery(1,36000);});
    QTimer::singleShot(420,&app,[&]{
        const auto d = vehicle.data();
        if (d.value("voltage").toDouble()!=44 || d.value("battery").toInt()!=75 ||
            d.value("battery2_voltage").toDouble()!=40 || d.value("battery1_voltage_slot11").toDouble()!=4) {
            qCritical()<<"Battery instance or pack voltage mismatch"; app.exit(19);
        }
        battery(0,0);
    });
    QTimer::singleShot(560,&app,[&]{
        const auto d = vehicle.data();
        if (d.contains("voltage") || d.contains("battery") || d.contains("current") ||
            d.contains("battery1_temperature") || d.contains("battery1_voltage_slot11") ||
            d.contains("battery1_voltage_slot1")) {
            qCritical()<<"Invalid battery values still visible"; app.exit(20);
        }
    });
    auto text=[&](uint8_t system,uint8_t severity,const QByteArray &bytes,uint16_t id,uint8_t chunk){
        char buffer[50]{};
        std::memcpy(buffer,bytes.constData(),size_t(qMin(qsizetype(50),bytes.size())));
        mavlink_message_t m{};
        mavlink_msg_statustext_pack_chan(system,1,MAVLINK_COMM_1,&m,severity,buffer,id,chunk);
        send(m);
    };
    QTimer::singleShot(250,&app,[&]{
        text(42,MAV_SEVERITY_WARNING,"PreArm: test",0,0);
        text(43,MAV_SEVERITY_WARNING,"Other system",0,0);
        text(42,MAV_SEVERITY_INFO,QByteArray(50,'A'),17,0);
        text(42,MAV_SEVERITY_INFO," tail",17,1);
        text(42,MAV_SEVERITY_INFO,QByteArray(50,'B'),18,0);
        text(42,MAV_SEVERITY_INFO," missing chunk",18,2);
    });
    QTimer::singleShot(500,&app,[&]{
        const auto messages=vehicle.statusMessages();
        if(messages.size()!=2 || messages[0].toMap().value("text").toString()!="PreArm: test" ||
           messages[0].toMap().value("severity").toInt()!=MAV_SEVERITY_WARNING ||
           messages[1].toMap().value("text").toString()!=QString(50,QChar('A'))+" tail"){
            qCritical()<<"STATUSTEXT assertion failed"<<messages; app.exit(7);return;
        }
        vehicle.clearStatusMessages();
        if(!vehicle.statusMessages().isEmpty()){qCritical()<<"Clear messages failed";app.exit(8);}
    });
    QTimer::singleShot(450,&app,[&]{auto d=vehicle.data();if(!vehicle.connected()||d.value("mode").toString()!="LOITER"||d.value("system").toInt()!=42||std::abs(d.value("lat").toDouble()-35)>1e-6||std::abs(d.value("speed").toDouble()-5)>1e-6||std::abs(d.value("alt").toDouble()-12.3)>1e-6||!d.contains("roll")){qCritical()<<"Telemetry assertion failed"<<vehicle.status()<<d;app.exit(4);}});
    auto sensorHealth=[&](uint32_t present,uint32_t enabled,uint32_t healthy){
        mavlink_sys_status_t packet{};
        packet.onboard_control_sensors_present=present;
        packet.onboard_control_sensors_enabled=enabled;
        packet.onboard_control_sensors_health=healthy;
        packet.voltage_battery=12000;
        packet.current_battery=250;
        packet.battery_remaining=80;
        mavlink_message_t m{};
        mavlink_msg_sys_status_encode_chan(42,1,MAVLINK_COMM_1,&m,&packet);
        send(m);
    };
    constexpr uint32_t laser=MAV_SYS_STATUS_SENSOR_LASER_POSITION;
    QTimer::singleShot(600,&app,[&]{sensorHealth(laser,laser,0);});
    QTimer::singleShot(750,&app,[&]{
        const auto d=vehicle.data();
        if(!vehicle.hudWarnings().contains("Bad LiDAR Health")||d.value("lidar_health").toString()!="Fault"||std::abs(d.value("current").toDouble()-2.5)>1e-6||std::abs(d.value("altasl").toDouble()-1200)>1e-6){qCritical()<<"Sensor health/status assertion failed"<<d;app.exit(9);}
        sensorHealth(laser,laser,laser);
    });
    QTimer::singleShot(900,&app,[&]{
        if(vehicle.hudWarnings().contains("Bad LiDAR Health")||vehicle.data().value("lidar_health").toString()!="Healthy"){qCritical()<<"Recovered health not cleared";app.exit(10);}
        sensorHealth(laser,0,0);
    });
    QTimer::singleShot(1050,&app,[&]{
        if(vehicle.hudWarnings().contains("Bad LiDAR Health")||vehicle.data().value("lidar_health").toString()!="Disabled"){qCritical()<<"Disabled sensor incorrectly flagged";app.exit(11);}
        sensorHealth(0,0,0);
    });
    QTimer::singleShot(1200,&app,[&]{
        if(vehicle.hudWarnings().contains("Bad LiDAR Health")||vehicle.data().value("lidar_health").toString()!="Not present"){qCritical()<<"Absent sensor incorrectly flagged";app.exit(12);}
    });
    auto named=[&](uint8_t sys, float value){
        mavlink_message_t m{}; const char name[10]="EKF3_SRC";
        mavlink_msg_named_value_float_pack_chan(sys,1,MAVLINK_COMM_1,&m,0,name,value);send(m);
    };
    QTimer::singleShot(1300,&app,[&]{text(42,MAV_SEVERITY_INFO,"Using EKF Source Set 2",0,0);});
    QTimer::singleShot(1450,&app,[&]{
        if(vehicle.data().value("ekf3_source_event").toInt()!=2||vehicle.data().contains("ekf3_source")){qCritical()<<"EKF source event failed";app.exit(13);return;}
        named(42,3);named(43,1);
    });
    QTimer::singleShot(1600,&app,[&]{
        if(vehicle.data().value("ekf3_source").toInt()!=3||vehicle.data().contains("ekf3_source_event")){qCritical()<<"EKF live source failed";app.exit(14);return;}
        named(42,1.5f);
    });
    QTimer::singleShot(1750,&app,[&]{
        if(vehicle.data().contains("ekf3_source")){qCritical()<<"Invalid EKF source accepted";app.exit(15);return;}
        named(42,1);
    });
    QTimer::singleShot(1900,&app,[&]{if(vehicle.data().value("ekf3_source").toInt()!=1){qCritical()<<"EKF source update failed";app.exit(16);}});
    QTimer::singleShot(3000,&app,[&]{hb(42,MAV_AUTOPILOT_ARDUPILOTMEGA,MAV_TYPE_QUADROTOR);});
    QTimer::singleShot(5600,&app,[&]{if(!vehicle.connected()||vehicle.data().contains("ekf3_source")){qCritical()<<"Stale EKF source not cleared";app.exit(17);}});
    QTimer::singleShot(7100,&app,[&]{if(vehicle.connected()||!vehicle.data().isEmpty()||!vehicle.statusRaw().isEmpty()||!vehicle.hudWarnings().isEmpty()){qCritical()<<"Heartbeat timeout did not invalidate telemetry";app.exit(5);return;}qInfo()<<"UDP heartbeat, decoding and timeout OK";app.quit();});
    QTimer::singleShot(8500,&app,[&]{app.exit(6);});
    return app.exec();
}

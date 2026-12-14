#include "Vehicle.h"
#include <QSerialPortInfo>
#include <QNetworkDatagram>
#include <QtMath>
#include <QDateTime>
#include <cmath>
#include <algorithm>

namespace {
constexpr uint8_t GcsId=255, GcsComp=190;
struct Rate { uint32_t id; int hz; };
constexpr Rate rates[]={{MAVLINK_MSG_ID_ATTITUDE,10},{MAVLINK_MSG_ID_GLOBAL_POSITION_INT,5},
 {MAVLINK_MSG_ID_VFR_HUD,4},{MAVLINK_MSG_ID_GPS_RAW_INT,2},{MAVLINK_MSG_ID_SYS_STATUS,2},
 {MAVLINK_MSG_ID_BATTERY_STATUS,1},{MAVLINK_MSG_ID_RANGEFINDER,4},{MAVLINK_MSG_ID_DISTANCE_SENSOR,4},{MAVLINK_MSG_ID_EKF_STATUS_REPORT,1},
 {MAVLINK_MSG_ID_RAW_IMU,2},{MAVLINK_MSG_ID_RC_CHANNELS,2},{MAVLINK_MSG_ID_POWER_STATUS,1},
 {MAVLINK_MSG_ID_VIBRATION,1},{MAVLINK_MSG_ID_AHRS2,1},{MAVLINK_MSG_ID_SERVO_OUTPUT_RAW,1},{MAVLINK_MSG_ID_MISSION_CURRENT,1}};
struct Sensor { uint32_t bit; const char *key; const char *warning; };
constexpr Sensor sensors[] = {
 {MAV_SYS_STATUS_SENSOR_3D_GYRO,"gyro_health","Bad Gyro Health"},
 {MAV_SYS_STATUS_SENSOR_3D_ACCEL,"accel_health","Bad Accelerometer Health"},
 {MAV_SYS_STATUS_SENSOR_3D_MAG,"compass_health","Bad Compass Health"},
 {MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE,"barometer_health","Bad Barometer Health"},
 {MAV_SYS_STATUS_SENSOR_DIFFERENTIAL_PRESSURE,"airspeed_health","Bad Airspeed Health"},
 {MAV_SYS_STATUS_SENSOR_GPS,"gps_health","Bad GPS Health"},
 {MAV_SYS_STATUS_SENSOR_OPTICAL_FLOW,"flow_health","Bad Optical Flow Health"},
 {MAV_SYS_STATUS_SENSOR_VISION_POSITION,"vision_health","Bad Vision Position Health"},
 {MAV_SYS_STATUS_SENSOR_LASER_POSITION,"lidar_health","Bad LiDAR Health"},
 {MAV_SYS_STATUS_SENSOR_RC_RECEIVER,"rc_health","Bad RC Receiver Health"},
 {MAV_SYS_STATUS_AHRS,"ahrs_health","Bad AHRS Health"},
 {MAV_SYS_STATUS_TERRAIN,"terrain_health","Bad Terrain Health"},
 {MAV_SYS_STATUS_SENSOR_BATTERY,"battery_health","Bad Battery Health"},
 {MAV_SYS_STATUS_PREARM_CHECK,"prearm_health","PreArm Check Failed"}
};
QString copterMode(uint32_t n) {
    switch(n) {case 0:return "STABILIZE";case 1:return "ACRO";case 2:return "ALT HOLD";case 3:return "AUTO";case 4:return "GUIDED";case 5:return "LOITER";case 6:return "RTL";case 7:return "CIRCLE";case 9:return "LAND";case 11:return "DRIFT";case 13:return "SPORT";case 14:return "FLIP";case 15:return "AUTOTUNE";case 16:return "POSHOLD";case 17:return "BRAKE";case 18:return "THROW";case 19:return "AVOID ADSB";case 20:return "GUIDED NO GPS";case 21:return "SMART RTL";case 22:return "FLOWHOLD";case 23:return "FOLLOW";case 24:return "ZIGZAG";case 25:return "SYSTEMID";case 26:return "AUTOROTATE";case 27:return "AUTO RTL";default:return QString("Mode %1").arg(n);}
}
bool autopilotHeartbeat(const mavlink_message_t &m) {
    if(m.msgid != MAVLINK_MSG_ID_HEARTBEAT || m.compid != MAV_COMP_ID_AUTOPILOT1 || m.sysid == 0) return false;
    mavlink_heartbeat_t h{};
    mavlink_msg_heartbeat_decode(&m,&h);
    return h.autopilot == MAV_AUTOPILOT_ARDUPILOTMEGA && h.type != MAV_TYPE_GCS;
}
// Deliberately do not claim arbitrary USB UARTs, GNSS receivers or bootloaders.
int preferredBaud(const QSerialPortInfo &p) {
    const QString label=(p.description()+" "+p.manufacturer()).toLower();
    if(label.contains("bootloader") || label.contains("boot loader") || label.contains("dfu") || label.contains("gps") || label.contains("gnss")) return 0;
    if(label.contains("sik radio") || label.contains("telemetry radio") || label.contains("3dr radio")) return 57600;
    if(label.contains("ardupilot") || label.contains("pixhawk") || label.contains("cube autopilot") || label.contains("cube orange") || label.contains("pixracer") || label.contains("fmu")) return 115200;
    if(p.hasVendorIdentifier() && (p.vendorIdentifier()==0x26ac || p.vendorIdentifier()==0x2dae)) return 115200;
    return 0;
}
bool copter(uint8_t t) { return t==MAV_TYPE_QUADROTOR || t==MAV_TYPE_HEXAROTOR || t==MAV_TYPE_OCTOROTOR || t==MAV_TYPE_TRICOPTER || t==MAV_TYPE_HELICOPTER || t==MAV_TYPE_COAXIAL || t==MAV_TYPE_DODECAROTOR; }
}
Vehicle::Vehicle(QObject *parent):QObject(parent) {
    clock.start(); refreshPorts();
    missionStore.readReady=[this]{return hasHeartbeat&&!closing&&clock.elapsed()-lastHeartbeat<2000&&!setupStore.busy()&&!setupStore.calibrationLocked()&&!ftpStore.busy()&&!parameterStore.busy()&&parameterStore.pendingCount()==0;};
    missionStore.writeReady=[this]{return missionStore.readReady()&&values.contains("armed")&&!values.value("armed").toBool();};
    connect(this,&Vehicle::changed,&missionStore,&MissionStore::availabilityChanged);
    missionStore.send=[this](const mavlink_message_t &m){if(hasHeartbeat&&!closing)send(m);};
    parameterStore.writeReady=[this]{return parameterWriteSafe();};
    setupStore.parameterSnapshot=[this]{return parameterStore.rows();};
    setupStore.snapshotComplete=[this]{return parameterStore.complete();};
    connect(&parameterStore,&ParameterStore::changed,&setupStore,&SetupController::changed);
    const auto updateFtpBlock=[this]{ftpStore.setBlocked(closing || setupStore.busy() || parameterStore.busy() || missionStore.busy());};
    connect(&setupStore,&SetupController::changed,this,updateFtpBlock);
    connect(&missionStore,&MissionStore::changed,this,updateFtpBlock);
    connect(&parameterStore,&ParameterStore::changed,this,updateFtpBlock);
    setupStore.ready=[this]{return hasHeartbeat && clock.elapsed()-lastHeartbeat<2000 && values.contains("armed") && !values.value("armed").toBool() && !ftpStore.busy() && !missionStore.busy() && !parameterStore.busy() && parameterStore.pendingCount()==0;};
    setupStore.gpsReady=[this]{return hasHeartbeat && values.value("fix").toInt()>=3 && timestamps.contains("fix") && clock.elapsed()-timestamps.value("fix")<2000;};
    setupStore.frameEligible=[this]{return hasHeartbeat && values.contains("vehicle_type") && copter(uint8_t(values.value("vehicle_type").toInt()));};
    setupStore.frameRead=[this](const QString &name){
        if(!setupStore.ready()||!setupStore.frameEligible()||(name!="FRAME_CLASS"&&name!="FRAME_TYPE"))return;
        char id[16]{};const auto bytes=name.toLatin1();std::copy(bytes.begin(),bytes.end(),id);
        mavlink_message_t msg{};mavlink_msg_param_request_read_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&msg,sys,comp,id,-1);send(msg);
    };
    setupStore.frameWrite=[this](const QString &name,int value,uint8_t type){
        if(!setupStore.ready()||!setupStore.frameEligible()||(name!="FRAME_CLASS"&&name!="FRAME_TYPE"))return;
        char id[16]{};const auto bytes=name.toLatin1();std::copy(bytes.begin(),bytes.end(),id);
        mavlink_message_t msg{};mavlink_msg_param_set_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&msg,sys,comp,id,float(value),type);send(msg);
    };
    setupStore.hardwareRead=[this](const QString &name){
        if(!setupStore.ready()||(!SetupController::hardwareName(name)&&name!="FRAME_CLASS"&&name!="FRAME_TYPE"))return;
        char id[16]{};const auto b=name.toLatin1();if(b.size()>16)return;std::copy(b.begin(),b.end(),id);
        mavlink_message_t m{};mavlink_msg_param_request_read_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,id,-1);send(m);
    };
    setupStore.hardwareWrite=[this](const QString &name,float value,uint8_t type){
        if(!setupStore.ready()||!SetupController::hardwareName(name))return;
        char id[16]{};const auto b=name.toLatin1();if(b.size()>16)return;std::copy(b.begin(),b.end(),id);
        mavlink_message_t m{};mavlink_msg_param_set_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,id,value,type);send(m);
    };
    setupStore.motorLink=[this]{return hasHeartbeat&&!closing&&clock.elapsed()-lastHeartbeat<2000;};
    setupStore.motorStopTransmit=[this](uint16_t c,float a,float b,float d,float e,float f,float g,float h){
        if(c!=MAV_CMD_DO_MOTOR_TEST||!setupStore.motorRunning()||!setupStore.motorLink()||d!=0||e!=0)return;
        mavlink_message_t m{};mavlink_msg_command_long_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,c,0,a,b,d,e,f,g,h);send(m);
    };
    // Defer until the current MAVLink message and setup state transition finish.
    setupStore.frameRefresh=[this]{QTimer::singleShot(0,this,[this]{refreshParameters();});};
    setupStore.transmit=[this](uint16_t command,float a,float b,float c,float d,float e,float f,float g){
        if(!setupStore.ready())return;
        mavlink_message_t msg{};mavlink_msg_command_long_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&msg,sys,comp,command,0,a,b,c,d,e,f,g);send(msg);
    };
    connect(&ftpStore,&MavFtp::sendPayload,this,[this](const QByteArray &payload){
        if(!hasHeartbeat || setupStore.busy() || payload.size()!=251)return;
        mavlink_message_t m{};
        mavlink_msg_file_transfer_protocol_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,0,sys,comp,reinterpret_cast<const uint8_t*>(payload.constData()));
        send(m);
    });
    connect(&parameterStore,&ParameterStore::requestList,this,[this]{
        if(!hasHeartbeat)return;
        mavlink_message_t m{};
        mavlink_msg_param_request_list_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp);
        send(m);
    });
    connect(&parameterStore,&ParameterStore::requestIndex,this,[this](int index){
        if(!hasHeartbeat)return;
        mavlink_message_t m{}; char id[16]{};
        mavlink_msg_param_request_read_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,id,int16_t(index));
        send(m);
    });
    connect(&parameterStore,&ParameterStore::requestName,this,[this](const QString &name){
        if(!parameterWriteSafe()||!parameterStore.writing())return;
        char id[16]{};const auto b=name.toLatin1();if(b.isEmpty()||b.size()>16)return;std::copy(b.begin(),b.end(),id);
        mavlink_message_t m{};mavlink_msg_param_request_read_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,id,-1);send(m);
    });
    connect(&parameterStore,&ParameterStore::setValue,this,[this](const QString &name,float value,uint8_t type){
        if(!parameterWriteSafe()||!parameterStore.writing())return;
        char id[16]{};const auto b=name.toLatin1();if(b.isEmpty()||b.size()>16)return;std::copy(b.begin(),b.end(),id);
        mavlink_message_t m{};mavlink_msg_param_set_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,id,value,type);send(m);
    });
    connect(&serial,&QSerialPort::readyRead,this,[this]{if(transport==Serial)parse(serial.readAll());else if(discovering && transport==None)probeSerial(serial.readAll());});
    connect(&serial,&QSerialPort::errorOccurred,this,[this](QSerialPort::SerialPortError e){if(!closing && transport==Serial && (e==QSerialPort::ResourceError||e==QSerialPort::ReadError||e==QSerialPort::WriteError))fail(serial.errorString());});
    connect(&tcp,&QTcpSocket::readyRead,this,[this]{if(transport==Tcp)parse(tcp.readAll());});
    connect(&tcp,&QTcpSocket::connected,this,[this]{if(transport==Tcp){message="TCP open; waiting for heartbeat";heartbeat();emit changed();}});
    connect(&tcp,&QTcpSocket::disconnected,this,[this]{if(!closing && transport==Tcp)fail("TCP disconnected");});
    connect(&tcp,&QTcpSocket::errorOccurred,this,[this](QAbstractSocket::SocketError){if(!closing&&transport==Tcp)fail(tcp.errorString());});
    connect(&udp,&QUdpSocket::readyRead,this,[this]{while(udp.hasPendingDatagrams()) {
        const auto d=udp.receiveDatagram();
        if(discovering && transport==None) {
            mavlink_message_t buffer{}, m{}; mavlink_status_t state{}, result{};
            for(unsigned char c:d.data()) {
                if(mavlink_frame_char_buffer(&buffer,&state,c,&m,&result)==MAVLINK_FRAMING_OK && autopilotHeartbeat(m)) {
                    peer=d.senderAddress(); peerPort=d.senderPort();
                    promote(Udp,m); break;
                }
            }
            continue;
        }
        if(transport!=Udp)continue;
        if(peerPort!=0 && (peer!=d.senderAddress()||peerPort!=d.senderPort()))continue;
        // UDP frames must come from a single datagram/peer before discovery.
        if(!peerPort)mavlink_reset_channel_status(MAVLINK_COMM_0);
        peer=d.senderAddress(); peerPort=d.senderPort(); parse(d.data());
        if(!hasHeartbeat){peer.clear();peerPort=0;}
    }});
    connect(&tick,&QTimer::timeout,this,&Vehicle::maintain); tick.start(100);
    connect(&requests,&QTimer::timeout,this,&Vehicle::requestNext); requests.setInterval(180);
}
void Vehicle::refreshParameters(){if(canRefreshParameters())parameterStore.start();}
void Vehicle::refreshPorts(){
    QStringList p;
    for(const auto &i:QSerialPortInfo::availablePorts()) p<<i.systemLocation();
    p.sort();
    if(p==portList) return;
    portList=p;
    emit portsChanged();
}
QVariantMap Vehicle::data() const
{
    // Keep SYS_STATUS independent so each field can fall back as battery 1 expires.
    QVariantMap result = values;
    const auto prefer = [&](const QString &source, const QString &target) {
        auto it = values.constFind(source);
        if (it != values.cend()) result.insert(target, it.value());
    };
    prefer("battery1_voltage", "voltage");
    prefer("battery1_current", "current");
    prefer("battery1_remaining", "battery");
    return result;
}

void Vehicle::put(const QString &k,const QVariant &v){values.insert(k,v);timestamps[k]=clock.elapsed();}
void Vehicle::resetTelemetry(){hasHeartbeat=false;missionStore.linkLost();ftpStore.setLink(false);setupStore.linkLost();recentWarning.clear();recentWarningAt=-1;pendingText.clear();parameterStore.reset();values.clear();diagnostic.reset();timestamps.clear();sys=comp=0;haveSeq=false;received=missing=0;requestIndex=0;requests.stop();v1=false;}
void Vehicle::closeLink(){ closing=true;transport=None;requests.stop();stopProbe();tcp.abort();udp.close();peer.clear();peerPort=0;resetTelemetry();mavlink_reset_channel_status(MAVLINK_COMM_0);mavlink_get_channel_status(MAVLINK_COMM_0)->flags=0;message="Disconnected";closing=false;ftpStore.setBlocked(false);emit changed(); }
void Vehicle::disconnectVehicle(){discovering=false;closeLink();}
void Vehicle::fail(const QString &s){
    closeLink();message=s;
    if(discovering){nextScan=clock.elapsed()+1000;nextUdpAttempt=nextScan;}
    emit changed();
}
QString Vehicle::linkDescription() const {
    if(transport==Serial) return QString("%1 @ %2").arg(serial.portName()).arg(serial.baudRate());
    if(transport==Udp) return QString("UDP %1").arg(udp.localPort());
    if(transport==Tcp) return QString("TCP %1:%2").arg(tcp.peerName()).arg(tcp.peerPort());
    return {};
}
void Vehicle::stopProbe(){
    serial.close(); probeBuffer={}; probeStatus={};
}
void Vehicle::setAutoDiscovery(bool enabled,int port,bool scanUsb){
    if(active() || port<1 || port>65535) return;
    if(discovering==enabled && (!enabled || (port==discoveryPort && scanUsb==discoverUsb))) return;
    discovering=enabled; discoveryPort=port; discoverUsb=scanUsb; closeLink();
    firstSeen.clear();retryAfter.clear();nextBaud.clear();
    nextScan=nextUdpAttempt=0;discoveryNote.clear();
    if(discovering) scanConnections(clock.elapsed());
    emit changed();
}
void Vehicle::scanConnections(qint64 now){
    if(now<nextScan) return;
    nextScan=now+1000;
    refreshPorts();
    if(!discovering || active()) return;
    if(udp.state()!=QAbstractSocket::BoundState && now>=nextUdpAttempt){
        if(!udp.bind(QHostAddress::AnyIPv4,quint16(discoveryPort),QAbstractSocket::DontShareAddress)) {
            discoveryNote=QString("UDP %1 unavailable: %2").arg(discoveryPort).arg(udp.errorString());
            nextUdpAttempt=now+10000;
        } else discoveryNote.clear();
    }
    auto ports=discoverUsb ? QSerialPortInfo::availablePorts() : QList<QSerialPortInfo>{};
    std::stable_sort(ports.begin(),ports.end(),[this](const QSerialPortInfo &a,const QSerialPortInfo &b){return retryAfter.value(a.systemLocation())<retryAfter.value(b.systemLocation());});
    QStringList present;
    for(const auto &p:ports){
        const QString path=p.systemLocation(); present<<path;
        if(!firstSeen.contains(path)) firstSeen.insert(path,now);
    }
    for(auto i=firstSeen.begin();i!=firstSeen.end();){
        if(!present.contains(i.key())){retryAfter.remove(i.key());nextBaud.remove(i.key());i=firstSeen.erase(i);}else ++i;
    }
    if(serial.isOpen() && !present.contains(QSerialPortInfo(serial).systemLocation())) stopProbe();
    if(serial.isOpen() && now-probeStarted>=5000) stopProbe();
    if(!serial.isOpen()) {
        for(const auto &p:ports){
            const QString path=p.systemLocation(); const int preferred=preferredBaud(p);
            if(!preferred || now-firstSeen.value(path)<2000 || now<retryAfter.value(path)) continue;
            const int rates[]={preferred, preferred==115200?57600:115200, 921600, 230400, 460800};
            const int index=nextBaud.value(path)%5;
            nextBaud[path]=index+1; retryAfter[path]=now+8000;
            stopProbe(); serial.setPortName(path);serial.setBaudRate(rates[index]);
            serial.setDataBits(QSerialPort::Data8);serial.setParity(QSerialPort::NoParity);
            serial.setStopBits(QSerialPort::OneStop);serial.setFlowControl(QSerialPort::NoFlowControl);
            if(serial.open(QIODevice::ReadWrite)){probeStarted=now;break;}
            // Busy or permission-denied ports must not prevent other candidates.
            discoveryNote=QString("%1: %2").arg(path,serial.errorString());
            retryAfter[path]=now+15000;
        }
    }
    QString detail=udp.state()==QAbstractSocket::BoundState ? QString("Listening on UDP %1").arg(discoveryPort) : QString("UDP %1 unavailable").arg(discoveryPort);
    detail+=serial.isOpen()?QString(" • Probing %1 @ %2").arg(serial.portName()).arg(serial.baudRate()):(discoverUsb?QString(" • Scanning USB (%1 ports)").arg(present.size()):QString(" • USB scanning off"));
    if(!discoveryNote.isEmpty())detail+=" • "+discoveryNote;
    if(message!=detail){message=detail;emit changed();}
}
void Vehicle::probeSerial(const QByteArray &bytes){
    mavlink_message_t m{};mavlink_status_t result{};
    for(unsigned char c:bytes){
        if(mavlink_frame_char_buffer(&probeBuffer,&probeStatus,c,&m,&result)==MAVLINK_FRAMING_OK && promote(Serial,m)) break;
    }
}
bool Vehicle::promote(Transport t,const mavlink_message_t &m){
    if(!discovering || active() || !autopilotHeartbeat(m))return false;
    if(t==Serial){
        const QString path=QSerialPortInfo(serial).systemLocation();
        nextBaud[path]=qMax(0,nextBaud.value(path)-1);retryAfter.remove(path);
        udp.close();peer.clear();peerPort=0;
    }else stopProbe();
    mavlink_reset_channel_status(MAVLINK_COMM_0);mavlink_get_channel_status(MAVLINK_COMM_0)->flags=0;
    begin(t);handle(m);emit changed();return true;
}
void Vehicle::begin(Transport t){transport=t;opened=clock.elapsed();lastGcsHeartbeat=opened-1000;message="Waiting for autopilot heartbeat";emit changed();}
void Vehicle::openSerial(const QString &port,int baud){disconnectVehicle();if(port.trimmed().isEmpty()||baud<=0){fail("Select a serial port and baud rate");return;}serial.setPortName(port);serial.setBaudRate(baud);serial.setDataBits(QSerialPort::Data8);serial.setParity(QSerialPort::NoParity);serial.setStopBits(QSerialPort::OneStop);serial.setFlowControl(QSerialPort::NoFlowControl);if(!serial.open(QIODevice::ReadWrite)){fail(serial.errorString());return;}begin(Serial);heartbeat();}
void Vehicle::openUdp(int port){disconnectVehicle();if(port<1||port>65535){fail("Invalid UDP port");return;}if(!udp.bind(QHostAddress::AnyIPv4,quint16(port))){fail(udp.errorString());return;}begin(Udp);message=QString("Listening on UDP %1; waiting for heartbeat").arg(port);emit changed();}
void Vehicle::openTcp(const QString &host,int port){disconnectVehicle();if(host.trimmed().isEmpty()||port<1||port>65535){fail("Invalid TCP endpoint");return;}begin(Tcp);tcp.connectToHost(host,quint16(port));}
void Vehicle::send(const mavlink_message_t &m){uint8_t b[MAVLINK_MAX_PACKET_LEN];const auto n=mavlink_msg_to_send_buffer(b,&m);QByteArray a(reinterpret_cast<const char*>(b),n);if(transport==Serial&&serial.isOpen())serial.write(a);else if(transport==Tcp&&tcp.state()==QAbstractSocket::ConnectedState)tcp.write(a);else if(transport==Udp&&peerPort)udp.writeDatagram(a,peer,peerPort);}
void Vehicle::heartbeat(){mavlink_message_t m{};mavlink_msg_heartbeat_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,MAV_TYPE_GCS,MAV_AUTOPILOT_INVALID,0,0,MAV_STATE_ACTIVE);send(m);lastGcsHeartbeat=clock.elapsed();}
void Vehicle::requestNext(){
    if(!hasHeartbeat){requests.stop();return;}
    // Do not interleave diagnostic interval requests with calibration, writes or file/mission transfers.
    if(setupStore.busy()||setupStore.calibrationLocked()||parameterStore.busy()||ftpStore.busy()||missionStore.busy())return;
    constexpr int coreCount=int(sizeof(rates)/sizeof(rates[0]));
    uint32_t id=0;double hz=0;
    if(requestIndex<coreCount){const auto r=rates[requestIndex++];id=r.id;hz=r.hz;}
    else {
        // Diagnostic isolation: keep the original core stream rates and passive
        // status decoding, but do not request any additional diagnostic streams.
        if(qEnvironmentVariableIsSet("ARDUPLANNER_CORE_TELEMETRY_ONLY")){
            requests.stop();
            qInfo("[MAVFTP] Core telemetry only: additional status requests suppressed");
            return;
        }
        const auto &defs=StatusTelemetry::definitions();
        while(requestIndex-coreCount<int(sizeof(defs)/sizeof(defs[0]))){
            const auto &d=defs[requestIndex++-coreCount];
            if(d.hz==0||(v1&&d.info.msgid>255))continue;
            id=d.info.msgid;hz=d.hz;break;
        }
        if(hz==0){requests.stop();return;}
    }
    if(v1&&id>255)return;
    mavlink_message_t m{};
    mavlink_msg_command_long_pack_chan(GcsId,GcsComp,MAVLINK_COMM_0,&m,sys,comp,
        hz<0?MAV_CMD_REQUEST_MESSAGE:MAV_CMD_SET_MESSAGE_INTERVAL,0,float(id),hz<0?0.f:float(1000000.0/hz),0,0,0,0,0);
    send(m);
}
void Vehicle::parse(const QByteArray &bytes){mavlink_message_t m{};mavlink_status_t s{};for(unsigned char c:bytes){if(mavlink_parse_char(MAVLINK_COMM_0,c,&m,&s)==MAVLINK_FRAMING_OK)handle(m);}}
void Vehicle::handle(const mavlink_message_t &m){
    if(m.msgid==MAVLINK_MSG_ID_HEARTBEAT){mavlink_heartbeat_t h{};mavlink_msg_heartbeat_decode(&m,&h);
        if(h.autopilot!=MAV_AUTOPILOT_ARDUPILOTMEGA || m.compid!=MAV_COMP_ID_AUTOPILOT1 || m.sysid==0 || h.type==MAV_TYPE_GCS)return;
        if(hasHeartbeat&&(sys!=m.sysid||comp!=m.compid))return;
        if(!hasHeartbeat){clearStatusMessages();sys=m.sysid;comp=m.compid;hasHeartbeat=true;v1=m.magic==MAVLINK_STX_MAVLINK1;auto *st=mavlink_get_channel_status(MAVLINK_COMM_0);if(v1)st->flags|=MAVLINK_STATUS_FLAG_OUT_MAVLINK1;else st->flags&=~MAVLINK_STATUS_FLAG_OUT_MAVLINK1;message=QString("Connected — system %1 / component %2").arg(sys).arg(comp);requestIndex=0;heartbeat();requests.start();}
        lastHeartbeat=clock.elapsed();put("mode",(h.base_mode&MAV_MODE_FLAG_CUSTOM_MODE_ENABLED)?(copter(h.type)?copterMode(h.custom_mode):QString("Mode %1").arg(h.custom_mode)):QString("Base %1").arg(h.base_mode));put("armed",bool(h.base_mode&MAV_MODE_FLAG_SAFETY_ARMED));put("system",int(sys));put("component",int(comp));put("system_status",int(h.system_status));put("vehicle_type",int(h.type));put("custom_mode",uint(h.custom_mode));put("base_mode",int(h.base_mode));ftpStore.setLink(true,bool(h.base_mode&MAV_MODE_FLAG_SAFETY_ARMED));parameterStore.checkWriteSafety();
    }
    if(!hasHeartbeat)return;
    if(m.sysid!=sys||m.compid!=comp){
        // SiK radios traditionally emit RADIO/RADIO_STATUS as system 51/component 68.
        // Only accept that link-local diagnostic exception; never alter vehicle state.
        if(m.sysid==51&&m.compid==68&&(m.msgid==MAVLINK_MSG_ID_RADIO_STATUS||m.msgid==MAVLINK_MSG_ID_RADIO))
            diagnostic.accept(m,clock.elapsed());
        return;
    }
    diagnostic.accept(m,clock.elapsed());
    missionStore.setTarget(sys,comp);missionStore.checkSafety();missionStore.accept(m);
    const bool frameOperation=setupStore.frameBusy()||setupStore.hardwareBusy();
    setupStore.accept(m);
    if(haveSeq){int delta=(int(m.seq)-int(lastSeq)+256)%256;if(delta>0&&delta<128){missing+=delta-1;received++;lastSeq=m.seq;}else if(delta>=128){/* Ignore out-of-order / old packets; do not move the baseline backwards. */}}else{haveSeq=true;lastSeq=m.seq;received++;}
    if(received+missing>1000){received/=2;missing/=2;}
    switch(m.msgid){
    case MAVLINK_MSG_ID_STATUSTEXT: receiveStatusText(m); break;
    case MAVLINK_MSG_ID_NAMED_VALUE_FLOAT:{
        mavlink_named_value_float_t x{};mavlink_msg_named_value_float_decode(&m,&x);
        int n=0;while(n<10 && x.name[n])++n;
        if(QByteArray(x.name,n)=="EKF3_SRC"){
            // Lua bridge sends 1-based source set, or 0 for unavailable.
            values.remove("ekf3_source_event");
            if(x.value==1.0f||x.value==2.0f||x.value==3.0f)
                put("ekf3_source",int(x.value));
            else {values.remove("ekf3_source");timestamps.remove("ekf3_source");}
        }
        break;
    }
    case MAVLINK_MSG_ID_FILE_TRANSFER_PROTOCOL:{
        mavlink_file_transfer_protocol_t f{};mavlink_msg_file_transfer_protocol_decode(&m,&f);
        if(f.target_system==GcsId && (f.target_component==GcsComp || f.target_component==0))
            ftpStore.accept(QByteArray(reinterpret_cast<const char*>(f.payload),251));
        break;
    }
    case MAVLINK_MSG_ID_PARAM_VALUE:{
        mavlink_param_value_t x{}; mavlink_msg_param_value_decode(&m,&x);
        int n=0; while(n<16 && x.param_id[n])++n;
        if(!frameOperation)parameterStore.accept(QString::fromLatin1(x.param_id,n),x.param_value,x.param_type,x.param_index,x.param_count);
        break;
    }
    case MAVLINK_MSG_ID_ATTITUDE:{
        mavlink_attitude_t x{};mavlink_msg_attitude_decode(&m,&x);
        if(std::isfinite(x.roll)&&std::isfinite(x.pitch)){put("roll",qRadiansToDegrees(double(x.roll)));put("pitch",qRadiansToDegrees(double(x.pitch)));}
        if(std::isfinite(x.yaw))put("yaw",qRadiansToDegrees(double(x.yaw)));
        if(std::isfinite(x.rollspeed))put("rollspeed",qRadiansToDegrees(double(x.rollspeed)));
        if(std::isfinite(x.pitchspeed))put("pitchspeed",qRadiansToDegrees(double(x.pitchspeed)));
        if(std::isfinite(x.yawspeed))put("yawspeed",qRadiansToDegrees(double(x.yawspeed)));
        break;
    }
    case MAVLINK_MSG_ID_GLOBAL_POSITION_INT:{
        mavlink_global_position_int_t x{};mavlink_msg_global_position_int_decode(&m,&x);
        const double lat=x.lat/1e7,lon=x.lon/1e7;
        if(std::abs(lat)<=90&&std::abs(lon)<=180){put("lat",lat);put("lon",lon);}
        put("alt",x.relative_alt/1000.0);put("altasl",x.alt/1000.0);
        put("vx",x.vx/100.0);put("vy",x.vy/100.0);put("vz",x.vz/100.0);
        put("speed",std::hypot(double(x.vx),double(x.vy))/100.0);put("climb",-x.vz/100.0);
        if(x.hdg!=UINT16_MAX&&x.hdg<36000)put("heading",x.hdg/100.0);break;
    }
    case MAVLINK_MSG_ID_VFR_HUD:{
        mavlink_vfr_hud_t x{};mavlink_msg_vfr_hud_decode(&m,&x);
        if(std::isfinite(x.airspeed)&&x.airspeed>=0)put("airspeed",x.airspeed);
        if(std::isfinite(x.groundspeed))put("speed",x.groundspeed);
        if(std::isfinite(x.climb))put("climb",x.climb);
        if(x.heading>=0&&x.heading<360)put("heading",x.heading);
        if(x.throttle<=100)put("throttle",int(x.throttle));break;
    }
    case MAVLINK_MSG_ID_GPS_RAW_INT:{
        mavlink_gps_raw_int_t x{};mavlink_msg_gps_raw_int_decode(&m,&x);put("fix",int(x.fix_type));
        if(x.satellites_visible!=UINT8_MAX)put("sats",int(x.satellites_visible));else {values.remove("sats");timestamps.remove("sats");}
        if(x.eph!=UINT16_MAX)put("gps_hdop",x.eph/100.0);else {values.remove("gps_hdop");timestamps.remove("gps_hdop");}
        if(x.epv!=UINT16_MAX)put("gps_vdop",x.epv/100.0);else {values.remove("gps_vdop");timestamps.remove("gps_vdop");}
        if(x.vel!=UINT16_MAX)put("gps_speed",x.vel/100.0);else {values.remove("gps_speed");timestamps.remove("gps_speed");}
        if(x.cog!=UINT16_MAX)put("gps_course",x.cog/100.0);else {values.remove("gps_course");timestamps.remove("gps_course");}break;
    }
    case MAVLINK_MSG_ID_SYS_STATUS:{
        mavlink_sys_status_t x{};mavlink_msg_sys_status_decode(&m,&x);
        put("sensors_present",QString("0x%1").arg(x.onboard_control_sensors_present,8,16,QChar('0')));
        put("sensors_enabled",QString("0x%1").arg(x.onboard_control_sensors_enabled,8,16,QChar('0')));
        put("sensors_health",QString("0x%1").arg(x.onboard_control_sensors_health,8,16,QChar('0')));
        for(const auto &sensor:sensors){
            const bool present=x.onboard_control_sensors_present&sensor.bit;
            const bool enabled=x.onboard_control_sensors_enabled&sensor.bit;
            const bool healthy=x.onboard_control_sensors_health&sensor.bit;
            put(QString::fromLatin1(sensor.key),!present?QStringLiteral("Not present"):!enabled?QStringLiteral("Disabled"):healthy?QStringLiteral("Healthy"):QStringLiteral("Fault"));
        }
        if(x.voltage_battery>0&&x.voltage_battery!=UINT16_MAX)put("voltage",x.voltage_battery/1000.0);else {values.remove("voltage");timestamps.remove("voltage");}
        if(x.current_battery>=0)put("current",x.current_battery/100.0);else {values.remove("current");timestamps.remove("current");}
        if(x.battery_remaining>=0&&x.battery_remaining<=100)put("battery",int(x.battery_remaining));else {values.remove("battery");timestamps.remove("battery");}
        put("cpu_load",x.load/10.0);put("drop_rate_comm",x.drop_rate_comm/100.0);put("errors_comm",int(x.errors_comm));
        break;
    }
    case MAVLINK_MSG_ID_BATTERY_STATUS:{
        mavlink_battery_status_t x{};mavlink_msg_battery_status_decode(&m,&x);
        // Instance zero remains the HUD battery; all instances are available in Status.
        const QString prefix=QString("battery%1_").arg(int(x.id)+1);
        // Packed MAVLink arrays cannot be bound to a range-for reference in GCC.
        uint32_t millivolts = 0;
        for (int i = 0; i < 10; ++i) {
            const uint16_t v = x.voltages[i];
            if (v > 0 && v != UINT16_MAX) millivolts += v;
        }
        for (int i = 0; i < 4; ++i) {
            const uint16_t v = x.voltages_ext[i];
            if (v > 0 && v != UINT16_MAX) millivolts += v;
        }
        const auto update = [&](const QString &suffix, bool valid, const QVariant &value) {
            const QString key = prefix + suffix;
            if (valid) put(key, value);
            else {
                values.remove(key);
                timestamps.remove(key);
            }
        };
        update("voltage", millivolts > 0, millivolts / 1000.0);
        update("remaining", x.battery_remaining >= 0 && x.battery_remaining <= 100, int(x.battery_remaining));
        update("current", x.current_battery >= 0, x.current_battery / 100.0);
        update("consumed_mah", x.current_consumed >= 0, int(x.current_consumed));
        update("temperature", x.temperature != INT16_MAX, x.temperature / 100.0);
        // Slot 1 may represent the entire pack. Extension slots use zero for absent cells.
        for (int i = 0; i < 14; ++i) {
            const uint16_t v = i < 10 ? x.voltages[i] : x.voltages_ext[i - 10];
            update(QString("voltage_slot%1").arg(i + 1), v > 0 && v != UINT16_MAX, v / 1000.0);
        }
        break;
    }
    case MAVLINK_MSG_ID_SCALED_IMU:
    case MAVLINK_MSG_ID_SCALED_IMU2:
    case MAVLINK_MSG_ID_SCALED_IMU3:{
        // Separate named fields for the individual IMUs (same wire layout).
        const int instance=m.msgid==MAVLINK_MSG_ID_SCALED_IMU?1:m.msgid==MAVLINK_MSG_ID_SCALED_IMU2?2:3;
        auto publish=[&](const auto &x){
            const QString p=instance==1?QStringLiteral("imu_"):QString("imu%1_").arg(instance);
            put(p+"ax",int(x.xacc));put(p+"ay",int(x.yacc));put(p+"az",int(x.zacc));
            put(p+"gx",int(x.xgyro));put(p+"gy",int(x.ygyro));put(p+"gz",int(x.zgyro));
            put(p+"mx",int(x.xmag));put(p+"my",int(x.ymag));put(p+"mz",int(x.zmag));
            if(x.temperature!=0)put(p+"temperature",x.temperature/100.0);
        };
        if(instance==1){mavlink_scaled_imu_t x{};mavlink_msg_scaled_imu_decode(&m,&x);publish(x);}
        else if(instance==2){mavlink_scaled_imu2_t x{};mavlink_msg_scaled_imu2_decode(&m,&x);publish(x);}
        else {mavlink_scaled_imu3_t x{};mavlink_msg_scaled_imu3_decode(&m,&x);publish(x);}break;
    }
    case MAVLINK_MSG_ID_SCALED_PRESSURE:
    case MAVLINK_MSG_ID_SCALED_PRESSURE2:
    case MAVLINK_MSG_ID_SCALED_PRESSURE3:{
        const int instance=m.msgid==MAVLINK_MSG_ID_SCALED_PRESSURE?1:m.msgid==MAVLINK_MSG_ID_SCALED_PRESSURE2?2:3;
        auto publish=[&](const auto &x){
            const QString p=QString("baro%1_").arg(instance);
            if(std::isfinite(x.press_abs))put(p+"pressure",x.press_abs);
            if(std::isfinite(x.press_diff))put(p+"diff_pressure",x.press_diff);
            put(p+"temperature",x.temperature/100.0);
        };
        if(instance==1){mavlink_scaled_pressure_t x{};mavlink_msg_scaled_pressure_decode(&m,&x);publish(x);}
        else if(instance==2){mavlink_scaled_pressure2_t x{};mavlink_msg_scaled_pressure2_decode(&m,&x);publish(x);}
        else {mavlink_scaled_pressure3_t x{};mavlink_msg_scaled_pressure3_decode(&m,&x);publish(x);}break;
    }
    case MAVLINK_MSG_ID_GPS2_RAW:{
        mavlink_gps2_raw_t x{};mavlink_msg_gps2_raw_decode(&m,&x);
        const auto clear=[this](const QString &key){values.remove(key);timestamps.remove(key);};
        put("gps2_fix",int(x.fix_type));
        if(x.satellites_visible!=UINT8_MAX)put("gps2_sats",int(x.satellites_visible));else clear("gps2_sats");
        if(x.eph!=UINT16_MAX)put("gps2_hdop",x.eph/100.0);else clear("gps2_hdop");
        if(x.epv!=UINT16_MAX)put("gps2_vdop",x.epv/100.0);else clear("gps2_vdop");
        if(x.fix_type>=2){put("gps2_lat",x.lat/1e7);put("gps2_lon",x.lon/1e7);}
        else for(const QString &key:{QStringLiteral("gps2_lat"),QStringLiteral("gps2_lon")}){values.remove(key);timestamps.remove(key);}
        if(x.fix_type>=3)put("gps2_alt",x.alt/1000.0);else {values.remove("gps2_alt");timestamps.remove("gps2_alt");}
        if(x.vel!=UINT16_MAX)put("gps2_speed",x.vel/100.0);else clear("gps2_speed");
        if(x.cog!=UINT16_MAX)put("gps2_course",x.cog/100.0);else clear("gps2_course");break;
    }
    case MAVLINK_MSG_ID_LOCAL_POSITION_NED:{
        mavlink_local_position_ned_t x{};mavlink_msg_local_position_ned_decode(&m,&x);
        if(std::isfinite(x.x))put("pos_n",x.x);if(std::isfinite(x.y))put("pos_e",x.y);if(std::isfinite(x.z))put("pos_d",x.z);
        if(std::isfinite(x.vx))put("vel_n",x.vx);if(std::isfinite(x.vy))put("vel_e",x.vy);if(std::isfinite(x.vz))put("vel_d",x.vz);break;
    }
    case MAVLINK_MSG_ID_OPTICAL_FLOW:{
        mavlink_optical_flow_t x{};mavlink_msg_optical_flow_decode(&m,&x);
        const QString p=QString("flow%1_").arg(int(x.sensor_id));
        put(p+"quality",int(x.quality));
        if(std::isfinite(x.flow_comp_m_x))put(p+"vx",x.flow_comp_m_x);
        if(std::isfinite(x.flow_comp_m_y))put(p+"vy",x.flow_comp_m_y);
        if(std::isfinite(x.ground_distance)&&x.ground_distance>=0)put(p+"distance",x.ground_distance);break;
    }
    case MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4:
    case MAVLINK_MSG_ID_ESC_TELEMETRY_5_TO_8:
    case MAVLINK_MSG_ID_ESC_TELEMETRY_9_TO_12:
    case MAVLINK_MSG_ID_ESC_TELEMETRY_13_TO_16:{
        auto publish=[&](const auto &x,int offset){
            for(int i=0;i<4;++i){
                // count == 0 is ambiguous at counter wrap; raw diagnostics remain available.
                if(!x.count[i])continue;
                const QString p=QString("esc%1_").arg(offset+i+1);
                put(p+"rpm",int(x.rpm[i]));put(p+"voltage",x.voltage[i]/100.0);
                put(p+"current",x.current[i]/100.0);put(p+"temperature",int(x.temperature[i]));
                put(p+"consumed_mah",int(x.totalcurrent[i]));
            }
        };
        if(m.msgid==MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4){mavlink_esc_telemetry_1_to_4_t x{};mavlink_msg_esc_telemetry_1_to_4_decode(&m,&x);publish(x,0);}
        else if(m.msgid==MAVLINK_MSG_ID_ESC_TELEMETRY_5_TO_8){mavlink_esc_telemetry_5_to_8_t x{};mavlink_msg_esc_telemetry_5_to_8_decode(&m,&x);publish(x,4);}
        else if(m.msgid==MAVLINK_MSG_ID_ESC_TELEMETRY_9_TO_12){mavlink_esc_telemetry_9_to_12_t x{};mavlink_msg_esc_telemetry_9_to_12_decode(&m,&x);publish(x,8);}
        else {mavlink_esc_telemetry_13_to_16_t x{};mavlink_msg_esc_telemetry_13_to_16_decode(&m,&x);publish(x,12);}break;
    }
    case MAVLINK_MSG_ID_RANGEFINDER:{
        mavlink_rangefinder_t x{};mavlink_msg_rangefinder_decode(&m,&x);
        if(std::isfinite(x.distance)&&x.distance>=0)put("range",x.distance);
        if(std::isfinite(x.voltage))put("range_voltage",x.voltage);break;
    }
    case MAVLINK_MSG_ID_DISTANCE_SENSOR:{
        mavlink_distance_sensor_t x{};mavlink_msg_distance_sensor_decode(&m,&x);
        const QString key=QString("rangefinder%1").arg(int(x.id));
        if(x.current_distance>=x.min_distance&&x.current_distance<=x.max_distance&&x.current_distance!=UINT16_MAX)put(key,x.current_distance/100.0);
        else {values.remove(key);timestamps.remove(key);}
        if(x.orientation==MAV_SENSOR_ROTATION_PITCH_270){
            if(x.current_distance>=x.min_distance&&x.current_distance<=x.max_distance&&x.current_distance!=UINT16_MAX)put("rangeDown",x.current_distance/100.0);
            else {values.remove("rangeDown");timestamps.remove("rangeDown");}
        }break;
    }
    case MAVLINK_MSG_ID_EKF_STATUS_REPORT:{
        mavlink_ekf_status_report_t x{};mavlink_msg_ekf_status_report_decode(&m,&x);put("ekf",QString("0x%1").arg(uint(x.flags),0,16));
        if(std::isfinite(x.velocity_variance))put("ekf_velocity_variance",x.velocity_variance);
        if(std::isfinite(x.pos_horiz_variance))put("ekf_pos_horiz_variance",x.pos_horiz_variance);
        if(std::isfinite(x.pos_vert_variance))put("ekf_pos_vert_variance",x.pos_vert_variance);
        if(std::isfinite(x.compass_variance))put("ekf_compass_variance",x.compass_variance);
        if(std::isfinite(x.terrain_alt_variance))put("ekf_terrain_variance",x.terrain_alt_variance);break;
    }
    case MAVLINK_MSG_ID_RAW_IMU:{
        mavlink_raw_imu_t x{};mavlink_msg_raw_imu_decode(&m,&x);
        const QString prefix=x.id==0?QStringLiteral("imu_"):QString("imu%1_").arg(int(x.id)+1);
        put(prefix+"ax",int(x.xacc));put(prefix+"ay",int(x.yacc));put(prefix+"az",int(x.zacc));
        put(prefix+"gx",int(x.xgyro));put(prefix+"gy",int(x.ygyro));put(prefix+"gz",int(x.zgyro));
        put(prefix+"mx",int(x.xmag));put(prefix+"my",int(x.ymag));put(prefix+"mz",int(x.zmag));break;
    }
    case MAVLINK_MSG_ID_RC_CHANNELS:{
        mavlink_rc_channels_t x{};mavlink_msg_rc_channels_decode(&m,&x);
        const uint16_t channels[]={x.chan1_raw,x.chan2_raw,x.chan3_raw,x.chan4_raw,x.chan5_raw,x.chan6_raw,x.chan7_raw,x.chan8_raw,x.chan9_raw,x.chan10_raw,x.chan11_raw,x.chan12_raw,x.chan13_raw,x.chan14_raw,x.chan15_raw,x.chan16_raw,x.chan17_raw,x.chan18_raw};
        setupStore.rc(channels,x.chancount);
        put("rc_count",int(x.chancount));if(x.rssi!=UINT8_MAX)put("rc_rssi",int(x.rssi));else {values.remove("rc_rssi");timestamps.remove("rc_rssi");}
        for(int i=0;i<18;++i){const auto key=QString("rc%1").arg(i+1);if(i<x.chancount&&channels[i]!=UINT16_MAX)put(key,int(channels[i]));else {values.remove(key);timestamps.remove(key);}}break;
    }
    case MAVLINK_MSG_ID_SERVO_OUTPUT_RAW:{
        mavlink_servo_output_raw_t x{};mavlink_msg_servo_output_raw_decode(&m,&x);
        const uint16_t channels[]={x.servo1_raw,x.servo2_raw,x.servo3_raw,x.servo4_raw,x.servo5_raw,x.servo6_raw,x.servo7_raw,x.servo8_raw,x.servo9_raw,x.servo10_raw,x.servo11_raw,x.servo12_raw,x.servo13_raw,x.servo14_raw,x.servo15_raw,x.servo16_raw};
        for(int i=0;i<(m.len>MAVLINK_MSG_ID_SERVO_OUTPUT_RAW_MIN_LEN?16:8);++i)put(QString("servo_p%1_%2").arg(int(x.port)).arg(i+1),int(channels[i]));break;
    }
    case MAVLINK_MSG_ID_POWER_STATUS:{
        mavlink_power_status_t x{};mavlink_msg_power_status_decode(&m,&x);put("board_voltage",x.Vcc/1000.0);put("servo_voltage",x.Vservo/1000.0);put("power_flags",QString("0x%1").arg(uint(x.flags),0,16));break;
    }
    case MAVLINK_MSG_ID_VIBRATION:{
        mavlink_vibration_t x{};mavlink_msg_vibration_decode(&m,&x);
        if(std::isfinite(x.vibration_x))put("vibe_x",x.vibration_x);
        if(std::isfinite(x.vibration_y))put("vibe_y",x.vibration_y);
        if(std::isfinite(x.vibration_z))put("vibe_z",x.vibration_z);
        put("clip0",x.clipping_0);put("clip1",x.clipping_1);put("clip2",x.clipping_2);break;
    }
    case MAVLINK_MSG_ID_AHRS2:{
        mavlink_ahrs2_t x{};mavlink_msg_ahrs2_decode(&m,&x);
        if(std::isfinite(x.roll))put("ahrs2_roll",qRadiansToDegrees(double(x.roll)));
        if(std::isfinite(x.pitch))put("ahrs2_pitch",qRadiansToDegrees(double(x.pitch)));
        if(std::isfinite(x.yaw))put("ahrs2_yaw",qRadiansToDegrees(double(x.yaw)));
        if(std::isfinite(x.altitude))put("ahrs2_alt",x.altitude);
        put("ahrs2_lat",x.lat/1e7);put("ahrs2_lng",x.lng/1e7);break;
    }
    default:break;
    }
}
void Vehicle::maintain(){const auto now=clock.elapsed();scanConnections(now);setupStore.tick();missionStore.checkSafety();if(!active())return;for(auto i=pendingText.begin();i!=pendingText.end();){if(now-i.value().updated>5000)i=pendingText.erase(i);else ++i;}if(now-lastGcsHeartbeat>=1000)heartbeat();if(hasHeartbeat&&now-lastHeartbeat>3500){if(discovering){fail("Heartbeat lost — restarting discovery");return;}resetTelemetry();peer.clear();peerPort=0;mavlink_reset_channel_status(MAVLINK_COMM_0);message="Heartbeat lost — waiting to reconnect";emit changed();}if(!hasHeartbeat&&transport==Tcp&&tcp.state()==QAbstractSocket::ConnectingState&&now-opened>10000){fail("TCP connection timed out");return;}if(hasHeartbeat){diagnostic.expire(now);for(auto i=timestamps.begin();i!=timestamps.end();){if(now-i.value()>3500){values.remove(i.key());i=timestamps.erase(i);}else ++i;}if(received+missing>0)values["link"]=qRound(100.0*received/(received+missing));}if(now-lastPublish>=100){lastPublish=now;emit changed();}}

// MAVLink 1 / single-frame MAVLink 2 and sequenced MAVLink 2 STATUSTEXT.
void Vehicle::clearStatusMessages(){
    pendingText.clear();
    statusHistory.clear();
    emit statusMessagesChanged();
}
QStringList Vehicle::hudWarnings() const {
    QStringList result;
    if(!hasHeartbeat)return result;
    for(const auto &sensor:sensors){
        if(sensor.bit==MAV_SYS_STATUS_PREARM_CHECK&&values.value("armed").toBool())continue;
        if(values.value(QString::fromLatin1(sensor.key)).toString()==QStringLiteral("Fault"))result.append(QString::fromLatin1(sensor.warning));
    }
    if(recentWarningAt>=0&&clock.elapsed()-recentWarningAt<10000&&!recentWarning.isEmpty()&&!result.contains(recentWarning))result.prepend(recentWarning);
    return result;
}
void Vehicle::appendStatusText(const QByteArray &bytes,int severity){
    if(bytes.isEmpty())return;
    // Stock ArduPilot reports RC source selection as an event, not periodic telemetry.
    const QByteArray selection=bytes.trimmed();
    const QByteArray prefix("Using EKF Source Set ");
    if(selection.size()==prefix.size()+1 && selection.startsWith(prefix)){
        const char digit=selection.at(prefix.size());
        if(digit>='1'&&digit<='3'&&!values.contains("ekf3_source"))
            values.insert("ekf3_source_event",int(digit-'0'));
    }
    if(severity>=MAV_SEVERITY_EMERGENCY&&severity<=MAV_SEVERITY_WARNING){
        recentWarning=QString::fromUtf8(bytes).simplified();recentWarningAt=clock.elapsed();
    }
    statusHistory.append(QVariantMap{{"time",QDateTime::currentDateTime().toString("HH:mm:ss.zzz")},
        {"severity",severity},{"text",QString::fromUtf8(bytes)}});
    while(statusHistory.size()>500)statusHistory.removeFirst();
    emit statusMessagesChanged();
}
void Vehicle::receiveStatusText(const mavlink_message_t &m){
    mavlink_statustext_t x{};
    mavlink_msg_statustext_decode(&m,&x);
    int n=0; while(n<50 && x.text[n])++n;
    const QByteArray part(x.text,n);
    if(x.id==0){appendStatusText(part,x.severity);return;}
    if(x.chunk_seq==0){
        if(pendingText.size()>=32 && !pendingText.contains(x.id))pendingText.erase(pendingText.begin());
        pendingText.insert(x.id,TextAssembly{{},0,int(x.severity),clock.elapsed()});
    }
    auto it=pendingText.find(x.id);
    if(it==pendingText.end())return;
    if(x.chunk_seq<it->next)return; // duplicated continuation
    if(x.chunk_seq!=it->next || it->bytes.size()+part.size()>12800){pendingText.erase(it);return;}
    it->bytes.append(part); ++it->next; it->updated=clock.elapsed();
    if(n<50){const auto bytes=it->bytes;const int severity=it->severity;pendingText.erase(it);appendStatusText(bytes,severity);}
    else if(it->next>255)pendingText.erase(it);
}

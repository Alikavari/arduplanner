#include <QCoreApplication>
#include <QTemporaryDir>
#include <QDebug>
#include "MissionStore.h"
#define CHECK(x) do { if(!(x)){qCritical()<<"Mission check failed at"<<__LINE__<<#x;return 1;} } while(false)
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);MissionStore m;bool ready=true,armed=false;
    m.readReady=[&]{return ready;};m.writeReady=[&]{return ready&&!armed;};
    QList<mavlink_message_t> sent;m.send=[&](const mavlink_message_t &msg){sent.append(msg);};m.setTarget(1,1);
    CHECK(!m.add(16,3,29,52,20));CHECK(m.add(16,0,29,52,1500));CHECK(m.add(16,3,29.1234567,52.7654321,20));CHECK(m.add(20,2,0,0,0));
    CHECK(m.dirty()&&m.rows().size()==3);CHECK(!m.remove(0));
    auto bad=m.rows()[1].toMap();bad["x"]=95;CHECK(!m.update(1,bad));
    QTemporaryDir tmp;CHECK(tmp.isValid());auto url=QUrl::fromLocalFile(tmp.filePath("mission.waypoints"));CHECK(m.save(url));
    MissionStore local;CHECK(local.load(url));CHECK(local.rows()==m.rows());
    QFile invalid(tmp.filePath("invalid.waypoints"));CHECK(invalid.open(QIODevice::WriteOnly));invalid.write("QGC WPL 110\n0 1 0 16 0 0 0 0 500 52 0 1\n");invalid.close();CHECK(!local.load(QUrl::fromLocalFile(invalid.fileName()))&&local.rows().size()==3);
    mavlink_message_t msg{};
    auto ack=[&](int result,int dest=255,int type=0){mavlink_msg_mission_ack_pack(1,1,&msg,dest,190,result,type,0);m.accept(msg);};
    auto req=[&](int seq,bool legacy=false,int dest=255){if(legacy)mavlink_msg_mission_request_pack(1,1,&msg,dest,190,seq,0);else mavlink_msg_mission_request_int_pack(1,1,&msg,dest,190,seq,0);m.accept(msg);};
    armed=true;m.upload();CHECK(sent.isEmpty());armed=false;m.upload();CHECK(m.busy()&&sent.last().msgid==MAVLINK_MSG_ID_MISSION_COUNT);
    req(0,false,254);CHECK(sent.size()==1);req(0);CHECK(sent.last().msgid==MAVLINK_MSG_ID_MISSION_ITEM_INT);req(1);
    mavlink_mission_item_int_t wp{};mavlink_msg_mission_item_int_decode(&sent.last(),&wp);CHECK(wp.x==291234567&&wp.y==527654321&&wp.seq==1&&wp.frame==3);
    req(1);CHECK(m.busy());req(2,true);CHECK(sent.last().msgid==MAVLINK_MSG_ID_MISSION_ITEM);ack(MAV_MISSION_ACCEPTED,255,1);CHECK(m.busy());ack(MAV_MISSION_ACCEPTED);CHECK(!m.busy()&&!m.dirty());
    m.upload();ack(MAV_MISSION_ACCEPTED);CHECK(!m.busy()&&m.dirty()&&m.status().contains("Premature"));
    m.upload();req(2);CHECK(!m.busy()&&m.status().contains("sequence"));
    m.upload();armed=true;m.checkSafety();CHECK(!m.busy()&&m.dirty());armed=false;
    m.download();CHECK(m.busy()&&sent.last().msgid==MAVLINK_MSG_ID_MISSION_REQUEST_LIST);
    mavlink_msg_mission_count_pack(2,1,&msg,255,190,2,0,0);m.accept(msg);CHECK(sent.last().msgid==MAVLINK_MSG_ID_MISSION_REQUEST_LIST);
    mavlink_msg_mission_count_pack(1,1,&msg,255,190,2,0,0);m.accept(msg);CHECK(sent.last().msgid==MAVLINK_MSG_ID_MISSION_REQUEST_INT);
    auto item=[&](int seq,int frame,int command,int x,int y,float z){mavlink_msg_mission_item_int_pack(1,1,&msg,255,190,seq,frame,command,0,1,0,0,0,0,x,y,z,0);m.accept(msg);};
    item(1,3,16,290000000,520000000,15);CHECK(m.rows().size()==3&&m.busy());
    item(0,0,16,290000000,520000000,1500);CHECK(m.rows().size()==3&&m.busy());
    item(0,0,16,290000000,520000000,1500);CHECK(m.busy());
    item(1,3,16,291000000,521000000,15);CHECK(!m.busy()&&!m.dirty()&&m.rows().size()==2&&sent.last().msgid==MAVLINK_MSG_ID_MISSION_ACK);
    m.download();m.cancel();CHECK(!m.busy()&&m.rows().size()==2);
    m.clearVehicle();CHECK(m.busy()&&sent.last().msgid==MAVLINK_MSG_ID_MISSION_CLEAR_ALL);ack(MAV_MISSION_ACCEPTED);CHECK(!m.busy()&&m.rows().size()==2&&m.dirty());
    CHECK(m.add(177,2,0,0,0));auto jump=m.rows().last().toMap();jump["p1"]=1;CHECK(m.update(2,jump));CHECK(!m.remove(1)&&!m.move(2,1));CHECK(m.remove(2));
    ready=false;CHECK(!m.canRead()&&!m.canWrite());m.linkLost();CHECK(m.rows().size()==2);
    qInfo()<<"Mission protocol and waypoint file checks passed";return 0;
}

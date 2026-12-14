#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QTimer>
#include <QFile>
#include <QSaveFile>
#include <QUrl>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <cmath>
#include <functional>
#include <limits>
#include <ardupilotmega/mavlink.h>

// Main mission only. ArduPilot reserves sequence zero for planned home.
// The local draft is never replaced by an incomplete download.
class MissionStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY rowsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    Q_PROPERTY(bool canRead READ canRead NOTIFY availabilityChanged)
    Q_PROPERTY(bool canWrite READ canWrite NOTIFY availabilityChanged)
public:
    explicit MissionStore(QObject *parent=nullptr):QObject(parent) {
        timer.setSingleShot(true); timer.setInterval(1500);
        connect(this,&MissionStore::changed,this,&MissionStore::availabilityChanged);
        connect(&timer,&QTimer::timeout,this,[this]{
            if(!busy())return;
            if(!safe()){finish(false,"Link lost or operation no longer safe");return;}
            if(++retries>4){finish(false,"Mission transfer timed out");return;}
            if(state==Download && retries==2){
                mavlink_message_t legacy{};mavlink_msg_mission_request_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&legacy,targetSys,targetComp,incoming.size(),0);last=legacy;
            }
            if(send)send(last); timer.start();
        });
    }
    std::function<bool()> readReady, writeReady;
    std::function<void(const mavlink_message_t&)> send;
    QVariantList rows() const {return draft;}
    bool busy() const {return state!=Idle;}
    bool dirty() const {return modified;}
    QString status() const {return text;}
    int current() const {return activeSeq;}
    double progress() const {return count>0 ? qMin(1.,double(state==Upload?served.size():incoming.size())/count):0.;}
    bool canRead() const {return targetSys!=0 && !busy() && readReady && readReady();}
    bool canWrite() const {return targetSys!=0 && !busy() && writeReady && writeReady();}
    void setTarget(uint8_t s,uint8_t c){targetSys=s;targetComp=c;}
    void linkLost(){if(busy())finish(false,"Link lost");activeSeq=-1;targetSys=targetComp=0;if(!draft.isEmpty())modified=true;emit changed();}
    void checkSafety(){if(busy()&&!safe())finish(false,"Link lost or vehicle no longer safe");}
    static bool globalFrame(int f){return f==0||f==3||f==5||f==6||f==10||f==11;}
    static bool located(int c){switch(c){case 16:case 17:case 18:case 19:case 21:case 22:case 30:case 31:case 36:case 82:case 84:case 85:case 92:case 94:case 179:case 188:case 189:case 191:case 195:case 201: return true;default:return false;}}
    static QVariantMap item(int command,int frame,double x,double y,double z){return {{"command",command},{"frame",frame},{"x",x},{"y",y},{"z",z},{"p1",0.},{"p2",0.},{"p3",0.},{"p4",0.},{"auto",true}};}
    static bool valid(const QVariantMap &r){
        bool ok=false; const int cmd=r.value("command").toInt(&ok); if(!ok||cmd<1||cmd>65535)return false;
        const int f=r.value("frame").toInt(&ok);if(!ok||(!globalFrame(f)&&f!=2))return false;
        for(const auto *k:{"x","y","z","p1","p2","p3","p4"}){double v=r.value(k).toDouble(&ok);if(!ok||(!std::isfinite(v)&&!(std::isnan(v)&&QString(k).startsWith('p')))||std::abs(v)>std::numeric_limits<float>::max())return false;}
        const double x=r.value("x").toDouble(),y=r.value("y").toDouble();
        if(located(cmd))return globalFrame(f)&&std::abs(x)<=90&&std::abs(y)<=180;
        return x>=-2147483648.&&x<=2147483647.&&y>=-2147483648.&&y<=2147483647.&&std::trunc(x)==x&&std::trunc(y)==y;
    }
    Q_INVOKABLE bool add(int command,int frame,double x,double y,double z){
        if(busy()||draft.size()>=MaxItems)return false;
        auto r=item(command,frame,x,y,z);if(!valid(r))return error("Invalid mission item");
        if(draft.isEmpty()&&(command!=16||(frame!=0&&frame!=5)))return error("Set planned home first (absolute altitude)");
        draft.append(r);edited();return true;
    }
    Q_INVOKABLE bool update(int i,const QVariantMap &r){if(busy()||i<0||i>=draft.size()||!valid(r))return error("Invalid mission item");if(i==0&&(r.value("command").toInt()!=16||(r.value("frame").toInt()!=0&&r.value("frame").toInt()!=5)))return error("Home must be a global waypoint");draft[i]=r;edited();return true;}
    Q_INVOKABLE bool remove(int i){if(busy()||i<=0||i>=draft.size())return false;if(hasJump()&&draft[i].toMap().value("command").toInt()!=177)return error("Remove DO_JUMP commands before deleting other items");draft.removeAt(i);edited();return true;}
    Q_INVOKABLE bool move(int i,int to){if(busy()||i<=0||to<=0||i>=draft.size()||to>=draft.size())return false;if(hasJump())return error("Remove DO_JUMP commands before reordering items");draft.move(i,to);edited();return true;}
    Q_INVOKABLE void clearDraft(){if(!busy()){draft.clear();edited();}}
    Q_INVOKABLE void cancel(){if(busy()){if(safe())ack(MAV_MISSION_OPERATION_CANCELLED);finish(false,"Transfer cancelled");}}
    Q_INVOKABLE void download(){if(!canRead())return;state=Count;count=0;incoming.clear();text="Requesting mission";mavlink_message_t m{};mavlink_msg_mission_request_list_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&m,targetSys,targetComp,0);transmit(m);emit changed();}
    Q_INVOKABLE void upload(){
        if(!canWrite())return;
        if(draft.size()<2)return void(error("A mission needs planned home and at least one command"));
        if(!validatePlan(draft))return void(error("Invalid mission or jump target"));
        state=Upload;count=draft.size();served.clear();text="Uploading mission";mavlink_message_t m{};mavlink_msg_mission_count_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&m,targetSys,targetComp,count,0,0);transmit(m);emit changed();
    }
    Q_INVOKABLE void clearVehicle(){if(!canWrite())return;state=Clear;count=0;text="Clearing vehicle mission";mavlink_message_t m{};mavlink_msg_mission_clear_all_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&m,targetSys,targetComp,0);transmit(m);emit changed();}
    Q_INVOKABLE bool load(const QUrl &url){
        if(busy()||!url.isLocalFile())return false;
        QFile f(url.toLocalFile());if(!f.open(QIODevice::ReadOnly)||f.size()>4*1024*1024)return error("Cannot read mission file");
        if(f.readLine().trimmed()!="QGC WPL 110")return error("Expected QGC WPL 110 file");
        QVariantList list;
        while(!f.atEnd()){
            QString line=QString::fromUtf8(f.readLine()).trimmed();if(line.isEmpty()||line.startsWith('#'))continue;
            const auto a=line.split(QRegularExpression("\\s+"));if(a.size()!=12||list.size()>=MaxItems)return error("Invalid waypoint file row");
            bool ok;int seq=a[0].toInt(&ok);if(!ok||seq!=list.size())return error("Invalid waypoint sequence");
            double v[12]{};for(int j=1;j<12;++j){if(j>=4&&j<=7&&a[j].compare("nan",Qt::CaseInsensitive)==0)v[j]=std::numeric_limits<double>::quiet_NaN();else {v[j]=a[j].toDouble(&ok);if(!ok||!std::isfinite(v[j]))return error("Invalid waypoint number");}}
            if(v[2]!=std::trunc(v[2])||v[3]!=std::trunc(v[3])||v[2]<0||v[2]>255||v[3]<1||v[3]>65535||(v[11]!=0&&v[11]!=1))return error("Invalid waypoint fields");
            auto r=item(int(v[3]),int(v[2]),v[8],v[9],v[10]);for(int j=0;j<4;++j)r[QString("p%1").arg(j+1)]=v[j+4];r["auto"]=bool(v[11]);if(!valid(r))return error("Unsupported or invalid waypoint");list.append(r);
        }
        if(!validatePlan(list))return error("Invalid home or jump target");draft=list;modified=true;text="Loaded local mission — not uploaded";emit rowsChanged();emit changed();return true;
    }
    Q_INVOKABLE bool save(const QUrl &url){
        if(busy()||!url.isLocalFile()||!validatePlan(draft))return false;
        QSaveFile f(url.toLocalFile());if(!f.open(QIODevice::WriteOnly))return error("Cannot open mission file");
        QByteArray data="QGC WPL 110\n";
        for(int i=0;i<draft.size();++i){auto r=draft[i].toMap();QStringList fields{QString::number(i),i==0?"1":"0",QString::number(r.value("frame").toInt()),QString::number(r.value("command").toInt())};for(const auto *k:{"p1","p2","p3","p4","x","y","z"})fields<<QString::number(r.value(k).toDouble(),'g',16);fields<<(r.value("auto").toBool()?"1":"0");data+=fields.join('\t').toUtf8()+'\n';}
        if(f.write(data)!=data.size()||!f.commit())return error("Cannot save mission file");text="Saved local mission";emit changed();return true;
    }
    void accept(const mavlink_message_t &m){
        if(m.sysid!=targetSys||m.compid!=targetComp)return;
        if(m.msgid==MAVLINK_MSG_ID_MISSION_CURRENT){mavlink_mission_current_t x{};mavlink_msg_mission_current_decode(&m,&x);if(activeSeq!=x.seq){activeSeq=x.seq;emit changed();}return;}
        if(!busy()||!safe())return;
        if(m.msgid==MAVLINK_MSG_ID_MISSION_COUNT&&state==Count){mavlink_mission_count_t x{};mavlink_msg_mission_count_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;if(x.count>MaxItems){ack(MAV_MISSION_NO_SPACE);finish(false,"Mission exceeds editor limit");return;}count=x.count;state=Download;if(!count){completeDownload();return;}request(0);emit changed();return;}
        if(state==Download&&(m.msgid==MAVLINK_MSG_ID_MISSION_ITEM_INT||m.msgid==MAVLINK_MSG_ID_MISSION_ITEM)){
            QVariantMap r;int seq;
            if(m.msgid==MAVLINK_MSG_ID_MISSION_ITEM_INT){mavlink_mission_item_int_t x{};mavlink_msg_mission_item_int_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;seq=x.seq;double scale=located(x.command)?1e7:1.;r=item(x.command,x.frame,x.x/scale,x.y/scale,x.z);params(r,x);}
            else {mavlink_mission_item_t x{};mavlink_msg_mission_item_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;seq=x.seq;r=item(x.command,x.frame,x.x,x.y,x.z);params(r,x);}
            if(seq!=incoming.size())return;
            if(!valid(r)){ack(MAV_MISSION_INVALID);finish(false,"Unsupported frame or invalid item; local draft kept");return;}
            incoming.append(r);if(incoming.size()==count)completeDownload();else {request(incoming.size());emit changed();}return;
        }
        if(state==Upload&&(m.msgid==MAVLINK_MSG_ID_MISSION_REQUEST_INT||m.msgid==MAVLINK_MSG_ID_MISSION_REQUEST)){
            // Modern MAVLink specifies that legacy REQUEST may also be answered with ITEM_INT.
            // Respond in the requested format for older ArduPilot versions.
            int seq;bool legacy=m.msgid==MAVLINK_MSG_ID_MISSION_REQUEST;
            if(legacy){mavlink_mission_request_t x{};mavlink_msg_mission_request_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;seq=x.seq;}
            else {mavlink_mission_request_int_t x{};mavlink_msg_mission_request_int_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;seq=x.seq;}
            if(seq<0||seq>=draft.size()||seq>served.size()){ack(MAV_MISSION_INVALID_SEQUENCE);finish(false,"Invalid mission request sequence");return;}
            auto r=draft[seq].toMap();auto n=[&](const char *k){return r.value(k).toDouble();};int frame=r.value("frame").toInt(),cmd=r.value("command").toInt();double scale=located(cmd)?1e7:1.;mavlink_message_t out{};
            if(legacy && !located(cmd) && (double(float(n("x")))!=n("x") || double(float(n("y")))!=n("y"))){ack(MAV_MISSION_UNSUPPORTED);finish(false,"Legacy request cannot represent integer parameters exactly");return;}
            if(legacy){if(frame==5||frame==6||frame==11)frame=frame==5?0:frame==6?3:10;mavlink_msg_mission_item_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&out,targetSys,targetComp,seq,frame,cmd,0,r.value("auto").toBool(),n("p1"),n("p2"),n("p3"),n("p4"),n("x"),n("y"),n("z"),0);}
            else mavlink_msg_mission_item_int_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&out,targetSys,targetComp,seq,frame,cmd,0,r.value("auto").toBool(),n("p1"),n("p2"),n("p3"),n("p4"),std::llround(n("x")*scale),std::llround(n("y")*scale),n("z"),0);
            bool fresh=!served.contains(seq);served.insert(seq);if(fresh)transmit(out);else {if(send)send(out); /* duplicates must not prolong a stalled transfer */}emit changed();return;
        }
        if(m.msgid==MAVLINK_MSG_ID_MISSION_ACK){mavlink_mission_ack_t x{};mavlink_msg_mission_ack_decode(&m,&x);if(!addressed(x.target_system,x.target_component,x.mission_type))return;
            if(x.type!=MAV_MISSION_ACCEPTED){finish(false,QString("Vehicle rejected mission (MAV_MISSION_RESULT %1)").arg(x.type));return;}
            if(state==Upload){if(served.size()!=count){finish(false,"Premature mission acknowledgement");return;}modified=false;finish(true,"Vehicle accepted mission — read back before flight");}
            else if(state==Clear){modified=true;finish(true,"Vehicle mission cleared; local draft retained");}
        }
    }
 signals: void changed(); void availabilityChanged(); void rowsChanged();
 private:
    static constexpr uint8_t Gcs=255,Comp=190;static constexpr int MaxItems=2000;
    enum State{Idle,Count,Download,Upload,Clear};State state=Idle;
    QTimer timer;QVariantList draft,incoming;QSet<int> served;int count=0,retries=0,activeSeq=-1;uint8_t targetSys=0,targetComp=0;bool modified=false;QString text="Local mission editor";mavlink_message_t last{};
    bool hasJump() const {for(const auto &v:draft)if(v.toMap().value("command").toInt()==177)return true;return false;}
    bool safe() const {return (state==Upload||state==Clear)?(writeReady&&writeReady()):(readReady&&readReady());}
    bool addressed(int s,int c,int type) const{return s==Gcs&&(c==Comp||c==0)&&type==0;}
    bool error(const QString &s){text=s;emit changed();return false;}
    void edited(){modified=true;text="Local changes — not uploaded";emit rowsChanged();emit changed();}
    void finish(bool ok,const QString &s){timer.stop();if(!ok&&(state==Upload||state==Clear))modified=true;state=Idle;count=0;incoming.clear();served.clear();text=ok?s:s+". Check vehicle mission before flight.";emit changed();}
    void transmit(const mavlink_message_t &m){last=m;retries=0;if(send)send(m);timer.start();}
    void request(int seq){mavlink_message_t m{};mavlink_msg_mission_request_int_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&m,targetSys,targetComp,seq,0);transmit(m);}
    void ack(uint8_t result){mavlink_message_t m{};mavlink_msg_mission_ack_pack_chan(Gcs,Comp,MAVLINK_COMM_0,&m,targetSys,targetComp,result,0,0);if(send)send(m);}
    void completeDownload(){if(!validatePlan(incoming)){ack(MAV_MISSION_INVALID);finish(false,"Invalid downloaded mission; draft kept");return;}ack(MAV_MISSION_ACCEPTED);draft=incoming;modified=false;emit rowsChanged();finish(true,"Mission downloaded");}
    static bool validatePlan(const QVariantList &list){if(list.isEmpty())return true;auto home=list.first().toMap();if(home.value("command").toInt()!=16||(home.value("frame").toInt()!=0&&home.value("frame").toInt()!=5))return false;for(const auto &v:list){auto r=v.toMap();if(!valid(r))return false;if(r.value("command").toInt()==177){double p=r.value("p1").toDouble();if(!std::isfinite(p)||p!=std::trunc(p)||p<1||p>=list.size())return false;}}return true;}
    template<typename T> static void params(QVariantMap &r,const T &x){r["p1"]=double(x.param1);r["p2"]=double(x.param2);r["p3"]=double(x.param3);r["p4"]=double(x.param4);r["auto"]=bool(x.autocontinue);}
};

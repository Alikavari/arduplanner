#include <QCoreApplication>
#include <cstdlib>
#include <QThread>
#include <cstring>
#include "SetupController.h"
#define CHECK(x) do { if(!(x)) return EXIT_FAILURE; } while(false)
int main(int argc,char **argv){
    QCoreApplication app(argc,argv); SetupController setup; bool ready=true; int sends=0; uint16_t last=0;
    setup.ready=[&]{return ready;};setup.transmit=[&](uint16_t c,float,float,float,float,float,float,float){++sends;last=c;};
    setup.startAccel(false);CHECK(!setup.busy()&&sends==0);
    ready=false;setup.startAccel(true);CHECK(!setup.busy()&&sends==0);
    ready=true;setup.startAccel(true);CHECK(setup.busy()&&last==MAV_CMD_PREFLIGHT_CALIBRATION);
    mavlink_message_t msg{};mavlink_command_long_t p{};p.command=MAV_CMD_ACCELCAL_VEHICLE_POS;p.param1=1;p.target_system=255;p.target_component=190;
    mavlink_msg_command_long_encode(1,1,&msg,&p);setup.accept(msg);CHECK(setup.position()==1);setup.confirmPosition();CHECK(last==MAV_CMD_ACCELCAL_VEHICLE_POS&&setup.position()==0);int n=sends;setup.confirmPosition();CHECK(sends==n);
    p.param1=2;mavlink_msg_command_long_encode(1,1,&msg,&p);setup.accept(msg);CHECK(setup.position()==2);setup.confirmPosition();
    ready=false;setup.tick();CHECK(!setup.busy());ready=true;n=sends;setup.startCompass(true);CHECK(sends==n&&!setup.busy());
    SetupController accel;accel.ready=[&]{return ready;};accel.transmit=setup.transmit;accel.startAccel(true);
    for(int pose=1;pose<=6;pose++){p.param1=float(pose);mavlink_msg_command_long_encode(1,1,&msg,&p);accel.accept(msg);CHECK(accel.position()==pose);accel.confirmPosition();}
    p.param1=16777215.f;mavlink_msg_command_long_encode(1,1,&msg,&p);accel.accept(msg);CHECK(!accel.busy()&&accel.status().contains("successful"));
    SetupController mag;mag.ready=[&]{return ready;};mag.transmit=setup.transmit;mag.startCompass(true);CHECK(last==MAV_CMD_DO_START_MAG_CAL&&!mag.canAccept());
    mavlink_command_ack_t ack{};ack.command=MAV_CMD_DO_START_MAG_CAL;ack.result=MAV_RESULT_ACCEPTED;mavlink_msg_command_ack_encode(1,1,&msg,&ack);mag.accept(msg);
    mavlink_mag_cal_report_t r{};r.cal_mask=3;r.compass_id=0;r.cal_status=MAG_CAL_SUCCESS;
    mavlink_msg_mag_cal_report_encode(1,1,&msg,&r);mag.accept(msg);CHECK(!mag.canAccept());
    mavlink_mag_cal_progress_t progress{};progress.cal_mask=3;progress.completion_pct=100;
    for(int i=0;i<2;++i){progress.compass_id=i;mavlink_msg_mag_cal_progress_encode(1,1,&msg,&progress);mag.accept(msg);r.compass_id=i;mavlink_msg_mag_cal_report_encode(1,1,&msg,&r);mag.accept(msg);CHECK(mag.canAccept()==(i==1));}
    mag.acceptCompass();CHECK(last==MAV_CMD_DO_ACCEPT_MAG_CAL&&mag.busy());
    ack.command=MAV_CMD_DO_ACCEPT_MAG_CAL;mavlink_msg_command_ack_encode(1,1,&msg,&ack);mag.accept(msg);CHECK(mag.busy());
    r.autosaved=1;for(int i=0;i<2;++i){r.compass_id=i;mavlink_msg_mag_cal_report_encode(1,1,&msg,&r);mag.accept(msg);CHECK(mag.busy()==(i==0));}
    SetupController radio;radio.ready=[&]{return ready;};radio.snapshotComplete=[] {return true;};
    radio.parameterSnapshot=[] {return QVariantList{QVariantMap{{"name","RCMAP_ROLL"},{"value",2}},QVariantMap{{"name","RCMAP_PITCH"},{"value",1}},QVariantMap{{"name","RCMAP_THROTTLE"},{"value",4}},QVariantMap{{"name","RCMAP_YAW"},{"value",3}}};};
    uint16_t low[]={1000,1000,1000,1000},high[]={2000,2000,2000,2000},center[]={1500,1500,1500,1500};
    radio.rc(low,4);radio.startRadio();CHECK(radio.busy());radio.rc(low,4);radio.finishRange();CHECK(!radio.radioTrimPhase());radio.rc(high,4);radio.finishRange();CHECK(radio.radioTrimPhase()&&!radio.radioTrimReady());radio.finishRadio();CHECK(radio.busy());radio.rc(center,4);CHECK(!radio.radioTrimReady()&&radio.radioTrimHint().contains("throttle"));radio.finishRadio();CHECK(radio.busy());center[3]=1000;radio.rc(center,4);CHECK(radio.radioTrimReady());radio.finishRadio();CHECK(!radio.busy());
    // Normal startup: no special activation mode required. Never send without confirmation or readiness.
    SetupController extra;bool gps=false;float arg1=0;
    extra.ready=[&]{return ready;};extra.gpsReady=[&]{return gps;};
    extra.transmit=[&](uint16_t c,float a,float,float,float,float,float,float){++sends;last=c;arg1=a;};
    n=sends;extra.rebootController(false);CHECK(sends==n&&!extra.busy());
    ready=false;extra.rebootController(true);CHECK(sends==n&&!extra.busy());ready=true;
    extra.startLargeCompass(90,true);CHECK(sends==n&&!extra.busy());gps=true;
    extra.startLargeCompass(360,true);CHECK(sends==n&&!extra.busy());
    extra.startLargeCompass(90,false);CHECK(sends==n&&!extra.busy());
    extra.startLargeCompass(90,true);CHECK(extra.busy()&&last==MAV_CMD_FIXED_MAG_CAL_YAW&&arg1==90);
    ack.command=MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN;ack.result=MAV_RESULT_ACCEPTED;mavlink_msg_command_ack_encode(1,1,&msg,&ack);extra.accept(msg);CHECK(extra.busy());
    ack.command=MAV_CMD_FIXED_MAG_CAL_YAW;mavlink_msg_command_ack_encode(1,1,&msg,&ack);extra.accept(msg);CHECK(!extra.busy());
    extra.rebootController(true);CHECK(extra.busy()&&last==MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN&&arg1==1);
    ack.command=MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN;mavlink_msg_command_ack_encode(1,1,&msg,&ack);extra.accept(msg);CHECK(extra.busy());
    extra.linkLost();CHECK(!extra.busy()&&extra.status().contains("acknowledged"));
    extra.rebootController(true);CHECK(extra.busy());extra.linkLost();CHECK(!extra.busy()&&extra.status().contains("not confirmed"));
    // Frame writer: preflight both parameters, echo, separate readback and final pair.
    SetupController frame; bool frameReady=true; int reads=0,writes=0,refreshes=0;
    QString lastName; int lastValue=-1;
    frame.ready=[&]{return frameReady;};frame.frameEligible=[] {return true;};frame.snapshotComplete=[] {return true;};
    frame.parameterSnapshot=[] {return QVariantList{QVariantMap{{"name","FRAME_CLASS"},{"value",1}},QVariantMap{{"name","FRAME_TYPE"},{"value",0}}};};
    frame.frameRead=[&](const QString &name){++reads;lastName=name;};
    frame.frameWrite=[&](const QString &name,int value,uint8_t){++writes;lastName=name;lastValue=value;};
    frame.frameRefresh=[&]{++refreshes;};
    auto frameReply=[&](const char *name,int val,uint8_t type=MAV_PARAM_TYPE_INT8){
        mavlink_param_value_t v{};std::memcpy(v.param_id,name,std::strlen(name));v.param_value=float(val);v.param_type=type;
        mavlink_message_t m{};mavlink_msg_param_value_encode(1,1,&m,&v);frame.accept(m);
    };
    frame.saveFrame(1,0,2,3,true);CHECK(!frame.busy()&&writes==0&&reads==0); // Hexa/H invalid
    frame.saveFrame(1,0,7,1,true);CHECK(!frame.busy()&&reads==0); // Tri preserves type
    frame.saveFrame(1,0,2,1,false);CHECK(!frame.busy()&&reads==0);
    frame.saveFrame(1,0,2,1,true);CHECK(frame.busy()&&lastName=="FRAME_CLASS"&&writes==0);
    frameReply("FRAME_CLASS",2);CHECK(!frame.busy()&&writes==0&&refreshes==1); // stale baseline
    frame.saveFrame(1,0,2,1,true);
    frameReply("FRAME_CLASS",1);CHECK(lastName=="FRAME_TYPE"&&writes==0);
    frameReply("FRAME_TYPE",0);CHECK(lastName=="FRAME_CLASS"&&writes==1&&lastValue==2);
    frameReply("FRAME_CLASS",2);CHECK(frame.busy()&&writes==1);
    frameReply("FRAME_CLASS",2);CHECK(writes==1); // duplicate echo during pause
    QThread::msleep(270);frame.tick();CHECK(lastName=="FRAME_CLASS");
    frameReply("FRAME_CLASS",2);CHECK(lastName=="FRAME_TYPE"&&writes==2&&lastValue==1);
    frameReply("FRAME_TYPE",1);QThread::msleep(270);frame.tick();frameReply("FRAME_TYPE",1);
    CHECK(frame.busy()&&lastName=="FRAME_CLASS");
    frameReply("FRAME_CLASS",2);CHECK(frame.busy()&&lastName=="FRAME_TYPE");
    frameReply("FRAME_TYPE",1);CHECK(!frame.busy()&&refreshes==2&&frame.status().contains("verified"));
    frame.saveFrame(1,0,2,1,true);frameReply("FRAME_CLASS",1);frameReply("FRAME_TYPE",0);
    frameReady=false;frame.tick();CHECK(!frame.busy()&&frame.status().contains("partial")&&writes==3);
    frameReady=true;frame.saveFrame(1,0,2,1,true);CHECK(!frame.busy()&&writes==3);
    // Hardware writes: one whitelisted field, guard reads, echo and independent readback.
    SetupController hw; bool hwReady=true, motorLink=true; int hwWrites=0, hwReads=0, hwRefresh=0, motorSends=0, stopSends=0;
    QString hwName; float hwValue=0; uint8_t hwType=0; std::array<float,7> motorArgs{};
    hw.ready=[&]{return hwReady;}; hw.motorLink=[&]{return motorLink;}; hw.frameEligible=[] {return true;}; hw.snapshotComplete=[] {return true;};
    hw.parameterSnapshot=[] {return QVariantList{
        QVariantMap{{"name","BATT_MONITOR"},{"value",4}}, QVariantMap{{"name","BATT_VOLT_MULT"},{"value",10.0}},
        QVariantMap{{"name","BATT2_MONITOR"},{"value",3}}, QVariantMap{{"name","BATT2_AMP_PERVLT"},{"value",20.0}},
        QVariantMap{{"name","SERVO1_MIN"},{"value",1000}}, QVariantMap{{"name","SERVO1_TRIM"},{"value",1500}}, QVariantMap{{"name","SERVO1_MAX"},{"value",2000}},
        QVariantMap{{"name","SERVO1_FUNCTION"},{"value",33}}, QVariantMap{{"name","FRAME_CLASS"},{"value",1}}, QVariantMap{{"name","FRAME_TYPE"},{"value",1}}};};
    hw.hardwareRead=[&](const QString &name){++hwReads;hwName=name;};
    hw.hardwareWrite=[&](const QString &name,float value,uint8_t type){++hwWrites;hwName=name;hwValue=value;hwType=type;};
    hw.frameRefresh=[&]{++hwRefresh;};
    hw.transmit=[&](uint16_t c,float a,float b,float d,float e,float f,float g,float h){if(c==MAV_CMD_DO_MOTOR_TEST){++motorSends;motorArgs={{a,b,d,e,f,g,h}};}};
    hw.motorStopTransmit=[&](uint16_t,float,float,float,float,float,float,float){++stopSends;};
    auto reply=[&](const char *name,float val,uint8_t type=MAV_PARAM_TYPE_REAL32){mavlink_param_value_t v{};std::memcpy(v.param_id,name,std::strlen(name));v.param_value=val;v.param_type=type;mavlink_message_t m{};mavlink_msg_param_value_encode(1,1,&m,&v);hw.accept(m);};
    hw.saveHardware("ARMING_CHECK",1,0,true);CHECK(!hw.busy()&&hwWrites==0);
    hw.saveHardware("BATT2_AMP_PERVLT",20,25,true);CHECK(!hw.busy()&&hwReads==0);
    hw.saveHardware("SERVO1_MIN",1000,1600,true);CHECK(!hw.busy()&&hwReads==0);
    hw.saveHardware("BATT_VOLT_MULT",10,11.25,false);CHECK(!hw.busy()&&hwReads==0);
    hw.saveHardware("BATT_VOLT_MULT",10,11.25,true);CHECK(hw.busy()&&hwName=="BATT_MONITOR");
    reply("BATT_MONITOR",3);CHECK(!hw.busy()&&hwWrites==0);
    hw.saveHardware("BATT_VOLT_MULT",10,11.25,true);reply("BATT_MONITOR",4);reply("BATT_VOLT_MULT",10);
    CHECK(hwWrites==1&&hwName=="BATT_VOLT_MULT"&&hwValue==11.25f&&hwType==MAV_PARAM_TYPE_REAL32);
    reply("BATT_VOLT_MULT",11.25f);reply("BATT_VOLT_MULT",11.25f);CHECK(hw.busy());
    QThread::msleep(270);hw.tick();CHECK(hw.busy()&&hwName=="BATT_VOLT_MULT");reply("BATT_VOLT_MULT",11.25f);
    CHECK(!hw.busy()&&hw.status().contains("verified")&&hwRefresh==2);
    hw.saveHardware("SERVO1_FUNCTION",33,34,true);reply("SERVO1_FUNCTION",33,MAV_PARAM_TYPE_INT16);CHECK(hwWrites==2&&hwValue==34);
    reply("SERVO1_FUNCTION",34,MAV_PARAM_TYPE_INT16);QThread::msleep(270);hw.tick();reply("SERVO1_FUNCTION",34,MAV_PARAM_TYPE_INT16);CHECK(!hw.busy());
    CHECK(hw.motorCount()==4&&SetupController::countMotors(5,10)==6&&SetupController::countMotors(7,1)==0);
    hw.startMotor(5,5,1,1,1,true);hw.startMotor(1,21,1,1,1,true);hw.startMotor(1,5,4,1,1,true);hw.startMotor(1,5,1,1,1,false);CHECK(!hw.busy()&&motorSends==0);
    hw.startMotor(1,5,3,1,1,true);CHECK(hw.busy()&&motorSends==0);reply("FRAME_CLASS",1);reply("FRAME_TYPE",0);CHECK(!hw.busy()&&motorSends==0);
    hw.startMotor(2,5,3,1,1,true);reply("FRAME_CLASS",1);reply("FRAME_TYPE",1);CHECK(hw.motorRunning()&&motorSends==1&&motorArgs[0]==2&&motorArgs[1]==0&&motorArgs[2]==5&&motorArgs[3]==3&&motorArgs[4]==0);
    ack.command=MAV_CMD_DO_MOTOR_TEST;ack.result=MAV_RESULT_ACCEPTED;mavlink_msg_command_ack_encode(1,1,&msg,&ack);hw.accept(msg);
    // Firmware can arm its motor subsystem during the test; stop is still available.
    hwReady=false;hw.stopMotor();hw.stopMotor();CHECK(stopSends==1&&hw.busy());
    motorLink=false;hw.tick();CHECK(!hw.busy()&&hw.calibrationLocked());
    hwReady=true;motorLink=true;hw.startMotor(1,5,1,1,1,true);CHECK(motorSends==1&&!hw.busy());
    return EXIT_SUCCESS;
}

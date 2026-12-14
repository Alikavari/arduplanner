#pragma once
#include <QObject>
#include <QVariantMap>
#include <QVariantList>
#include <QElapsedTimer>
#include <QStringList>
#include <QMap>
#include <QRegularExpression>
#include <array>
#include <algorithm>
#include <functional>
#include <cmath>
#include <ardupilotmega/mavlink.h>

// Normal SETUP workflow; calibration requires a fresh disarmed link and confirmation. No generic command or parameter-write API is exposed to QML. Writes are restricted to frame, analog battery and supported servo parameters.
class SetupController : public QObject {
    Q_OBJECT
    Q_PROPERTY(int motorCount READ motorCount NOTIFY changed)
    Q_PROPERTY(bool motorRunning READ motorRunning NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool calibrationLocked READ calibrationLocked NOTIFY changed)
    Q_PROPERTY(QString operation READ operation NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(int position READ position NOTIFY changed)
    Q_PROPERTY(QVariantList compasses READ compasses NOTIFY changed)
    Q_PROPERTY(bool canAccept READ canAccept NOTIFY changed)
    Q_PROPERTY(bool canCancelCompass READ canCancelCompass NOTIFY changed)
    Q_PROPERTY(QVariantList radio READ radio NOTIFY changed)
    Q_PROPERTY(bool radioCapturing READ radioCapturing NOTIFY changed)
    Q_PROPERTY(bool radioTrimPhase READ radioTrimPhase NOTIFY changed)
    Q_PROPERTY(bool radioTrimReady READ radioTrimReady NOTIFY changed)
    Q_PROPERTY(QString radioTrimHint READ radioTrimHint NOTIFY changed)
    Q_PROPERTY(QString radioMapping READ radioMapping NOTIFY changed)
    Q_PROPERTY(int confirmedCount READ confirmedCount NOTIFY changed)
    Q_PROPERTY(QVariantMap frameSnapshot READ frameSnapshot NOTIFY changed)
public:
    using Command = std::function<void(uint16_t,float,float,float,float,float,float,float)>;
    std::function<bool()> ready;
    Command transmit;
    std::function<bool()> gpsReady;
    std::function<QVariantList()> parameterSnapshot;
    std::function<bool()> snapshotComplete;
    std::function<bool()> frameEligible;
    std::function<void(const QString &)> frameRead;
    std::function<void(const QString &,int,uint8_t)> frameWrite;
    std::function<void()> frameRefresh;
    std::function<void(const QString &)> hardwareRead;
    std::function<void(const QString &,float,uint8_t)> hardwareWrite;
    std::function<bool()> motorLink;
    Command motorStopTransmit;
    static int countMotors(int c,int t) {
        if(c==7||!validFrame(c,t,t))return 0;
        switch(c){case 1:return 4;case 2:case 5:return 6;case 3:case 4:return 8;case 12:return 12;default:return 0;}
    }
    int motorCount() const {const auto f=frameSnapshot();return f.size()==2?countMotors(f.value("FRAME_CLASS").toInt(),f.value("FRAME_TYPE").toInt()):0;}
    bool motorRunning() const {return state==MotorRun;}
    bool hardwareBusy() const {return state==Hardware||state==MotorCheck;}
    static bool outputFunction(int v) {
        if((v>=33&&v<=40)||(v>=82&&v<=85)||(v>=51&&v<=66)||(v>=160&&v<=179)||(v>=94&&v<=109)||(v>=140&&v<=155))return true;
        switch(v){case -1:case 0:case 1:case 6:case 7:case 8:case 9:case 10:case 12:case 13:case 14:case 15:case 22:case 23:case 27:case 28:case 29:case 30:case 31:case 32:case 73:case 74:case 75:case 76:case 81:case 88:case 90:case 91:case 92:case 93:case 120:case 121:case 122:case 123:case 124:case 125:case 126:case 127:case 129:case 130:case 131:case 132:case 133:case 134:case 135:case 136:case 138:case 139:return true;default:return false;}
    }
    static bool hardwareName(const QString &n) {
        static const QRegularExpression pattern(QStringLiteral("^(BATT2?_(MONITOR|CAPACITY|VOLT_MULT|AMP_PERVLT|AMP_OFFSET|VLT_OFFSET)|SERVO([1-9]|[12][0-9]|3[0-2])_(FUNCTION|REVERSED|MIN|TRIM|MAX))$"));
        return pattern.match(n).hasMatch();
    }
    Q_INVOKABLE void saveHardware(const QString &name,double previous,double next,bool confirmed) {
        QMap<QString,float> baseline;
        if(!confirmed||busy()||locked||!safe()||!hardwareRead||!hardwareWrite||!frameRefresh||!snapshotComplete||!snapshotComplete()||!hardwareName(name)||!std::isfinite(previous)||!std::isfinite(next)||previous==next||!snapshotNumber(name,baseline)||baseline.value(name)!=float(previous)) {note="Hardware change blocked: refresh parameters and confirm a changed valid value.";emit changed();return;}
        bool ok=false;
        if(name.startsWith("BATT")) {
            const QString prefix=name.startsWith("BATT2_")?"BATT2_":"BATT_";
            const QString field=name.mid(prefix.size());
            if(snapshotNumber(prefix+"MONITOR",baseline)) {
                const float mode=baseline.value(prefix+"MONITOR");
                if(field=="MONITOR")ok=(mode==0||mode==3||mode==4)&&(next==3||next==4);
                else if(mode==3||mode==4) {
                    if(field=="CAPACITY")ok=next>=1&&next<=100000&&std::floor(next)==next;
                    if(field=="VOLT_MULT")ok=next>=.1&&next<=100;
                    if(field=="VLT_OFFSET")ok=next>=-5&&next<=5;
                    if(mode==4&&field=="AMP_PERVLT")ok=next>=.1&&next<=1000;
                    if(mode==4&&field=="AMP_OFFSET")ok=next>=-5&&next<=5;
                }
            }
        } else if(frameEligible&&frameEligible()&&std::floor(next)==next&&next>=-1&&next<=2200) {
            const QString prefix=name.left(name.lastIndexOf('_')+1), field=name.mid(prefix.size());
            if(field=="FUNCTION")ok=outputFunction(int(next));
            else if(field=="REVERSED")ok=next==0||next==1;
            else if(snapshotNumber(prefix+"MIN",baseline)&&snapshotNumber(prefix+"TRIM",baseline)&&snapshotNumber(prefix+"MAX",baseline)) {
                const double lo=field=="MIN"?next:baseline.value(prefix+"MIN"), tr=field=="TRIM"?next:baseline.value(prefix+"TRIM"), hi=field=="MAX"?next:baseline.value(prefix+"MAX");
                ok=lo>=800&&hi<=2200&&lo<=tr&&tr<=hi&&lo<hi;
            }
        }
        if(!ok||float(next)==float(previous)){note="Unsupported value or inconsistent limits. No writes sent.";emit changed();return;}
        hwBaseline=baseline;hwKeys=baseline.keys();hwIndex=0;hwTarget=name;hwNew=float(next);hwType=0;hwPhase=HwPreflight;hwAttempted=false;state=Hardware;
        note="Checking live parameter baseline…";emit changed();requestHardware();
    }
    Q_INVOKABLE void startMotor(int motor,int percent,int seconds,int frameClass,int frameType,bool confirmed) {
        if(!confirmed||busy()||locked||!safe()||!hardwareRead||!transmit||!motorLink||!motorLink()||motor<1||motor>motorCount()||percent<1||percent>20||seconds<1||seconds>3){note="Motor test blocked: supported frame, disarmed link and explicit propeller-removal confirmation required.";emit changed();return;}
        auto f=frameSnapshot();if(f.value("FRAME_CLASS").toInt()!=frameClass||f.value("FRAME_TYPE").toInt()!=frameType){note="Frame changed; review again.";emit changed();return;}
        hwTarget.clear();hwBaseline={{"FRAME_CLASS",float(frameClass)},{"FRAME_TYPE",float(frameType)}};hwKeys=hwBaseline.keys();hwIndex=0;hwPhase=HwPreflight;hwAttempted=false;
        motorIndex=motor;motorPercent=percent;motorSeconds=seconds;motorAck=false;motorStopSent=false;state=MotorCheck;
        note="Checking live frame before individual motor test…";emit changed();requestHardware();
    }
    Q_INVOKABLE void stopMotor() {
        if(state==MotorCheck){finish("Motor test cancelled before sending.");return;}
        if(state!=MotorRun||motorStopSent)return;
        // Never retry or start a new motor test after its bounded execution window.
        if(motorAck&&deadline.elapsed()<motorSeconds*1000&&motorLink&&motorLink()&&motorStopTransmit){motorStopSent=true;motorStopTransmit(MAV_CMD_DO_MOTOR_TEST,float(motorIndex),0,0,0,0,0,0);note="Stop requested; verify physical motion. Waiting for the original timeout.";}
        else note="Stop not sent; wait for controller timeout and isolate power if motion persists.";
        emit changed();
    }
    static bool knownFrameType(int t) {
        switch(t){case 0:case 1:case 2:case 3:case 4:case 5:case 10:case 11:case 12:case 13:case 14:case 15:case 18:case 19:return true;default:return false;}
    }
    static bool supportedFrameClass(int c) { return c==1||c==2||c==3||c==4||c==5||c==7||c==12; }
    static bool validFrame(int c,int t,int oldType) {
        switch(c){case 1:return t>=0&&t<=5;case 2:case 12:return t==0||t==1;
        case 3:case 4:return t>=0&&t<=3;case 5:return t==1||t==10;
        case 7:return t==oldType&&knownFrameType(t);default:return false;}
    }
    QVariantMap frameSnapshot() const {
        if(!parameterSnapshot||!snapshotComplete||!snapshotComplete()||!frameEligible||!frameEligible())return {};
        QVariantMap result;
        for(const auto &v:parameterSnapshot()) {
            const auto r=v.toMap(); const auto name=r.value("name").toString();
            if(name!="FRAME_CLASS"&&name!="FRAME_TYPE")continue;
            bool ok=false; const double x=r.value("value").toDouble(&ok);
            if(!ok||!std::isfinite(x)||x<0||x>255||std::floor(x)!=x)return {};
            result.insert(name,int(x));
        }
        return result.size()==2?result:QVariantMap{};
    }
    Q_INVOKABLE void saveFrame(int oldClass,int oldType,int newClass,int newType,bool confirmed) {
        const auto snapshot=frameSnapshot();
        if(!confirmed||busy()||locked||!frameSafe()||!frameRead||!frameWrite||!frameRefresh||snapshot.size()!=2||
           snapshot.value("FRAME_CLASS").toInt()!=oldClass||snapshot.value("FRAME_TYPE").toInt()!=oldType||
           !(oldClass==0||supportedFrameClass(oldClass))||!knownFrameType(oldType)||!validFrame(newClass,newType,oldType)||
           (oldClass==newClass&&oldType==newType)) {
            note="Frame change blocked: confirm a supported, fresh disarmed vehicle snapshot and a valid changed combination.";emit changed();return;
        }
        frameOld={{oldClass,oldType}};frameNew={{newClass,newType}};frameTypes.fill(0);
        frameAttempted=false;frameIndex=0;framePhase=FramePreflight;state=Frame;
        note="Frame: checking both live parameters before writing…";emit changed();requestFrame();
    }
    int confirmedCount() const { int count=0; for(int i=0;i<6;++i) if(confirmedPositions & (1<<i)) ++count; return count; }
    bool radioTrimPhase() const { return state==Radio && trimPhase; }
    QString radioTrimHint() const {
        if(!radioTrimPhase())return QString();
        if(!safe()||!trimSample||!rcClock.isValid()||rcClock.elapsed()>1500)return "Waiting for fresh RC input.";
        for(int j=0;j<4;++j){int i=capturedAxes[j],v=trim[i],span=hi[i]-lo[i];
            if(v<lo[i]||v>hi[i])return QString("CH%1 is missing or outside captured endpoints.").arg(i+1);
            if(j==2){if(throttleReversed?v<hi[i]-100:v>lo[i]+100)return "Lower throttle fully.";}
            else if(v<lo[i]+span*.25||v>hi[i]-span*.25)return QString("Center %1 (CH%2).").arg(j==0?"roll":j==1?"pitch":"yaw").arg(i+1);
        }
        return QString();
    }
    bool radioTrimReady() const {return radioTrimPhase() && radioTrimHint().isEmpty();}
    QString radioMapping() const { auto a=axes(); return a[0]<0 ? QString("Read complete parameters to obtain RCMAP values") : QString("Roll CH%1 • Pitch CH%2 • Throttle CH%3 • Yaw CH%4").arg(a[0]+1).arg(a[1]+1).arg(a[2]+1).arg(a[3]+1); }
    bool busy() const { return state!=Idle; }
    bool frameBusy() const { return state==Frame; }
    bool calibrationLocked() const { return locked; }
    QString operation() const { return state==Accel?"Accelerometer":state==Simple?"Simple accel":state==Level?"Level":state==Mag||state==MagSave||state==MagCancel||state==LargeMag?"Compass":state==Reboot?"Reboot":state==Radio?"Radio":state==Frame?"Frame configuration":state==Hardware?"Hardware parameter":state==MotorCheck||state==MotorRun?"Motor Test":QString(); }
    QString status() const { return note; }
    int position() const { return state==Accel && !positionSent ? requestedPosition : 0; }
    bool radioCapturing() const { return state==Radio; }
    QVariantList compasses() const { QVariantList a; for(int i=0;i<8;i++) if(mask & (1<<i)) a.append(QVariantMap{{"id",i+1},{"progress",magProgress[i]},{"result",magResult[i]},{"fitness",magFitness[i]},{"saved",bool(savedMask&(1<<i))},{"offsetX",magOffsets[i][0]},{"offsetY",magOffsets[i][1]},{"offsetZ",magOffsets[i][2]}}); return a; }
    bool canCancelCompass() const { return state==Mag; }
    bool canAccept() const { if(state!=Mag||!mask||!startAck) return false; for(int i=0;i<8;i++) if((mask&(1<<i)) && (magResult[i]!=MAG_CAL_SUCCESS || !(freshMask&(1<<i)))) return false; return true; }
    QVariantList radio() const { QVariantList a; for(int i=0;i<18;i++) a.append(QVariantMap{{"channel",i+1},{"pwm",current[i]},{"min",lo[i]},{"max",hi[i]},{"trim",trim[i]},{"valid",lo[i]>0 && hi[i]-lo[i]>=300 && trim[i]>=lo[i] && trim[i]<=hi[i]}}); return a; }
    Q_INVOKABLE void startAccel(bool confirmed) { if(!start(Accel,confirmed))return; requestedPosition=0; positionSent=false; confirmedPositions=0; cmd(MAV_CMD_PREFLIGHT_CALIBRATION,0,0,0,0,1); }
    Q_INVOKABLE void startLevel(bool confirmed) { if(!start(Level,confirmed))return; cmd(MAV_CMD_PREFLIGHT_CALIBRATION,0,0,0,0,2); }
    Q_INVOKABLE void startSimple(bool confirmed) { if(!start(Simple,confirmed))return; cmd(MAV_CMD_PREFLIGHT_CALIBRATION,0,0,0,0,4); }
    Q_INVOKABLE void confirmPosition() { if(state!=Accel||!position()||!safe())return; positionSent=true; confirmedPositions |= 1<<(requestedPosition-1); note="Waiting for flight controller to request the next orientation…"; deadline.restart(); cmd(MAV_CMD_ACCELCAL_VEHICLE_POS,float(requestedPosition)); emit changed(); }
    Q_INVOKABLE void startCompass(bool confirmed) { if(!start(Mag,confirmed))return; mask=0; freshMask=0; savedMask=0; saveAck=false; magProgress.fill(0); magResult.fill(-1); magFitness.fill(-1); for(auto &offset:magOffsets)offset.fill(0); cmd(MAV_CMD_DO_START_MAG_CAL,0,0,0,0,0); }
    Q_INVOKABLE void startLargeCompass(double heading,bool confirmed) {
        if(!std::isfinite(heading)||heading<0||heading>=360||!gpsReady||!gpsReady()) {
            note="Large Vehicle MagCal requires fresh 3D GPS and an independently verified true heading (0–<360°).";emit changed();return;
        }
        if(!start(LargeMag,confirmed))return;
        mask=0;freshMask=0;savedMask=0;
        cmd(MAV_CMD_FIXED_MAG_CAL_YAW,float(heading));
    }
    Q_INVOKABLE void rebootController(bool confirmed) {
        if(!start(Reboot,confirmed))return;
        note="Reboot requested; waiting for controller ACK and link interruption. No automatic resend.";emit changed();
        cmd(MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN,1);
    }
    Q_INVOKABLE void acceptCompass() { if(!canAccept()||!safe())return; state=MagSave; savedMask=0; saveAck=false; deadline.restart(); note="Waiting for compass save acknowledgement…"; cmd(MAV_CMD_DO_ACCEPT_MAG_CAL,float(mask)); emit changed(); }
    Q_INVOKABLE void cancel() {
        if(state==Mag && safe()) { state=MagCancel; deadline.restart(); note="Waiting for compass cancellation acknowledgement…"; cmd(MAV_CMD_DO_CANCEL_MAG_CAL); emit changed(); }
        else if(state==Radio) {lo.fill(0);hi.fill(0);trim.fill(0);finish("Radio capture discarded; no changes sent.");}
        else if(state==Accel||state==Level||state==Simple) uncertain("Local calibration stopped. Controller may still be calibrating; power cycle on bench before retrying.");
    }
    Q_INVOKABLE void startRadio() {
        auto a=axes();
        if(busy()||!safe()||a[0]<0||!rcClock.isValid()||rcClock.elapsed()>1500){note="Fresh RC input, disarmed link and complete RCMAP parameters required.";emit changed();return;}
        capturedAxes=a; throttleReversed=false;
        for(const auto &v:parameterSnapshot()){const auto r=v.toMap();if(r.value("name").toString()==QString("RC%1_REVERSED").arg(a[2]+1))throttleReversed=r.value("value").toInt()==1;}
        state=Radio; trimPhase=false; trimSample=false; lo.fill(0);hi.fill(0);trim.fill(0);deadline.restart();note="Move all four sticks and switches through full travel.";emit changed();
    }
    Q_INVOKABLE void finishRange() {
        if(state!=Radio||trimPhase||!safe()||!rcClock.isValid()||rcClock.elapsed()>1500)return;
        for(int i:capturedAxes) if(!lo[i]||hi[i]-lo[i]<400){note="Move all four primary sticks through at least 400 µs of travel.";emit changed();return;}
        trimPhase=true; trimSample=false; trim.fill(0); deadline.restart(); note="Center roll, pitch and yaw; lower throttle fully. Wait for a new RC sample, then review trims.";emit changed();
    }
    Q_INVOKABLE void finishRadio() {
        if(state!=Radio||!trimPhase||!safe()||!trimSample||!rcClock.isValid()||rcClock.elapsed()>1500)return;
        if(axes()!=capturedAxes){finish("Channel mapping changed; capture discarded.");return;}
        if(!radioTrimReady()){note=radioTrimHint();emit changed();return;}
        finish("Primary endpoints and trims validated. Review only; no parameters written.");
    }
    void rc(const uint16_t *p,int n) { rcClock.restart();for(int i=0;i<18;i++){int v=i<n?p[i]:0;current[i]=(v>=800&&v<=2200)?v:0;if(state==Radio&&!trimPhase&&current[i]){lo[i]=lo[i]?std::min(lo[i],v):v;hi[i]=std::max(hi[i],v);}} if(state==Radio&&trimPhase){trim=current;trimSample=true;} emit changed(); }
    void linkLost() { if(state==Hardware)finishHardware(false,"Link lost",false); else if(state==MotorRun)uncertain("Link lost during motor test; verify stopped physically and isolate power if necessary."); else if(state==MotorCheck)finish("Link lost before motor command."); else if(state==Frame) finishFrame(false,"Link lost",false); else if(state==Reboot) finish(startAck?"Reboot acknowledged; link interrupted. Reconnect and verify controller startup.":"Link interrupted after reboot request; reboot not confirmed. Reconnect and verify."); else if(busy()) uncertain("Link lost; calibration outcome unknown. Inspect controller and power cycle on bench before retrying.");current.fill(0);lo.fill(0);hi.fill(0);trim.fill(0);rcClock.invalidate();mask=0;freshMask=0;savedMask=0;emit changed(); }
    void tick() { if(rcClock.isValid() && rcClock.elapsed()>2000){current.fill(0);rcClock.invalidate();emit changed();} if(!busy())return;if(state==Hardware||state==MotorCheck){tickHardware();return;}if(state==MotorRun){tickMotor();return;}if(state==Frame){tickFrame();return;}if(state==Reboot){if(deadline.elapsed()>15000)finish(startAck?"Reboot accepted but link interruption not observed. Verify controller startup.":"Reboot not acknowledged; verify controller before retrying.");return;}if(!safe()){uncertain("Safety condition lost. Calibration outcome unknown; inspect controller before retrying.");return;} if(state==Radio && (!rcClock.isValid()||rcClock.elapsed()>2000)){lo.fill(0);hi.fill(0);trim.fill(0);finish("RC signal lost; capture aborted without writes.");return;} if(deadline.elapsed()>(state==Mag?240000:state==Accel?60000:state==Radio?180000:state==LargeMag?45000:15000)) uncertain("Timed out. Controller outcome unknown; power cycle on bench before retrying."); }
    void accept(const mavlink_message_t &m) {
        if(state==Hardware||state==MotorCheck){acceptHardware(m);return;}
        if(state==MotorRun){acceptMotor(m);return;}
        if(state==Frame){acceptFrame(m);return;}
        if(!busy()||!safe())return;
        if(m.msgid==MAVLINK_MSG_ID_COMMAND_ACK) {
            mavlink_command_ack_t a{};mavlink_msg_command_ack_decode(&m,&a);
            if((a.target_system && a.target_system!=255)||(a.target_component && a.target_component!=190))return;
            uint16_t expected=state==Mag?MAV_CMD_DO_START_MAG_CAL:state==MagSave?MAV_CMD_DO_ACCEPT_MAG_CAL:state==MagCancel?MAV_CMD_DO_CANCEL_MAG_CAL:state==LargeMag?MAV_CMD_FIXED_MAG_CAL_YAW:state==Reboot?MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN:(state==Accel||state==Level||state==Simple)?MAV_CMD_PREFLIGHT_CALIBRATION:0;
            if(!expected||a.command!=expected)return;
            if(a.result==MAV_RESULT_IN_PROGRESS){if(state==LargeMag)deadline.restart();return;}
            if(a.result!=MAV_RESULT_ACCEPTED){if(state==Reboot){finish(QString("Reboot rejected (%1).").arg(a.result));return;}if(state==LargeMag){finish(QString("Large Vehicle MagCal rejected (%1); verify compass state.").arg(a.result));return;}uncertain(QString("Controller rejected command (%1); inspect calibration state before retrying.").arg(a.result));return;}
            startAck=true;
            if(state==Reboot){note="Reboot acknowledged; waiting for link interruption…";deadline.restart();emit changed();}
            else if(state==LargeMag)finishCalibration("Large Vehicle MagCal acknowledged. Reboot and verify heading after the automatic parameter refresh.");
            else if(state==Level||state==Simple)finishCalibration("Controller accepted calibration. Verify attitude before use.");
            else if(state==MagSave){saveAck=true; checkSaved();}
            else if(state==MagCancel)finish("Controller acknowledged compass cancellation.");
            else {note=state==Mag?"Rotate vehicle slowly through all orientations; wait for every compass report.":"Waiting for requested orientation…";emit changed();}
        } else if(state==Accel && m.msgid==MAVLINK_MSG_ID_COMMAND_LONG) {
            mavlink_command_long_t c{};mavlink_msg_command_long_decode(&m,&c);
            if(c.command!=MAV_CMD_ACCELCAL_VEHICLE_POS||(c.target_system&&c.target_system!=255)||(c.target_component&&c.target_component!=190))return;
            if(c.param1==16777215.f){if(confirmedPositions==63)finishCalibration("Controller reported accelerometer calibration successful. Verify attitude and parameters before use.");else uncertain("Unexpected completion report; not all six poses were confirmed in this session. Verify on bench.");return;}
            if(c.param1==16777216.f){finish("Controller reported accelerometer calibration failed.");return;}
            if(c.param1>=1 && c.param1<=6 && std::floor(c.param1)==c.param1 && !(confirmedPositions & (1<<(int(c.param1)-1))) && int(c.param1)!=requestedPosition){requestedPosition=int(c.param1);positionSent=false;deadline.restart();note="Place the vehicle in the requested orientation and keep it still.";emit changed();}
        } else if(state==Mag && m.msgid==MAVLINK_MSG_ID_MAG_CAL_PROGRESS) {
            mavlink_mag_cal_progress_t p{};mavlink_msg_mag_cal_progress_decode(&m,&p);if(p.compass_id>=8)return;mask|=p.cal_mask|(1<<p.compass_id);freshMask|=1<<p.compass_id;magProgress[p.compass_id]=p.completion_pct;emit changed();
        } else if((state==Mag||state==MagSave) && m.msgid==MAVLINK_MSG_ID_MAG_CAL_REPORT) {
            mavlink_mag_cal_report_t r{};mavlink_msg_mag_cal_report_decode(&m,&r);if(r.compass_id>=8 || !(freshMask&(1<<r.compass_id)))return;
            if(state==MagSave){if((mask&(1<<r.compass_id)) && r.cal_status==MAG_CAL_SUCCESS && r.autosaved){savedMask|=1<<r.compass_id;checkSaved();}return;}
            mask|=r.cal_mask|(1<<r.compass_id);magResult[r.compass_id]=r.cal_status;magFitness[r.compass_id]=r.fitness;magOffsets[r.compass_id]={{r.ofs_x,r.ofs_y,r.ofs_z}};if(r.cal_status==MAG_CAL_SUCCESS)magProgress[r.compass_id]=100;note=canAccept()?"All reported compasses passed. Review results, then accept to save.":"Waiting for all compass results; cancel if any fails.";emit changed();
        }
    }
signals: void changed();
private:
    enum State{Idle,Accel,Level,Simple,Mag,MagSave,MagCancel,Radio,Frame,LargeMag,Reboot,Hardware,MotorCheck,MotorRun}; State state=Idle;
    bool locked=false,startAck=false,positionSent=false; int requestedPosition=0,mask=0,confirmedPositions=0;
    int freshMask=0,savedMask=0; bool saveAck=false,trimPhase=false,trimSample=false,throttleReversed=false;
    std::array<int,4> capturedAxes{};
    std::array<int,4> axes() const {
        std::array<int,4> a{{-1,-1,-1,-1}}; const QStringList keys={"RCMAP_ROLL","RCMAP_PITCH","RCMAP_THROTTLE","RCMAP_YAW"};
        if(!parameterSnapshot||!snapshotComplete||!snapshotComplete())return a;
        for(const auto &v:parameterSnapshot()){auto r=v.toMap();int j=keys.indexOf(r.value("name").toString());if(j<0)continue;bool ok=false;double x=r.value("value").toDouble(&ok);if(ok&&x>=1&&x<=18&&std::floor(x)==x)a[j]=int(x)-1;}
        for(int i=0;i<4;++i){if(a[i]<0)return {{-1,-1,-1,-1}};for(int j=0;j<i;++j)if(a[i]==a[j])return {{-1,-1,-1,-1}};}return a;
    }
    void checkSaved(){if(saveAck&&mask&&(savedMask&mask)==mask)finishCalibration("All expected compasses reported saved successfully. Use Reboot FC and verify heading after the automatic parameter refresh.");else {note="Waiting for ACK and saved reports from every expected compass…";emit changed();}}
    enum HardwarePhase{HwPreflight,HwEcho,HwPause,HwVerify};
    HardwarePhase hwPhase=HwPreflight;
    QMap<QString,float> hwBaseline;
    QStringList hwKeys;
    QString hwTarget;
    int hwIndex=0,motorIndex=0,motorPercent=0,motorSeconds=0;
    float hwNew=0; uint8_t hwType=0;
    bool hwAttempted=false,motorAck=false,motorStopSent=false;
    bool snapshotNumber(const QString &name,QMap<QString,float> &out) const {
        if(!parameterSnapshot)return false;
        for(const auto &item:parameterSnapshot()) {const auto r=item.toMap();if(r.value("name").toString()!=name)continue;bool ok=false;float v=r.value("value").toFloat(&ok);if(!ok||!std::isfinite(v))return false;out.insert(name,v);return true;}return false;
    }
    QString hwName() const {return hwPhase==HwPreflight?hwKeys.value(hwIndex):hwTarget;}
    static bool hardwareValueFits(float v,uint8_t type){
        if(type==MAV_PARAM_TYPE_REAL32)return std::isfinite(v);
        if(std::floor(v)!=v)return false;
        switch(type){case MAV_PARAM_TYPE_UINT8:return v>=0&&v<=255;case MAV_PARAM_TYPE_INT8:return v>=-128&&v<=127;case MAV_PARAM_TYPE_UINT16:return v>=0&&v<=65535;case MAV_PARAM_TYPE_INT16:return v>=-32768&&v<=32767;case MAV_PARAM_TYPE_UINT32:return v>=0&&double(v)<=4294967295.0;case MAV_PARAM_TYPE_INT32:return double(v)>=-2147483648.0&&double(v)<=2147483647.0;default:return false;}
    }
    void finishHardware(bool success,const QString &why,bool refresh=true) {
        const bool motorCheck=state==MotorCheck;
        if(!success&&hwAttempted)locked=true;
        finish(success?"Parameter readback verified. Refresh, reboot if required and independently check configuration before flight.":(hwAttempted?"Write outcome uncertain; do not fly. ":"No write sent. ")+why);
        if(!motorCheck&&refresh&&frameRefresh)frameRefresh();
    }
    void requestHardware(){if(!safe()){finishHardware(false,"Safety condition lost");return;}deadline.restart();hardwareRead(hwName());}
    void tickHardware(){if(!safe()){finishHardware(false,"Safety condition lost");return;}if(hwPhase==HwPause&&deadline.elapsed()>=250){hwPhase=HwVerify;requestHardware();return;}if(deadline.elapsed()>5000)finishHardware(false,"Timed out: "+hwName());}
    void acceptHardware(const mavlink_message_t &m){
        if(!safe()){finishHardware(false,"Safety condition lost");return;}
        if(m.msgid!=MAVLINK_MSG_ID_PARAM_VALUE||hwPhase==HwPause)return;
        mavlink_param_value_t v{};mavlink_msg_param_value_decode(&m,&v);int n=0;while(n<16&&v.param_id[n])++n;
        const auto name=hwName();if(QString::fromLatin1(v.param_id,n)!=name)return;
        const float expected=hwPhase==HwPreflight?hwBaseline.value(name):hwNew;
        const bool typeOk=(v.param_type>=1&&v.param_type<=6)||v.param_type==MAV_PARAM_TYPE_REAL32;
        if(!typeOk||!std::isfinite(v.param_value)||v.param_value!=expected||(hwPhase!=HwPreflight&&v.param_type!=hwType)){finishHardware(false,"Unexpected value/type: "+name);return;}
        if(hwPhase==HwPreflight){
            if(name==hwTarget)hwType=v.param_type;
            if(++hwIndex<hwKeys.size()){requestHardware();return;}
            if(state==MotorCheck){if(!safe()||!frameEligible||!frameEligible()||!motorLink||!motorLink()){finishHardware(false,"Link not ready");return;}state=MotorRun;deadline.restart();note="Motor command sent once; waiting for ACK and controller timeout.";emit changed();cmd(MAV_CMD_DO_MOTOR_TEST,float(motorIndex),0,float(motorPercent),float(motorSeconds));return;}
            if(!hardwareValueFits(hwNew,hwType)){finishHardware(false,"Value cannot be represented by the parameter type");return;}
            hwPhase=HwEcho;hwAttempted=true;deadline.restart();note="Writing "+hwTarget+"; waiting for echo and readback…";emit changed();hardwareWrite(hwTarget,hwNew,hwType);
        }else if(hwPhase==HwEcho){hwPhase=HwPause;deadline.restart();}
        else if(hwPhase==HwVerify)finishHardware(true,{});
    }
    void acceptMotor(const mavlink_message_t &m){
        if(m.msgid!=MAVLINK_MSG_ID_COMMAND_ACK||motorStopSent||motorAck)return;
        mavlink_command_ack_t a{};mavlink_msg_command_ack_decode(&m,&a);
        if(a.command!=MAV_CMD_DO_MOTOR_TEST||(a.target_system&&a.target_system!=255)||(a.target_component&&a.target_component!=190))return;
        if(a.result==MAV_RESULT_ACCEPTED){motorAck=true;note="Motor test acknowledged. Verify rotation and physical stop.";emit changed();}
        else if(a.result!=MAV_RESULT_IN_PROGRESS){locked=true;finish(QString("Motor command rejected (%1); verify physical stop before retrying.").arg(a.result));}
    }
    void tickMotor(){
        if(!motorLink||!motorLink()){uncertain("Motor test link lost. Verify physical stop; isolate power if needed.");return;}
        // ArduCopter may report armed during motor test. Do not treat this alone as loss of safety.
        if(deadline.elapsed()>motorSeconds*1000+5000){if(motorAck&&safe())finish("Test time elapsed; controller reports disarmed. Verify physical stop and direction.");else uncertain("Motor test outcome unconfirmed. Verify physical stop and isolate power before retrying.");}
    }
    enum FramePhase{FramePreflight,FrameEcho,FramePause,FrameVerify,FrameFinal};
    FramePhase framePhase=FramePreflight;
    int frameIndex=0;
    bool frameAttempted=false;
    std::array<int,2> frameOld{},frameNew{};
    std::array<uint8_t,2> frameTypes{};
    QString frameName() const { return frameIndex==0?QStringLiteral("FRAME_CLASS"):QStringLiteral("FRAME_TYPE"); }
    bool frameSafe() const { return safe()&&frameEligible&&frameEligible(); }
    void finishFrame(bool success,const QString &why,bool refresh=true) {
        const QString result=success?QStringLiteral("Frame parameters verified. Reboot manually on bench and verify motor order, direction and outputs before flight."):
            (frameAttempted?QStringLiteral("Frame write may be partial; do not fly. "):QStringLiteral("No frame writes attempted. "))+why+QStringLiteral(". Refresh and verify both parameters.");
        if(!success&&frameAttempted)locked=true;
        finish(result);
        if(refresh&&frameRefresh)frameRefresh();
    }
    void requestFrame() {
        if(!frameSafe()){finishFrame(false,"Safety condition lost");return;}
        deadline.restart();frameRead(frameName());
    }
    void nextFrameWrite(int start) {
        if(!frameSafe()){finishFrame(false,"Safety condition lost");return;}
        for(frameIndex=start;frameIndex<2;++frameIndex)if(frameNew[frameIndex]!=frameOld[frameIndex])break;
        if(frameIndex==2){frameIndex=0;framePhase=FrameFinal;requestFrame();return;}
        framePhase=FrameEcho;frameAttempted=true;deadline.restart();
        note="Writing "+frameName()+"; waiting for echo and independent readback…";emit changed();
        frameWrite(frameName(),frameNew[frameIndex],frameTypes[frameIndex]);
    }
    void tickFrame() {
        if(!frameSafe()){finishFrame(false,"Safety condition lost");return;}
        if(framePhase==FramePause&&deadline.elapsed()>=250){framePhase=FrameVerify;requestFrame();return;}
        if(deadline.elapsed()>5000)finishFrame(false,"Timed out waiting for "+frameName());
    }
    void acceptFrame(const mavlink_message_t &m) {
        if(!frameSafe()){finishFrame(false,"Safety condition lost");return;}
        if(m.msgid!=MAVLINK_MSG_ID_PARAM_VALUE||framePhase==FramePause)return;
        mavlink_param_value_t v{};mavlink_msg_param_value_decode(&m,&v);
        int n=0;while(n<16&&v.param_id[n])++n;
        if(QString::fromLatin1(v.param_id,n)!=frameName())return;
        const bool typeOk=(v.param_type>=1&&v.param_type<=6)||v.param_type==MAV_PARAM_TYPE_REAL32;
        const int expected=framePhase==FramePreflight?frameOld[frameIndex]:frameNew[frameIndex];
        if(!typeOk||!std::isfinite(v.param_value)||v.param_value!=float(expected)||
           (framePhase!=FramePreflight&&v.param_type!=frameTypes[frameIndex])) {
            finishFrame(false,"Unexpected value/type for "+frameName());return;
        }
        switch(framePhase) {
        case FramePreflight:
            frameTypes[frameIndex]=v.param_type;
            if(frameIndex==0){frameIndex=1;requestFrame();}else nextFrameWrite(0);
            break;
        case FrameEcho:framePhase=FramePause;deadline.restart();break;
        case FrameVerify:nextFrameWrite(frameIndex+1);break;
        case FrameFinal:if(frameIndex==0){frameIndex=1;requestFrame();}else finishFrame(true,{});break;
        case FramePause:break;
        }
    }
    QString note="Ready. Calibration is available on a connected, disarmed vehicle.";
    QElapsedTimer deadline,rcClock;
    std::array<int,8> magProgress{},magResult{};std::array<float,8> magFitness{};std::array<std::array<float,3>,8> magOffsets{};
    std::array<int,18> current{},lo{},hi{},trim{};
    bool safe() const {return ready && ready();}
    bool start(State s,bool confirmed) {if(!confirmed||busy()||locked||!safe()||!transmit){note=locked?"Restart the application after checking/power cycling the controller on bench.":"Explicit confirmation, fresh disarmed heartbeat and idle transfers required.";emit changed();return false;}state=s;startAck=false;deadline.restart();note="Waiting for controller response…";emit changed();return true;}
    void cmd(uint16_t c,float a=0,float b=0,float d=0,float e=0,float f=0,float g=0,float h=0){if(safe()&&transmit)transmit(c,a,b,d,e,f,g,h);}
    void finish(const QString &s){state=Idle;note=s;emit changed();}
    void finishCalibration(const QString &s){finish(s);if(frameRefresh)frameRefresh();}
    void uncertain(const QString &s){if(state!=Radio)locked=true;finish(s);}
};

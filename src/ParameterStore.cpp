#include "ParameterStore.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QRegularExpression>
#include <QStringList>

namespace {
QString typeName(uint8_t type) {
    switch(type) {
    case 1:return "UINT8"; case 2:return "INT8";
    case 3:return "UINT16"; case 4:return "INT16";
    case 5:return "UINT32"; case 6:return "INT32";
    case 7:return "UINT64"; case 8:return "INT64";
    case 9:return "REAL32"; case 10:return "REAL64";
    default:return QString("TYPE %1").arg(int(type));
    }
}
QString displayValue(float value, uint8_t type) {
    if (!std::isfinite(value)) return QStringLiteral("Invalid");
    // ArduPilot uses C-cast encoding, not the bytewise union convention.
    if(type>=1 && type<=8) return QString::number(double(value),'f',0);
    return QString::number(double(value),'g',std::numeric_limits<float>::max_digits10);
}
}
ParameterStore::ParameterStore(QObject *parent):QObject(parent) {
    timer.setInterval(250);
    connect(&timer,&QTimer::timeout,this,&ParameterStore::advance);
}
void ParameterStore::reset() {
    timer.stop(); running=false; finished=false; expected=0; phase=Idle; pending.clear(); stagedBaseline.clear(); outcomes.clear(); types.clear(); actual.clear(); queue.clear(); target.clear();
    indexed.clear(); names.clear(); attempts.clear(); published.clear(); dirty=false;
    message="Connect to a vehicle to read parameters"; emit changed();
}
void ParameterStore::start() {
    if(busy()||!pending.isEmpty())return;
    timer.stop(); indexed.clear(); names.clear(); attempts.clear(); published.clear(); types.clear(); actual.clear(); outcomes.clear();
    expected=0; cursor=0; listAttempts=1; running=true; finished=false; dirty=false;
    clock.restart(); lastProgress=lastList=lastRecovery=lastPublish=0;
    message="Requesting full parameter list…"; emit changed(); timer.start(); emit requestList();
}
void ParameterStore::cancel() { if(writing())stopWrite("Cancelled; in-flight write may have applied. Refresh before retrying."); else if(running) stop("Cancelled — partial snapshot"); }
void ParameterStore::stop(const QString &reason,bool success) {
    timer.stop(); running=false; finished=success; message=reason; publish();
}
void ParameterStore::publish() {
    published.clear(); published.reserve(indexed.size());
    for(auto it=indexed.cbegin();it!=indexed.cend();++it) {
        auto row=it.value();const auto name=row.value("name").toString();
        row["pending"]=pending.contains(name);
        row["newValue"]=pending.contains(name)?displayValue(pending.value(name),types.value(name)):row.value("value").toString();
        row["writeState"]=outcomes.value(name);
        const auto t=types.value(name); row["editable"]=(t>=1&&t<=6)||t==9;
        published.append(row);
    }
    std::sort(published.begin(),published.end(),[](const QVariant &a,const QVariant &b){
        return a.toMap().value("name").toString()<b.toMap().value("name").toString();
    });
    dirty=false; lastPublish=clock.isValid()?clock.elapsed():0; emit changed();
}
void ParameterStore::accept(const QString &name,float value,uint8_t type,uint16_t index,uint16_t count) {
    if(writing()){acceptWrite(name,value,type);return;}
    if(!running){
        if(finished&&names.contains(name)&&types.value(name)==type&&std::isfinite(value)&&actual.value(name)!=value){
            actual[name]=value;indexed[names.value(name)]["value"]=displayValue(value,type);outcomes.remove(name);publish();
        }
        return;
    }
    if(name.isEmpty() || count==0 || index>=count || count>32768) return;
    if(expected && expected!=count) { stop("Parameter count changed — refresh required"); return; }
    if(!expected) expected=count;
    if((indexed.contains(index) && indexed.value(index).value("name").toString()!=name) ||
       (names.contains(name) && names.value(name)!=index)) {
        stop("Parameter indices changed — refresh required"); return;
    }
    bool isNew=!indexed.contains(index);
    types[name]=type;actual[name]=value;
    QVariantMap row{{"name",name},{"value",displayValue(value,type)},{"type",typeName(type)},{"index",int(index)}};
    if(isNew || indexed.value(index)!=row) { indexed[index]=row; names[name]=index; dirty=true; }
    if(isNew) { lastProgress=clock.elapsed(); message="Receiving parameters…"; }
    if(indexed.size()==expected) stop("Complete — edit values, then review and write",true);
}
void ParameterStore::advance() {
    if(writing()){
        if(!readyToWrite()){stopWrite("Safety condition lost; refresh before retrying.");return;}
        if(clock.elapsed()-sentAt>=3000){if(writeAttempts>=3)stopWrite("No matching confirmation; refresh before retrying.");else dispatchWrite();}
        return;
    }
    if(!running) return;
    const auto now=clock.elapsed();
    if(now>600000) { stop("Download timed out — partial snapshot"); return; }
    if(!expected) {
        if(now-lastList>=4000) {
            if(listAttempts>=3) { stop("No parameter response — refresh to retry"); return; }
            ++listAttempts; lastList=now; emit requestList();
        }
    } else if(now-lastProgress>=2500 && now-lastRecovery>=1000) {
        // Bounded recovery batches; never write a parameter. Rotate through missing indices.
        lastRecovery=now; int sent=0;
        for(int scanned=0;scanned<expected && sent<8;++scanned) {
            int i=cursor; cursor=(cursor+1)%expected;
            if(indexed.contains(i) || attempts.value(i)>=4) continue;
            ++attempts[i]; ++sent; emit requestIndex(i);
        }
        if(!sent) { stop("Some parameters missing — refresh to retry"); return; }
        message="Recovering missing parameters…"; dirty=true;
    }
    if(dirty && now-lastPublish>=250) publish();
}

QString ParameterStore::homePath() const { return QDir::homePath(); }
bool ParameterStore::readyToWrite() const { return writeReady && writeReady(); }
bool ParameterStore::parseValue(const QString &name,const QString &text,float &value) const {
    if(!types.contains(name)||!std::isfinite(actual.value(name)))return false;
    bool ok=false;const double d=text.trimmed().toDouble(&ok);
    if(!ok||!std::isfinite(d)||std::abs(d)>std::numeric_limits<float>::max())return false;
    const auto t=types.value(name);value=float(d);
    if(!std::isfinite(value)||(d!=0&&value==0))return false;
    if(t==9)return true;
    if(t<1||t>6||std::trunc(d)!=d||double(value)!=d)return false;
    switch(t){case 1:return d>=0&&d<=255;case 2:return d>=-128&&d<=127;case 3:return d>=0&&d<=65535;case 4:return d>=-32768&&d<=32767;case 5:return d>=0&&d<=4294967295.0;case 6:return d>=-2147483648.0&&d<=2147483647.0;default:return false;}
}
bool ParameterStore::stageReviewed(const QString &name,const QString &text,const QString &reviewedValue) {
    // The editor may have been open while another GCS changed this parameter.
    // Do not silently rebase the edit onto a value the operator never reviewed.
    if (!actual.contains(name) || displayValue(actual.value(name),types.value(name)) != reviewedValue) {
        message="Parameter changed while editing. Cancel and reopen the editor to review the current value.";
        emit changed(); return false;
    }
    return stage(name,text);
}
bool ParameterStore::stage(const QString &name,const QString &text){
    float v=0;
    if(busy()||!finished||!readyToWrite()){
        message="Edit rejected: a fresh disarmed link, complete snapshot and idle transfers are required.";
        emit changed();return false;
    }
    if(!parseValue(name,text,v)){
        message=QString("Invalid value for %1 (%2). Enter a finite number in the parameter's supported range and precision.").arg(name,typeName(types.value(name)));
        emit changed();return false;
    }
    // Re-editing an already staged value must not erase its original baseline
    // when another client has changed the controller's value in the meantime.
    if(pending.contains(name) && v!=actual.value(name) && stagedBaseline.value(name)!=actual.value(name)) {
        message="Controller value changed since staging. Discard the affected edit (or all pending changes), then review again.";
        emit changed();return false;
    }
    outcomes.remove(name);if(v==actual.value(name)){pending.remove(name);stagedBaseline.remove(name);}else {pending[name]=v;stagedBaseline[name]=actual.value(name);}
    message=QString("%1 pending change(s); nothing sent").arg(pending.size());publish();return true;
}
void ParameterStore::discard(){if(busy())return;pending.clear();stagedBaseline.clear();outcomes.clear();message="Pending changes discarded locally; confirmed controller writes are not undone.";publish();}
bool ParameterStore::writePending(bool confirmed){
    if(!confirmed||busy()||!finished||pending.isEmpty()||!readyToWrite())return false;
    queue=pending.keys();verified=0;phase=Preflight;clock.restart();timer.start();nextWrite();return true;
}
void ParameterStore::nextWrite(){
    if(queue.isEmpty()){phase=Idle;timer.stop();message=QString("%1 parameter(s) verified by readback. Reboot if required by firmware.").arg(verified);publish();return;}
    target=queue.takeFirst();desired=pending.value(target);baseline=stagedBaseline.value(target);targetType=types.value(target);phase=Preflight;writeAttempts=0;
    message=QString("Checking %1 before write (%2 remaining)").arg(target).arg(queue.size()+1);publish();dispatchWrite();
}
void ParameterStore::dispatchWrite(){
    if(!readyToWrite()){stopWrite("Safety condition lost; refresh before retrying.");return;}
    ++writeAttempts;sentAt=clock.elapsed();
    if(phase==Set)emit setValue(target,desired,targetType);else emit requestName(target);
}
void ParameterStore::stopWrite(const QString &reason){
    if(!writing())return;
    if(!target.isEmpty())outcomes[target]="failed";
    phase=Idle;timer.stop();queue.clear();finished=false;
    message=QString("%1: %2 verified; %3. Discard pending and refresh.").arg(target).arg(verified).arg(reason);publish();
}
void ParameterStore::checkWriteSafety(){if(writing()&&!readyToWrite())stopWrite("Link/armed/setup condition changed; in-flight write may have applied.");}
void ParameterStore::acceptWrite(const QString &name,float value,uint8_t type){
    if(!readyToWrite()){stopWrite("Safety condition lost; in-flight write may have applied.");return;}
    if(name!=target||type!=targetType||!std::isfinite(value))return;
    if(phase==Preflight){
        if(value!=baseline&&value!=desired){stopWrite("Controller value changed since snapshot");return;}
        phase=value==desired?Verify:Set;writeAttempts=0;dispatchWrite();return;
    }
    if(value!=desired)return; // old echo or rejected/clamped value: never report success
    if(phase==Set){phase=Verify;writeAttempts=0;dispatchWrite();return;}
    if(phase==Verify){actual[name]=value;indexed[names.value(name)]["value"]=displayValue(value,type);pending.remove(name);stagedBaseline.remove(name);outcomes[name]="verified";++verified;nextWrite();}
}
bool ParameterStore::saveFile(const QString &path){
    if(busy()||!finished||path.trimmed().isEmpty())return false;
    QSaveFile file(path.trimmed());if(!file.open(QIODevice::WriteOnly)){message=file.errorString();emit changed();return false;}
    QByteArray data="# ArduPlanner confirmed parameter snapshot (pending edits excluded)\n";
    for(const auto &v:published){const auto r=v.toMap();const auto name=r.value("name").toString();if(!std::isfinite(actual.value(name)))continue;data+=name.toLatin1()+","+r.value("value").toString().toLatin1()+"\n";}
    if(file.write(data)!=data.size()||!file.commit()){message=file.errorString();emit changed();return false;}
    message="Saved confirmed parameter snapshot";emit changed();return true;
}
bool ParameterStore::loadFile(const QString &path){
    if(busy()||!finished||!readyToWrite()||path.trimmed().isEmpty())return false;
    QFile file(path.trimmed());if(!file.open(QIODevice::ReadOnly)||file.size()>4*1024*1024){message="Cannot open parameter file (max 4 MiB)";emit changed();return false;}
    QMap<QString,float> imported;QHash<QString,bool> seen;int unknown=0,lineNo=0;
    const QRegularExpression sep("[,\\s=]+");
    while(!file.atEnd()){
        ++lineNo;const QString line=QString::fromUtf8(file.readLine()).trimmed();if(line.isEmpty()||line.startsWith('#')||line.startsWith(';'))continue;
        const auto fields=line.split(sep,Qt::SkipEmptyParts);
        if(fields.size()!=2||seen.contains(fields[0])){message=QString("Invalid or duplicate parameter at line %1; no edits imported").arg(lineNo);emit changed();return false;}
        const auto name=fields[0];seen[name]=true;
        if(!names.contains(name)){++unknown;continue;}
        float v=0;if(!parseValue(name,fields[1],v)){message=QString("Invalid/unsupported value for %1 at line %2; no edits imported").arg(name).arg(lineNo);emit changed();return false;}
        if(v!=actual.value(name))imported[name]=v;
    }
    if(file.error()!=QFileDevice::NoError){message=file.errorString();emit changed();return false;}
    pending=imported;stagedBaseline.clear();for(auto it=pending.cbegin();it!=pending.cend();++it)stagedBaseline[it.key()]=actual.value(it.key());outcomes.clear();message=QString("Compared file: %1 difference(s), %2 unknown name(s) skipped. No writes sent.").arg(pending.size()).arg(unknown);publish();return true;
}

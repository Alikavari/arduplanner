#include "MavFtp.h"
#include <QtEndian>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QProcess>
#include <QUuid>
#include <QDebug>
#include <algorithm>
#include <cstring>
namespace {
constexpr int Chunk=239, Header=12, Payload=251;
quint32 crcUpdate(quint32 crc,const QByteArray &data){for(unsigned char byte:data){crc^=byte;for(int bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1)?0xedb88320u:0u);}return crc;}
QString errorName(int n,int e){
    switch(n){case 1:return "Failure";case 2:return QString("Filesystem error (errno %1)").arg(e);case 3:return "Invalid data size";case 4:return "Invalid session";case 5:return "No sessions available";case 6:return "End of file";case 7:return "Unsupported operation";case 8:return "File already exists";case 9:return "File protected";case 10:return "File not found";default:return QString("FTP error %1").arg(n);}
}
void sortRows(QVariantList &r){std::sort(r.begin(),r.end(),[](const QVariant &a,const QVariant &b){auto x=a.toMap(),y=b.toMap();if(x.value("directory").toBool()!=y.value("directory").toBool())return x.value("directory").toBool();return QString::localeAwareCompare(x.value("name").toString(),y.value("name").toString())<0;});}
}
MavFtp::MavFtp(QObject *parent):QObject(parent){timeout.setSingleShot(true);connect(&timeout,&QTimer::timeout,this,&MavFtp::onTimeout);auto p=QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);browseLocal(QFileInfo(p).isDir()?p:QDir::homePath());}
QString MavFtp::transfer() const {if(op!=Download&&op!=Upload)return {};double rate=elapsed.isValid()?double(done)*1000.0/qMax<qint64>(1,elapsed.elapsed()):0;return QString("%1 — %2 / %3 bytes — %4 KiB/s").arg(current.name).arg(done).arg(total).arg(rate/1024,0,'f',1);}
void MavFtp::setLink(bool on,bool isArmed){if(connected==on&&armed==isArmed)return;connected=on;armed=isArmed;if(!on){timeout.stop();jobs.clear();resetOperation();copyDir.reset();terminalDone("Disconnected");hadMutation=false;listSummary.clear();remote.clear();directoryLoaded=false;remoteDir="/";text="Disconnected — transfer stopped";emit rowsChanged();}else if(armed&&(op==Upload||op==Mutation||std::any_of(jobs.cbegin(),jobs.cend(),[](const Job &j){return j.kind==Upload||j.kind==Mutation;}))){cancel();text="Vehicle armed — remote changes disabled";}emit changed();}
void MavFtp::resetOperation(){timeout.stop();if(output){output->cancelWriting();output.reset();}editorCopy.reset();input.close();op=Idle;sessionOpen=false;packet.clear();tempRemote.clear();done=total=0;pendingWrite=0;}
bool MavFtp::validName(const QString &s)const{return !s.isEmpty()&&s!="."&&s!=".."&&!s.contains('/')&&!s.contains('\\')&&!s.contains(QChar(u'\0'))&&!s.contains('\t')&&!s.contains('\n')&&!s.contains('\r');}
QString MavFtp::join(const QString &base,const QString &name)const{return base.endsWith('/')?base+name:base+"/"+name;}
QVariantMap MavFtp::entry(const QVariantList &r,const QString &n)const{for(const auto &v:r){auto m=v.toMap();if(m.value("name").toString()==n)return m;}return {};}
bool MavFtp::canStart(bool write){if(!connected||busy()||operationBlocked||(write&&(!writable()||!directoryLoaded))){if(!busy()){text=!connected?"Connect to an autopilot first":operationBlocked?"Wait for setup, parameter or mission operation to finish":!writable()?"Remote changes disabled while armed":"Refresh remote listing first";emit changed();}return false;}return true;}
void MavFtp::request(int code,quint32 offset,const QByteArray &data,int readSize){if(data.size()>Chunk||readSize>Chunk||((code!=Write)&&data.size()>=Chunk)){finish(false,"FTP path or payload too long");return;}packet=QByteArray(Payload,0);auto p=reinterpret_cast<uchar*>(packet.data());seq=quint16(seq+2);expected=quint16(seq+1);qToLittleEndian<quint16>(seq,p);p[2]=sessionOpen?session:0;p[3]=quint8(code);p[4]=quint8(readSize>=0?readSize:data.size());qToLittleEndian<quint32>(offset,p+8);if(!data.isEmpty())std::memcpy(p+Header,data.constData(),size_t(data.size()));requestOp=quint8(code);requestOffset=offset;retries=0;timeout.start(code==Burst?1600:code==Crc?15000:900);if(code==List)qInfo().noquote()<<"[MAVFTP] TX LIST"<<"seq"<<seq<<"offset"<<offset<<"path"<<listDir;
    emit sendPayload(packet);}
void MavFtp::onTimeout(){if(!busy()||!connected)return;if(requestOp==Burst){burstMode=false;seq=quint16(seq+512);readNext();return;}if(retries++<(requestOp==Crc?1:5)){timeout.start(requestOp==Crc?15000:900);
    if(requestOp==List){text=QString("Listing %1 — waiting for offset %2 (attempt %3/6)").arg(listDir).arg(requestOffset).arg(retries+1);qInfo().noquote()<<"[MAVFTP] RETRY LIST"<<"seq"<<seq<<"offset"<<requestOffset<<"attempt"<<retries+1;emit changed();}
    emit sendPayload(packet);return;}if(requestOp==Terminate){finish(false,"Session close not acknowledged; "+finishText);return;}if(requestOp==List){terminate(false,QString("MAVFTP response timeout: offset %1, expected seq %2 (6 attempts)").arg(requestOffset).arg(expected));return;}terminate(false,"FTP response timeout (6 attempts)");}
void MavFtp::browse(const QString &p){if(!canStart())return;QString clean=p.trimmed();if(!clean.startsWith('/')&&!clean.startsWith('@')){text="Use an absolute remote path (/ or @...)";emit changed();return;}clean=QDir::cleanPath(clean);if(clean.toUtf8().size()>=Chunk){text="Remote path too long";emit changed();return;}startList(clean);}
void MavFtp::startList(const QString &p){
    op=Listing;listDir=p;listing.clear();listedNames.clear();listOffset=0;done=total=0;
    if(!terminalListOnly&&p==remoteDir){directoryLoaded=false; /* Keep previous rows visible until the first new page arrives. */}
    text="Listing "+p;emit changed();request(List,0,p.toUtf8());
}
void MavFtp::finishList(){
    if(!pendingFileCommand.isEmpty()){
        const auto command=pendingFileCommand, source=pendingSource, target=pendingTarget;
        pendingFileCommand.clear();pendingSource.clear();pendingTarget.clear();
        terminalListOnly=false;op=Idle;packet.clear();
        const auto name=target.mid(target.lastIndexOf('/')+1);
        if(!entry(listing,name).isEmpty()){text="Destination already exists: "+target;terminalDone(text);emit changed();return;}
        if(!writable()||operationBlocked){text="Remote writes unavailable";terminalDone(text);emit changed();return;}
        performMoveOrCopy(command,source,target);
        if(terminalPending&&!busy())terminalDone(text);
        return;
    }
    sortRows(listing);
    if(terminalListing){
        QStringList lines;for(const auto &v:listing){const auto row=v.toMap();lines.append(row.value("directory").toBool()?row.value("name").toString()+"/":QString("%1  %2 B").arg(row.value("name").toString(),row.value("size").toString()));}
        emit terminalOutput(lines.isEmpty()?QString("(empty)"):lines.join('\n'));
    }
    if(!terminalListOnly){remote=listing;remoteDir=listDir;directoryLoaded=true;emit rowsChanged();}
    op=Idle;packet.clear();text=(listSummary.isEmpty()?QString():listSummary+" — ")+QString("%1 — %2 entries").arg(listDir).arg(listing.size());listSummary.clear();terminalDone(text);emit changed();
}
void MavFtp::up(){if(remoteDir!="/")browse(resolveRemote(".."));}
void MavFtp::browseLocal(const QString &p){if(busy())return;QDir d(p);if(!d.exists()){text="Local folder does not exist";emit changed();return;}localDir=d.absolutePath();local.clear();for(const auto &f:d.entryInfoList(QDir::Dirs|QDir::Files|QDir::Hidden|QDir::NoDotAndDotDot,QDir::DirsFirst|QDir::Name|QDir::IgnoreCase)){local.append(QVariantMap{{"name",f.fileName()},{"directory",f.isDir()},{"size",f.isDir()?QVariant():QVariant(f.size())}});}emit localChanged();emit changed();}
void MavFtp::upLocal(){QDir d(localDir);if(d.cdUp())browseLocal(d.absolutePath());}
void MavFtp::enqueue(const QList<Job> &batch){if(batch.isEmpty()){text="No eligible files selected";emit changed();return;}jobs.clear();for(const auto &j:batch)jobs.enqueue(j);succeeded=failed=0;hadMutation=false;next();}
void MavFtp::download(const QStringList &names){if(!canStart())return;if(!directoryLoaded){text="Complete the remote listing first";emit changed();return;}QList<Job> b;for(const auto &n:names){auto m=entry(remote,n);if(!validName(n)||m.isEmpty()||m.value("directory").toBool())continue;b.append(Job{Download,n,QDir(localDir).filePath(n),join(remoteDir,n)});}enqueue(b);}
// Explicitly choose a text editor, not the file extension's default handler.
// Absolute paths are passed as a single argument; no shell is involved.
bool MavFtp::launchTextEditor(const QString &path){
    const QStringList editors={"gnome-text-editor","gedit","mousepad","xed","kate","kwrite","leafpad"};
    for(const auto &name:editors){
        const auto executable=QStandardPaths::findExecutable(name);
        if(!executable.isEmpty()&&QProcess::startDetached(executable,{path}))return true;
    }
    return false;
}
void MavFtp::openInTextEditor(bool remoteFile,const QString &name){
    if(busy())return;
    const auto row=entry(remoteFile?remote:local,name);
    if(!validName(name)||row.isEmpty()||row.value("directory").toBool()){
        text="Select a single file to open";emit changed();return;
    }
    if(!remoteFile){
        const auto path=QDir(localDir).absoluteFilePath(name);
        if(!QFileInfo(path).isFile()){text="Local file no longer exists";emit changed();return;}
        text=launchTextEditor(path)?"Opened in text editor: "+path:"Cannot launch a text editor. Install gnome-text-editor or gedit.";
        emit changed();return;
    }
    if(!canStart())return;
    if(!directoryLoaded){text="Complete the remote listing first";emit changed();return;}
    const auto cache=QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if(cache.isEmpty()||!QDir().mkpath(cache)){
        text="Cannot create text editor cache";emit changed();return;
    }
    editorCopy=std::make_unique<QTemporaryDir>(QDir(cache).filePath("mavftp-open-XXXXXX"));
    if(!editorCopy->isValid()){
        editorCopy.reset();text="Cannot create a private local copy";emit changed();return;
    }
    Job job{Download,name,QDir(editorCopy->path()).filePath(name),join(remoteDir,name)};
    job.openInEditor=true;
    enqueue({job});
}
void MavFtp::upload(const QStringList &names){
    if(!canStart(true))return;QList<Job>b;QSet<QString> seen;
    for(const auto &n:names){auto m=entry(local,n);if(!validName(n)||m.isEmpty()||m.value("directory").toBool()||seen.contains(n))continue;seen.insert(n);b.append(Job{Upload,n,QDir(localDir).filePath(n),join(remoteDir,n)});}enqueue(b);
}
void MavFtp::remove(const QStringList &names){if(!canStart(true))return;QList<Job>b;for(const auto &n:names){auto m=entry(remote,n);if(!validName(n)||m.isEmpty())continue;auto p=join(remoteDir,n);b.append(Job{Mutation,n,{},p,m.value("directory").toBool()?Rmdir:Remove,p.toUtf8()});}enqueue(b);}
void MavFtp::renameEntry(const QString &n,const QString &newName){if(!canStart(true))return;if(!validName(n)||!validName(newName)||entry(remote,n).isEmpty()||!entry(remote,newName).isEmpty()){text="Invalid name or destination already exists";emit changed();return;}auto from=join(remoteDir,n),to=join(remoteDir,newName);enqueue({Job{Mutation,n,{},from,Rename,from.toUtf8()+QByteArray(1,'\0')+to.toUtf8()}});}
void MavFtp::makeDirectory(const QString &n){if(!canStart(true))return;if(!validName(n)||!entry(remote,n).isEmpty()){text="Invalid or existing folder name";emit changed();return;}auto p=join(remoteDir,n);enqueue({Job{Mutation,n,{},p,Mkdir,p.toUtf8()}});}
void MavFtp::next(){if(jobs.isEmpty()){copyDir.reset();op=Idle;const QString summary=QString("%1 succeeded, %2 failed").arg(succeeded).arg(failed);text=summary+" — "+finishText;terminalDone(text);emit changed();browseLocal(localDir);if(hadMutation){hadMutation=false;listSummary=text;remote.clear();directoryLoaded=false;emit rowsChanged();startList(remoteDir);}return;}current=jobs.dequeue();op=current.kind;total=done=0;fileCrc=0;sessionOpen=false;burstMode=true;elapsed.restart();text=(current.openInEditor?"Downloading editor copy: ":"Working: ")+current.name;emit changed();if((op==Upload||op==Mutation)&&!writable()){finish(false,"Remote changes disabled");return;}if(op==Download){if(QFileInfo::exists(current.localFile)||QFileInfo(current.localFile).isSymLink()){finish(false,"Local destination exists: "+current.name);return;}output=std::make_unique<QSaveFile>(current.localFile);output->setDirectWriteFallback(false);if(!output->open(QIODevice::WriteOnly)){finish(false,output->errorString());return;}request(Open,0,current.remoteFile.toUtf8());}else if(op==Upload){if(current.remoteFile==join(remoteDir,current.name)&&!entry(remote,current.name).isEmpty()){finish(false,"Remote destination exists: "+current.name);return;}input.setFileName(current.localFile);if(!input.open(QIODevice::ReadOnly)||input.size()<0||quint64(input.size())>UINT32_MAX){finish(false,"Cannot open local file or file exceeds 4 GiB limit");return;}total=quint64(input.size());tempRemote=join(current.remoteFile.left(current.remoteFile.lastIndexOf('/')+1),".ap-upload-"+QUuid::createUuid().toString(QUuid::Id128).left(12)+".part");if(tempRemote.toUtf8().size()+1+current.remoteFile.toUtf8().size()>=Chunk){finish(false,"Upload destination path too long");return;}hadMutation=true;request(Create,0,tempRemote.toUtf8());}else{hadMutation=true;request(current.command,0,current.argument);}}
void MavFtp::finish(bool ok,const QString &s){const auto previous=op;const QString partial=(!ok&&previous==Upload&&!tempRemote.isEmpty())?"; temporary remote file may remain: "+tempRemote:QString();QString result=s+partial;
    // Only launch once the complete local file has been committed and the FTP
    // session has closed successfully. Never open a partial or cancelled file.
    if(ok&&previous==Download&&current.openInEditor){
        if(editorCopy&&QFileInfo(current.localFile).isFile()&&launchTextEditor(current.localFile)){
            // External editors can outlive ArduPlanner. Keep their local copy
            // (including any edits) in the cache rather than deleting it on exit.
            editorCopy->setAutoRemove(false);
            result="Opened local copy in text editor (remote unchanged): "+current.localFile;
        }else{
            ok=false;
            result="Cannot launch a text editor. Install gnome-text-editor or gedit.";
        }
    }
    if(previous==Download&&current.copySource&&!ok)jobs.clear();
    resetOperation();finishText=result;if(previous==Listing){text=(listSummary.isEmpty()?QString():listSummary+" — ")+QString("Listing incomplete (%1 entries): ").arg(listing.size())+s;listSummary.clear();terminalDone(text);emit changed();return;}if(ok)++succeeded;else ++failed;text=finishText;emit changed();if(jobs.isEmpty())next();else QTimer::singleShot(0,this,[this]{if(connected&&op==Idle&&!jobs.isEmpty())next();});}
void MavFtp::terminate(bool ok,const QString &s){if(!sessionOpen){finish(ok,s);return;}closingSuccess=ok;finishText=s;request(Terminate);}
void MavFtp::readNext(){if(done>UINT32_MAX){terminate(false,"File exceeds MAVFTP offset limit");return;}request(burstMode?Burst:Read,quint32(done),{},Chunk);}
void MavFtp::writeNext(){if(done==total){terminate(true,"Upload data sent");return;}const auto bytes=input.read(qMin<quint64>(Chunk,total-done));if(bytes.isEmpty()){terminate(false,"Local read failed");return;}fileCrc=crcUpdate(fileCrc,bytes);pendingWrite=bytes.size();request(Write,quint32(done),bytes);}
void MavFtp::finishDownload(){if(done!=total){terminate(false,"Unexpected EOF: file size mismatch");return;}terminate(true,"Downloaded "+current.name);}
void MavFtp::resetSessions(){if(!canStart())return;if(!writable()){text="Disarm before resetting FTP sessions";emit changed();return;}enqueue({Job{Mutation,"Reset FTP sessions",{},{},Reset,{}}});}
void MavFtp::cancel(){if(!busy()&&jobs.isEmpty())return;jobs.clear();const auto tmp=tempRemote;const bool list=op==Listing; if(sessionOpen&&connected){ // send best-effort close, discard any late reply
 request(Terminate);}
 resetOperation();copyDir.reset();listSummary.clear();text=list?"Listing cancelled":"Cancelled — partial local file discarded";if(!tmp.isEmpty())text+="; remote temporary file may remain: "+tmp; if(hadMutation){remote.clear();directoryLoaded=false;hadMutation=false;emit rowsChanged();}terminalDone(text);emit changed();}
void MavFtp::accept(const QByteArray &b){if(!busy()||b.size()!=Payload||packet.isEmpty())return;auto p=reinterpret_cast<const uchar*>(b.constData());const quint16 rx=qFromLittleEndian<quint16>(p);const int s=p[2],code=p[3],size=p[4],req=p[5];const quint32 offset=qFromLittleEndian<quint32>(p+8);if(requestOp==List)qInfo().noquote()<<"[MAVFTP] RX"<<"seq"<<rx<<"expected"<<expected<<"opcode"<<code<<"request"<<req<<"offset"<<offset<<"size"<<size<<"session"<<s;
 if(size>Chunk||req!=requestOp||(code!=Ack&&code!=Nak)){if(requestOp==List)qInfo()<<"[MAVFTP] ignored: opcode or size mismatch";return;}
 if(sessionOpen&&s!=session){if(requestOp==List)qInfo()<<"[MAVFTP] ignored: session mismatch";return;}
 if(requestOp!=Burst&&rx!=expected){if(requestOp==List)qInfo()<<"[MAVFTP] ignored: sequence mismatch";return;} // ArduPilot replies request sequence + 1
 if(requestOp==Burst){const quint16 delta=quint16(rx-expected);if(delta>=32768)return; // old duplicate
 if(offset!=done&&code==Ack){if(offset<done)return;timeout.stop();burstMode=false;seq=quint16(rx+512);readNext();return;}if(code==Ack||code==Nak){seq=rx;expected=quint16(rx+1);}}
 timeout.stop();const QByteArray data=b.mid(Header,size);
 if(code==Nak){const int err=size?int(p[Header]):0;const QString reason=errorName(err,size>1?p[Header+1]:0);if(requestOp==List&&err==6){finishList();return;}if((requestOp==Read||requestOp==Burst)&&err==6){finishDownload();return;}if(requestOp==Burst&&err==7){burstMode=false;readNext();return;}if(requestOp==Terminate){sessionOpen=false;finish(false,"Close failed: "+reason+" — "+finishText);return;}terminate(false,reason);return;}
 switch(requestOp){case List:{
    if(offset!=listOffset){finish(false,"Unexpected directory offset");return;}
    if(data.isEmpty()){finishList();return;}
    // Count wire entries, including S (skip) and duplicate names, not visible rows.
    // A missing terminator is malformed, not a successful end of directory.
    if(!data.endsWith('\0')){finish(false,"Unterminated directory entry");return;}
    auto entries=data.split('\0');entries.removeLast();
    int advanced=0;
    for(auto e:entries){
        if(e.isEmpty())continue; // ignore padding, never advance for it
        ++advanced;const char t=e.at(0);if(t!='D'&&t!='F'&&t!='S'){finish(false,"Unknown directory entry type");return;}if(t=='S')continue;
        e.remove(0,1);auto parts=e.split('\t');QString n=QString::fromUtf8(parts.value(0));
        if(!validName(n)||listedNames.contains(n))continue;
        listedNames.insert(n);bool ok=false;qulonglong len=parts.value(1).toULongLong(&ok);
        listing.append(QVariantMap{{"name",n},{"directory",t=='D'},{"size",t=='F'&&ok?QVariant::fromValue(len):QVariant()}});
    }
    if(!advanced||quint64(listOffset)+advanced>UINT32_MAX){finish(false,"Directory pagination made no progress");return;}
    listOffset+=quint32(advanced);
    text=QString("Listing %1 — %2 entries received (offset %3)").arg(listDir).arg(listing.size()).arg(listOffset);
    if(!terminalListOnly&&listDir==remoteDir){remote=listing;emit rowsChanged();}emit changed();
    request(List,listOffset,listDir.toUtf8());break;}
 case Open: if(size<4){finish(false,"Invalid open-file response");return;}session=quint8(s);sessionOpen=true;total=qFromLittleEndian<quint32>(p+Header);emit changed();readNext();break;
 case Read:case Burst:{if(offset!=done||size==0){terminate(false,"Invalid read offset or empty data");return;}if(done>total||quint64(size)>total-done){terminate(false,"Read exceeds advertised file size");return;}if(!output||output->write(data)!=size){terminate(false,"Local disk write failed");return;}done+=quint64(size);emit changed();if(requestOp==Burst&&!p[6]){timeout.start(1600);return;}readNext();break;}
 case Create:session=quint8(s);sessionOpen=true;writeNext();break;
 case Write:if(offset!=requestOffset){terminate(false,"Invalid write acknowledgement offset");return;}done+=quint64(pendingWrite);emit changed();writeNext();break;
 case Terminate:sessionOpen=false;
    if(op==Upload&&closingSuccess){if(!writable()){finish(false,"Vehicle armed before publishing file");return;}request(Crc,0,tempRemote.toUtf8());return;}
    if(op==Download&&closingSuccess){
        if(QFileInfo::exists(current.localFile)||QFileInfo(current.localFile).isSymLink()){finish(false,"Local destination appeared during transfer");return;}
        if(!output||!output->commit()){finish(false,"Unable to save local file");return;}
        output.reset();
    }
    finish(closingSuccess,finishText);break;
 case Crc: if(op!=Upload||size!=4||qFromLittleEndian<quint32>(p+Header)!=fileCrc){finish(false,"Upload CRC32 mismatch or invalid reply");return;}if(!writable()){finish(false,"Vehicle armed before publishing file");return;}request(Rename,0,tempRemote.toUtf8()+QByteArray(1,'\0')+current.remoteFile.toUtf8());break;
 case Rename: if(op==Upload){tempRemote.clear();finish(true,"Uploaded (CRC32 verified) "+current.name);}else finish(true,"Renamed "+current.name);break;
 case Reset:case Remove:case Rmdir:case Mkdir:finish(true,"Completed "+current.name);break;
 default:finish(false,"Unexpected FTP reply");break;}
}

void MavFtp::uploadUrls(const QList<QUrl> &urls){
    if(!canStart(true))return;
    QList<Job> batch;QSet<QString> names;
    for(const auto &url:urls){
        if(!url.isLocalFile()){text="Only local files can be dropped";emit changed();return;}
        QFileInfo f(url.toLocalFile());const auto name=f.fileName();
        if(!f.isFile()||!validName(name)||names.contains(name)||!entry(remote,name).isEmpty()){
            text="Drop rejected: folder, invalid or existing destination: "+name;emit changed();return;
        }
        names.insert(name);batch.append(Job{Upload,name,f.absoluteFilePath(),join(remoteDir,name)});
    }
    enqueue(batch);
}
QString MavFtp::resolveRemote(const QString &path) const{
    QString full=path.startsWith('/')||path.startsWith('@')?path:join(remoteDir,path);
    QStringList parts;
    for(const auto &part:full.split('/',Qt::SkipEmptyParts)){
        if(part==".")continue;
        if(part==".."){if(!parts.isEmpty())parts.removeLast();continue;}
        parts.append(part);
    }
    return parts.isEmpty()?QString("/"):(parts.first().startsWith('@')?QString():QString("/"))+parts.join('/');
}
void MavFtp::terminalDone(const QString &message){
    if(terminalPending)emit terminalOutput(message);
    terminalPending=terminalListing=terminalListOnly=false;pendingFileCommand.clear();pendingSource.clear();pendingTarget.clear();
}
void MavFtp::copyEntry(const QString &from,const QString &target){
    copyDir=std::make_unique<QTemporaryDir>();
    if(!copyDir->isValid()){copyDir.reset();text="Cannot create temporary copy";emit changed();return;}
    auto path=copyDir->filePath("copy.bin");
    Job read{Download,from,path,join(remoteDir,from)};read.copySource=true;
    enqueue({read,Job{Upload,target.mid(target.lastIndexOf('/')+1),path,target}});
}
void MavFtp::performMoveOrCopy(const QString &command,const QString &from,const QString &target){
    if(command=="cp"){copyEntry(from,target);return;}
    const auto source=join(remoteDir,from);
    enqueue({Job{Mutation,from,{},source,Rename,source.toUtf8()+QByteArray(1,'\0')+target.toUtf8()}});
}
void MavFtp::moveOrCopy(const QString &command,const QString &from,const QString &to){
    if(!canStart(true))return;
    const auto row=entry(remote,from);
    if(!validName(from)||row.isEmpty()||(command=="cp"&&row.value("directory").toBool())){
        text="Source must be an existing "+QString(command=="cp"?"file":"entry")+" in the current directory";emit changed();return;
    }
    if(to.isEmpty()||to.endsWith('/')||to.endsWith("/..")||to.endsWith("/.")||to=="."||to==".."){
        text="Specify the full destination filename, not just a directory";emit changed();return;
    }
    const auto target=resolveRemote(to);const int slash=target.lastIndexOf('/');
    const auto name=target.mid(slash+1);
    const auto parent=slash==0?QString("/"):target.left(slash);
    if(slash<0||!validName(name)||target.contains(QChar(u'\0'))||target.toUtf8().size()>=Chunk){text="Invalid destination";emit changed();return;}
    if(parent==remoteDir){
        if(!entry(remote,name).isEmpty()){text="Destination already exists";emit changed();return;}
        performMoveOrCopy(command,from,target);return;
    }
    // Read the destination directory before mutating it. Do not change cwd.
    pendingFileCommand=command;pendingSource=from;pendingTarget=target;
    terminalListOnly=true;startList(parent);
}
void MavFtp::terminalCommand(const QString &line){
    // Shell-like quoting only. No subprocess, glob expansion or OS command execution.
    QStringList args;QString word;QChar quote;bool escaped=false,started=false;
    for(QChar ch:line){
        if(escaped){word+=ch;escaped=false;started=true;continue;}
        if(ch=='\\'&&quote!='\''){escaped=true;started=true;continue;}
        if(!quote.isNull()){if(ch==quote)quote=QChar();else word+=ch;continue;}
        if(ch=='"'||ch=='\''){quote=ch;started=true;continue;}
        if(ch.isSpace()){if(started){args.append(word);word.clear();started=false;}continue;}
        word+=ch;started=true;
    }
    if(escaped||!quote.isNull()){emit terminalOutput("Unclosed quote or escape");return;}
    if(started)args.append(word);if(args.isEmpty())return;
    const auto cmd=args.takeFirst().toLower();
    auto out=[this](const QString &s){emit terminalOutput(s);};
    if(cmd=="help"||cmd=="?"){out("ls [path], cd [path], pwd, refresh, mkdir NAME, rm NAME..., rmdir NAME, mv OLD NEW, cp FILE NEW, get FILE..., put FILE..., lcd PATH, lpwd, lls, stat NAME, cancel, clear, help\nUse quotes for spaces. rm/rmdir/mkdir use names in the current remote directory. mv/cp accept a destination path including the new filename. No recursive operations or overwrite.");return;}
    if(cmd=="pwd"&&args.isEmpty()){out(remoteDir);return;}
    if(cmd=="lpwd"&&args.isEmpty()){out(localDir);return;}
    if(cmd=="cancel"&&args.isEmpty()){cancel();return;}
    if(busy()){
        // The page starts an automatic listing. Attach ls to it rather than
        // launching a second transfer or leaving the command without output.
        if(cmd=="ls"&&args.size()<=1&&op==Listing&&!terminalListOnly&&pendingFileCommand.isEmpty()&&resolveRemote(args.isEmpty()?remoteDir:args.first())==listDir){
            terminalPending=terminalListing=true;out("Waiting for active listing: "+listDir);return;
        }
        out("FTP busy: "+text+" — use cancel to stop");return;
    }
    if(cmd=="lls"&&args.isEmpty()){QStringList lines;for(const auto &v:local){auto m=v.toMap();lines.append(m.value("name").toString()+(m.value("directory").toBool()?"/":""));}out(lines.join('\n'));return;}
    if(cmd=="lcd"&&args.size()==1){auto path=QDir(localDir).absoluteFilePath(args.first());if(!QFileInfo(path).isDir()){out("Local directory not found");return;}browseLocal(path);out(localDir);return;}
    if(cmd=="stat"&&args.size()==1){auto m=entry(remote,args.first());if(!directoryLoaded||m.isEmpty()){out("Entry not found in complete listing");return;}out(m.value("name").toString()+(m.value("directory").toBool()?" (directory)":" — "+m.value("size").toString()+" bytes"));return;}
    if(!connected||operationBlocked){out("Connect and wait for other vehicle operations to finish");return;}
    terminalPending=true;
    if((cmd=="ls"||cmd=="cd")&&args.size()<=1){
        auto path=resolveRemote(args.isEmpty()?(cmd=="cd"?QString("/"):remoteDir):args.first());
        if(path.contains(QChar(u'\0'))||path.toUtf8().size()>=Chunk){terminalDone("Invalid remote path");return;}
        terminalListing=cmd=="ls";terminalListOnly=terminalListing&&path!=remoteDir;
        out("Listing "+path+" ...");startList(path);return;
    }
    if(cmd=="refresh"&&args.isEmpty()){refresh();if(terminalPending&&!busy())terminalDone(text);return;}
    if(cmd=="get"&&!args.isEmpty())download(args);
    else if(cmd=="put"&&!args.isEmpty())upload(args);
    else if(cmd=="mkdir"&&args.size()==1)makeDirectory(args.first());
    else if((cmd=="rm"||cmd=="rmdir")&&!args.isEmpty()){
        for(const auto &name:args){auto row=entry(remote,name);if(!validName(name)||row.isEmpty()||row.value("directory").toBool()!=(cmd=="rmdir")){terminalDone("Invalid entry/type: "+name);return;}}
        remove(args);
    }else if((cmd=="mv"||cmd=="cp")&&args.size()==2)moveOrCopy(cmd,args[0],args[1]);
    else {terminalDone("Unknown command or invalid arguments; type help");return;}
    if(terminalPending&&!busy())terminalDone(text);
}

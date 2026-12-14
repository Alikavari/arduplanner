#include "MavFtp.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QtEndian>
#include <QTimer>
#include <QEventLoop>
#include <QDebug>
#include <cstring>
namespace {
QByteArray reply(const QByteArray &q,int code,const QByteArray &data={},quint32 offset=0,int seqDelta=1,bool end=true){QByteArray b(251,0);auto p=reinterpret_cast<uchar*>(b.data());auto r=reinterpret_cast<const uchar*>(q.constData());qToLittleEndian<quint16>(quint16(qFromLittleEndian<quint16>(r)+seqDelta),p);p[2]=r[2];p[3]=code;p[4]=data.size();p[5]=r[3];p[6]=end?1:0;qToLittleEndian<quint32>(offset,p+8);memcpy(p+12,data.constData(),size_t(data.size()));return b;}
QByteArray u32(quint32 n){QByteArray b(4,0);qToLittleEndian<quint32>(n,reinterpret_cast<uchar*>(b.data()));return b;}
quint32 crc(QByteArray data){quint32 c=0;for(unsigned char v:data){c^=v;for(int i=0;i<8;i++)c=(c>>1)^((c&1)?0xedb88320u:0u);}return c;}
}
// Regression: never publish a file that exceeds the advertised size, or
// whose close request fails. Also verify the backend operation interlock.
static bool downloadGuards(){
    QTemporaryDir dir;
    if(!dir.isValid())return false;
    MavFtp ftp; ftp.browseLocal(dir.path()); ftp.setLink(true);
    int scenario=0, sent=0;
    QObject::connect(&ftp,&MavFtp::sendPayload,&ftp,[&](const QByteArray &q){
        ++sent;
        const auto *p=reinterpret_cast<const uchar*>(q.constData());
        const auto off=qFromLittleEndian<quint32>(p+8);
        switch(p[3]){
        case 3: if(off==0)ftp.accept(reply(q,128,QByteArray("Ftest.bin\t3")+char(0),off));
                else ftp.accept(reply(q,129,QByteArray(1,6),off)); break;
        case 4: ftp.accept(reply(q,128,u32(3)));break;
        case 15: if(off==0)ftp.accept(reply(q,128,scenario==0?QByteArray("abcd"):QByteArray("abc"),off));
                 else ftp.accept(reply(q,129,QByteArray(1,6),off));break;
        case 1: if(scenario==1)ftp.accept(reply(q,129,QByteArray(1,1)));
                else ftp.accept(reply(q,128));break;
        }
    });
    ftp.setBlocked(true);ftp.refresh();
    if(sent||ftp.busy())return false;
    ftp.setBlocked(false);ftp.refresh();
    if(ftp.remoteRows().size()!=1||ftp.busy())return false;
    const auto path=dir.filePath("test.bin");
    ftp.download({"test.bin"});
    if(ftp.busy()||QFileInfo::exists(path)||!ftp.status().contains("exceeds advertised"))return false;
    scenario=1;ftp.download({"test.bin"});
    if(ftp.busy()||QFileInfo::exists(path)||!ftp.status().contains("Close failed"))return false;
    scenario=2;ftp.download({"test.bin"});
    QFile file(path);return !ftp.busy()&&file.open(QIODevice::ReadOnly)&&file.readAll()=="abc";
}
// ArduPilot 4.6 inserts an extra NUL after directory records. It is padding,
// not a directory entry. Count S records, but never padding or visible rows.
static bool listingAndTerminal(){
    QTemporaryDir local;if(!local.isValid())return false;
    MavFtp ftp;ftp.browseLocal(local.path());ftp.setLink(true);
    QStringList output;QObject::connect(&ftp,&MavFtp::terminalOutput,&ftp,[&](const QString &line){output.append(line);});
    int requests=0,writes=0;bool invalidOffset=false,malformed=false;QByteArray written,renamed;
    QObject::connect(&ftp,&MavFtp::sendPayload,&ftp,[&](const QByteArray &q){
        const auto *p=reinterpret_cast<const uchar*>(q.constData());const auto off=qFromLittleEndian<quint32>(p+8);
        const QByteArray path=q.mid(12,p[4]);
        switch(p[3]){
        case 3:{
            ++requests;
            if(path=="/missing"){ftp.accept(reply(q,129,QByteArray(1,10),off));return;}
            if(path=="/other"){
                if(off==0)ftp.accept(reply(q,128,QByteArray("Fexisting.txt\t3")+QByteArray(2,'\0'),off));
                else if(off==1)ftp.accept(reply(q,129,QByteArray(1,6),off));
                else invalidOffset=true;
                return;
            }
            if(path!="/"||off%10!=0){invalidOffset=true;return;}
            if(off==100){ftp.accept(reply(q,129,QByteArray(1,6),off));return;}
            if(off>100){invalidOffset=true;return;}
            if(malformed&&off==10){ftp.accept(reply(q,128,"Fbad",off));return;}
            QByteArray page;
            for(unsigned n=off;n<off+10;++n){
                if(n==2)page+="S";else page+="Ffile"+QByteArray::number(n)+".txt\t3";
                page+=QByteArray(2,'\0');
            }
            ftp.accept(reply(q,128,page,off));break;}
        case 4:ftp.accept(reply(q,128,u32(3)));break;
        case 15:if(off==0)ftp.accept(reply(q,128,"abc",off));else ftp.accept(reply(q,129,QByteArray(1,6),off));break;
        case 1:ftp.accept(reply(q,128));break;
        case 6:++writes;written.clear();ftp.accept(reply(q,128));break;
        case 7:written+=path;ftp.accept(reply(q,128,{},off));break;
        case 14:ftp.accept(reply(q,128,u32(crc(written))));break;
        case 13:renamed=path;ftp.accept(reply(q,128));break;
        default:invalidOffset=true;break;
        }
    });
    ftp.terminalCommand("ls");
    if(invalidOffset||ftp.busy()||!ftp.listingComplete()||ftp.remoteRows().size()!=99||requests!=11||!output.join('\n').contains("file99.txt"))return false;
    ftp.terminalCommand("ls /other");if(ftp.remotePath()!="/"||ftp.remoteRows().size()!=99||!output.join('\n').contains("existing.txt"))return false;
    ftp.terminalCommand("cd /missing");if(ftp.remotePath()!="/"||!ftp.listingComplete())return false;
    malformed=true;ftp.refresh();if(ftp.listingComplete()||ftp.busy()||ftp.remoteRows().size()!=9||!ftp.status().contains("incomplete"))return false;
    malformed=false;ftp.refresh();if(!ftp.listingComplete())return false;
    ftp.terminalCommand("cp file0.txt /other/existing.txt");if(writes||ftp.busy())return false;
    ftp.terminalCommand("cp file0.txt '/other/copy name.txt'");
    QCoreApplication::processEvents();
    if(ftp.busy()||writes!=1||written!="abc"||!renamed.endsWith(QByteArray(1,'\0')+"/other/copy name.txt"))return false;
    ftp.terminalCommand("mv file1.txt /other/moved.txt");if(ftp.busy()||renamed!=QByteArray("/file1.txt")+char(0)+"/other/moved.txt")return false;
    QTemporaryDir external;if(!external.isValid())return false;
    QFile dropped(external.filePath("drop.txt"));if(!dropped.open(QIODevice::WriteOnly)||dropped.write("xyz")!=3)return false;dropped.close();
    ftp.uploadUrls({QUrl::fromLocalFile(dropped.fileName())});if(ftp.busy()||writes!=2||written!="xyz"||!renamed.endsWith(QByteArray(1,'\0')+"/drop.txt"))return false;
    ftp.setLink(true,true);ftp.terminalCommand("cp file0.txt blocked.txt");ftp.uploadUrls({QUrl::fromLocalFile(dropped.fileName())});if(ftp.busy()||writes!=2)return false;
    return !invalidOffset;
}
// Simulate an automatic page refresh followed by ls while the first reply
// is pending. Check retry bytes and that a stale ACK cannot complete it.
static bool activeListingRegression(){
    MavFtp ftp;ftp.setLink(true);QList<QByteArray> requests;QStringList output;
    QObject::connect(&ftp,&MavFtp::sendPayload,&ftp,[&](const QByteArray &q){requests.append(q);});
    QObject::connect(&ftp,&MavFtp::terminalOutput,&ftp,[&](const QString &line){output.append(line);});
    ftp.refresh();if(requests.size()!=1||!ftp.busy())return false;
    const auto first=requests.first();
    if(first.size()!=251||first.at(3)!=3||first.at(4)!=1||first.at(12)!='/')return false;
    ftp.terminalCommand("ls");if(requests.size()!=1||!output.join('\n').contains("Waiting for active listing"))return false;
    ftp.accept(reply(first,128,QByteArray("Fstale.bin\t2")+char(0),0,3));
    if(requests.size()!=1||!ftp.busy())return false;
    QEventLoop loop;QTimer::singleShot(1200,&loop,&QEventLoop::quit);loop.exec();
    if(requests.size()!=2||requests.last()!=first)return false;
    ftp.accept(reply(first,128,QByteArray("Ftest.bin\t3")+QByteArray(2,'\0')));
    if(requests.size()!=3||qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(requests.last().constData())+8)!=1)return false;
    ftp.accept(reply(requests.last(),129,QByteArray(1,6),1));
    return !ftp.busy()&&ftp.listingComplete()&&ftp.remoteRows().size()==1&&output.join('\n').contains("test.bin");
}
int main(int argc,char **argv){QCoreApplication app(argc,argv);if(!activeListingRegression()){qCritical()<<"Active listing regression failed";return 1;}if(!listingAndTerminal()){qCritical()<<"Listing/terminal regression failed";return 1;}if(!downloadGuards()){qCritical()<<"Download guards regression failed";return 1;}QTemporaryDir dir;if(!dir.isValid())return 1;// Use a harmless mock editor, so the protocol test never launches a GUI.
 QCoreApplication::setApplicationName("ArduPlannerMavFtpSmoke");
 qputenv("XDG_CACHE_HOME",dir.filePath("cache").toUtf8());
 QDir().mkpath(dir.filePath("bin"));
 const QString editorPath=dir.filePath("bin/gnome-text-editor");
 const QString marker=dir.filePath("editor-opened");
 QFile editor(editorPath);
 if(!editor.open(QIODevice::WriteOnly)||editor.write("#!/bin/sh\nprintf '%s' \"$1\" > \"$ARDUPLANNER_TEST_EDITOR_MARKER.tmp\" && mv -- \"$ARDUPLANNER_TEST_EDITOR_MARKER.tmp\" \"$ARDUPLANNER_TEST_EDITOR_MARKER\"\n")<0)return 1;
 editor.close();
 if(!editor.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner))return 1;
 qputenv("PATH",dir.filePath("bin").toUtf8()+":"+qgetenv("PATH"));
 qputenv("ARDUPLANNER_TEST_EDITOR_MARKER",marker.toUtf8());
 MavFtp ftp;ftp.browseLocal(dir.path());ftp.setLink(true);int phase=0,readRequests=0,listRequests=0;bool lost=false;QByteArray firstRead;QByteArray uploaded;const QByteArray content("0123456789");
 auto fail=[&](QString why){qCritical()<<why<<ftp.status();app.exit(1);};
 QObject::connect(&ftp,&MavFtp::sendPayload,&app,[&](QByteArray q){auto p=reinterpret_cast<const uchar*>(q.constData());int op=p[3];quint32 offset=qFromLittleEndian<quint32>(p+8);auto deliver=[&](QByteArray b){QTimer::singleShot(0,&app,[&,b]{ftp.accept(b);});};
 if(op==3){++listRequests;if(offset==0){QByteArray d=QByteArray("DLOGS",5)+char(0)+QByteArray("Fflight.BIN\t10")+char(0)+"S"+char(0);deliver(reply(q,128,d,offset));}else if(offset==3)deliver(reply(q,129,QByteArray(1,6),offset));else fail("incorrect directory pagination");}
 else if(op==4)deliver(reply(q,128,u32(content.size())));
 else if(op==15){deliver(reply(q,128,content.left(3),0,1,false));deliver(reply(q,128,content.mid(6),6,3,true));} // missing burst chunk
 else if(op==5){++readRequests;if(!lost){lost=true;firstRead=q;return;}if(phase==1 && offset==3 && q!=firstRead){fail("retry did not preserve request bytes");return;}if(offset==3)deliver(reply(q,128,content.mid(3),offset));else if(offset==10)deliver(reply(q,129,QByteArray(1,6),offset));else fail("incorrect read offset");}
 else if(op==1)deliver(reply(q,128));
 else if(op==6){uploaded.clear();deliver(reply(q,128));}
 else if(op==7){if(offset!=quint32(uploaded.size())){fail("write offset");return;}uploaded+=q.mid(12,p[4]);deliver(reply(q,128,{},offset));}
 else if(op==14)deliver(reply(q,128,u32(crc(uploaded))));
 else if(op==13)deliver(reply(q,128));
 else fail("unexpected FTP opcode");
 });
 QTimer watcher;watcher.setInterval(30);QObject::connect(&watcher,&QTimer::timeout,&app,[&]{if(ftp.busy())return;if(phase==0){if(ftp.remoteRows().size()!=2||listRequests!=2){fail("directory listing failed");return;}phase=1;ftp.download({"flight.BIN"});}else if(phase==1){QFile f(dir.filePath("flight.BIN"));if(!f.open(QIODevice::ReadOnly)||f.readAll()!=content||readRequests!=3){fail("download failed");return;}QFile local(dir.filePath("upload.txt"));if(!local.open(QIODevice::WriteOnly)||local.write("abc",3)!=3){fail("local file setup failed");return;}local.close();ftp.browseLocal(dir.path());ftp.setLink(true,true);ftp.upload({"upload.txt"});if(ftp.busy()){fail("armed upload not blocked");return;}ftp.setLink(true,false);phase=2;ftp.upload({"upload.txt"});}else if(phase==2){if(uploaded!="abc"||!ftp.status().contains("CRC32 verified")){fail("upload verification failed");return;}phase=3;ftp.openInTextEditor(false,"upload.txt");
 }else if(phase==3){
    QFile opened(marker);if(!opened.open(QIODevice::ReadOnly))return;
    if(opened.readAll()!=dir.filePath("upload.txt").toUtf8()){fail("local editor path incorrect");return;}opened.close();QFile::remove(marker);
    phase=4;ftp.openInTextEditor(true,"flight.BIN");
 }else if(phase==4){
    QFile opened(marker);if(!opened.open(QIODevice::ReadOnly))return;
    const QString path=QString::fromUtf8(opened.readAll());
    QFile copy(path);if(path==dir.filePath("flight.BIN")||!path.startsWith(dir.filePath("cache/") )||!copy.open(QIODevice::ReadOnly)||copy.readAll()!=content){fail("remote editor copy incorrect");return;}
    if(!ftp.status().contains("remote unchanged")){fail("editor status missing");return;}
    ftp.setLink(false);if(!ftp.remoteRows().isEmpty()){fail("stale rows after disconnect");return;}app.exit(0);}});watcher.start();QTimer::singleShot(10000,&app,[&]{fail("test timed out");});ftp.refresh();return app.exec();}

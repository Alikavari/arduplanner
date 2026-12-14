#pragma once
#include <QObject>
#include <QDir>
#include <QVariantList>
#include <QVariantMap>
#include <QTimer>
#include <QStringList>
#include <QFileInfo>
#include <algorithm>
#include <array>
#ifdef Q_OS_LINUX
#include <linux/joystick.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <cerrno>
#endif

// Local-only joystick diagnostics. No vehicle reference or RC override path.
class JoystickCapture : public QObject {
    Q_OBJECT
    Q_PROPERTY(QStringList devices READ devices NOTIFY changed)
    Q_PROPERTY(QVariantList axes READ axes NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool opened READ opened NOTIFY changed)
    Q_PROPERTY(bool capturing READ capturing NOTIFY changed)
public:
    explicit JoystickCapture(QObject *parent=nullptr):QObject(parent){timer.setInterval(40);connect(&timer,&QTimer::timeout,this,&JoystickCapture::poll);}
    ~JoystickCapture() override { closeDevice(); }
    QStringList devices() const {return paths;}
    QString status() const {return note;}
    bool opened() const {return fd>=0;}
    bool capturing() const {return collecting;}
    QVariantList axes() const {QVariantList result;for(int i=0;i<axisCount;i++) result.append(QVariantMap{{"axis",i+1},{"value",current[i]},{"min",lo[i]},{"max",hi[i]},{"center",center[i]},{"measured",seen[i]},{"valid",seen[i]&&hi[i]-lo[i]>=16000&&center[i]>=lo[i]&&center[i]<=hi[i]}});return result;}
    Q_INVOKABLE void scan(){paths.clear();
#ifdef Q_OS_LINUX
        const QDir d("/dev/input"); for(const auto &n:d.entryList({"js*"},QDir::System|QDir::Files,QDir::Name)) if(n.size()>2 && std::all_of(n.begin()+2,n.end(),[](QChar c){return c.isDigit();})) paths<<d.absoluteFilePath(n);
#endif
        if(!opened())note=paths.isEmpty()?"No Linux joystick devices found. Check kernel joydev support and permissions.":"Select a local input device.";emit changed();}
    Q_INVOKABLE void openDevice(const QString &path){closeDevice();
#ifdef Q_OS_LINUX
        if(!paths.contains(path)){note="Select a device from Scan.";emit changed();return;}
        fd=::open(path.toLocal8Bit().constData(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd<0){note="Unable to open joystick (permissions or device unplugged).";emit changed();return;}
        unsigned char n=0;if(::ioctl(fd,JSIOCGAXES,&n)<0||!n){closeDevice();note="Unable to read joystick axes.";emit changed();return;}
        axisCount=std::min(int(n),int(current.size()));current.fill(0);lo.fill(0);hi.fill(0);center.fill(0);seen.fill(false);note="Local device open. Move axes to inspect input.";timer.start();
#else
        Q_UNUSED(path);note="Linux joystick input is unavailable on this platform.";
#endif
        emit changed();}
    Q_INVOKABLE void closeDevice(){timer.stop();
#ifdef Q_OS_LINUX
        if(fd>=0)::close(fd);
#endif
        fd=-1;axisCount=0;collecting=false;note="Local device closed.";emit changed();}
    Q_INVOKABLE void begin(){if(!opened()||collecting)return;lo=current;hi=current;center=current;seen.fill(false);collecting=true;note="Move each axis to both ends, then return to neutral before capturing centers.";emit changed();}
    Q_INVOKABLE void finish(){if(!collecting)return;center=current;collecting=false;note="Local endpoint and center measurements ready. No profile or control output has been applied.";emit changed();}
private:
    void poll(){
#ifdef Q_OS_LINUX
        if(fd<0)return;bool dirty=false;for(int i=0;i<512;i++){js_event e{};ssize_t n=::read(fd,&e,sizeof(e));if(n==ssize_t(sizeof(e))){if((e.type&~JS_EVENT_INIT)==JS_EVENT_AXIS && e.number<axisCount){int a=e.number;current[a]=e.value;if(collecting){lo[a]=std::min(lo[a],int(e.value));hi[a]=std::max(hi[a],int(e.value));seen[a]=true;}dirty=true;}continue;}if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;if(n<0&&errno==EINTR)continue;closeDevice();note="Joystick removed or read failed; capture discarded.";emit changed();return;}if(dirty)emit changed();
#endif
    }
    int fd=-1,axisCount=0;bool collecting=false;QTimer timer;QStringList paths;QString note="Scan for a local USB joystick.";
    std::array<int,64> current{},lo{},hi{},center{};std::array<bool,64> seen{};
signals: void changed();
};

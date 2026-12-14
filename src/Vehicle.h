#pragma once
#include <QObject>
#include <QVariantMap>
#include <QVariantList>
#include <QStringList>
#include <QSerialPort>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QByteArray>
#include <QHostAddress>
#include <ardupilotmega/mavlink.h>
#include "ParameterStore.h"
#include "MavFtp.h"
#include "MissionStore.h"
#include "StatusTelemetry.h"
#include "SetupController.h"
#include "JoystickCapture.h"

class Vehicle : public QObject {
    Q_OBJECT
    Q_PROPERTY(QObject* joystick READ joystickObject CONSTANT)
    Q_PROPERTY(QObject* setup READ setupObject CONSTANT)
    Q_PROPERTY(QObject* ftp READ ftpObject CONSTANT)
    Q_PROPERTY(QObject* mission READ missionObject CONSTANT)
    Q_PROPERTY(QObject* parameters READ parametersObject CONSTANT)
    Q_PROPERTY(QVariantList statusMessages READ statusMessages NOTIFY statusMessagesChanged)
    Q_PROPERTY(QStringList hudWarnings READ hudWarnings NOTIFY changed)
    Q_PROPERTY(QVariantMap data READ data NOTIFY changed)
    Q_PROPERTY(QVariantMap statusRaw READ statusRaw NOTIFY changed)
    Q_PROPERTY(QStringList statusRawKeys READ statusRawKeys NOTIFY changed)
    Q_PROPERTY(QStringList ports READ ports NOTIFY portsChanged)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool canRefreshParameters READ canRefreshParameters NOTIFY changed)
    Q_PROPERTY(bool canEditParameters READ canEditParameters NOTIFY changed)
    Q_PROPERTY(bool autoDiscovery READ autoDiscovery NOTIFY changed)
    Q_PROPERTY(QString linkDescription READ linkDescription NOTIFY changed)
public:
    explicit Vehicle(QObject *parent=nullptr);
    QObject *joystickObject() { return &joystick; }
    QObject *setupObject() { return &setupStore; }
    QObject *ftpObject() { return &ftpStore; }
    QObject *missionObject() { return &missionStore; }
    QObject *parametersObject() { return &parameterStore; }
    ParameterStore *parameters() { return &parameterStore; }
    Q_INVOKABLE void refreshParameters();
    bool canRefreshParameters() const {return hasHeartbeat && !closing && clock.elapsed()-lastHeartbeat<3500 && !setupStore.busy() && !ftpStore.busy() && !missionStore.busy() && !parameterStore.busy() && parameterStore.pendingCount()==0;}
    bool parameterWriteSafe() const {return hasHeartbeat && !closing && clock.elapsed()-lastHeartbeat<2000 && values.contains("armed") && !values.value("armed").toBool() && !setupStore.busy() && !setupStore.calibrationLocked() && !ftpStore.busy() && !missionStore.busy();}
    bool canEditParameters() const {return parameterWriteSafe() && parameterStore.complete() && !parameterStore.busy();}
    QVariantList statusMessages() const { return statusHistory; }
    Q_INVOKABLE void clearStatusMessages();
    QStringList hudWarnings() const;
    QVariantMap data() const;
    QVariantMap statusRaw() const { return diagnostic.data(); }
    QStringList statusRawKeys() const { return diagnostic.keys(); }
    QStringList ports() const { return portList; }
    QString status() const { return message; }
    bool active() const { return transport != None; }
    bool connected() const { return hasHeartbeat; }
    bool autoDiscovery() const { return discovering; }
    QString linkDescription() const;
    Q_INVOKABLE void setAutoDiscovery(bool enabled, int udpPort, bool scanUsb);
    Q_INVOKABLE void refreshPorts();
    Q_INVOKABLE void openSerial(const QString &port, int baud);
    Q_INVOKABLE void openUdp(int port);
    Q_INVOKABLE void openTcp(const QString &host, int port);
    Q_INVOKABLE void disconnectVehicle();
signals:
    void changed();
    void statusMessagesChanged();
    void portsChanged();
private:
    enum Transport { None, Serial, Udp, Tcp } transport=None;
    JoystickCapture joystick;
    SetupController setupStore;
    ParameterStore parameterStore;
    MavFtp ftpStore;
    MissionStore missionStore;
    QSerialPort serial;
    QUdpSocket udp;
    QTcpSocket tcp;
    QTimer tick, requests;
    QElapsedTimer clock;
    QHostAddress peer;
    quint16 peerPort=0;
    bool hasHeartbeat=false, closing=false, haveSeq=false, v1=false;
    quint8 sys=0, comp=0, lastSeq=0;
    int received=0, missing=0, requestIndex=0;
    qint64 lastHeartbeat=0, opened=0, lastGcsHeartbeat=-1000, lastPublish=0;
    struct TextAssembly { QByteArray bytes; int next=0; int severity=0; qint64 updated=0; };
    QHash<quint16,TextAssembly> pendingText;
    QVariantList statusHistory;
    QString recentWarning;
    qint64 recentWarningAt=-1;
    void receiveStatusText(const mavlink_message_t &m);
    void appendStatusText(const QByteArray &bytes,int severity);
    QVariantMap values;
    StatusTelemetry diagnostic;
    QHash<QString,qint64> timestamps;
    QStringList portList;
    QString message="Disconnected";
    bool discovering=false, discoverUsb=true;
    int discoveryPort=14550;
    qint64 nextScan=0, nextUdpAttempt=0, probeStarted=0;
    QHash<QString,qint64> firstSeen, retryAfter;
    QHash<QString,int> nextBaud;
    mavlink_message_t probeBuffer{};
    mavlink_status_t probeStatus{};
    QString discoveryNote;
    void scanConnections(qint64 now);
    void closeLink();
    void stopProbe();
    void probeSerial(const QByteArray &bytes);
    bool promote(Transport t, const mavlink_message_t &m);
    void parse(const QByteArray &bytes);
    void handle(const mavlink_message_t &m);
    void send(const mavlink_message_t &m);
    void heartbeat();
    void requestNext();
    void maintain();
    void resetTelemetry();
    void fail(const QString &reason);
    void put(const QString &key, const QVariant &value);
    void begin(Transport t);
};

#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QMap>
#include <QHash>
#include <QTimer>
#include <QElapsedTimer>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <functional>

// ArduPilot legacy MAVLink parameters; transport and write safety stay in Vehicle.
class ParameterStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(int received READ received NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool complete READ complete NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY changed)
    Q_PROPERTY(bool writing READ writing NOTIFY changed)
    Q_PROPERTY(QString homePath READ homePath CONSTANT)
public:
    explicit ParameterStore(QObject *parent=nullptr);
    QVariantList rows() const { return published; }
    int received() const { return indexed.size(); }
    int total() const { return expected; }
    bool busy() const { return running || writing(); }
    bool complete() const { return finished; }
    QString status() const { return message; }
    bool writing() const { return phase!=Idle; }
    int pendingCount() const { return pending.size(); }
    QString homePath() const;
    std::function<bool()> writeReady;
    Q_INVOKABLE bool stage(const QString &name,const QString &text);
    Q_INVOKABLE bool stageReviewed(const QString &name,const QString &text,const QString &reviewedValue);
    Q_INVOKABLE void discard();
    Q_INVOKABLE bool writePending(bool confirmed);
    Q_INVOKABLE bool saveFile(const QString &path);
    Q_INVOKABLE bool loadFile(const QString &path);
    void checkWriteSafety();
    void start();
    void reset();
    void accept(const QString &name, float value, uint8_t type, uint16_t index, uint16_t count);
    Q_INVOKABLE void cancel();
signals:
    void changed();
    void requestList();
    void requestIndex(int index);
    void requestName(const QString &name);
    void setValue(const QString &name,float value,uint8_t type);
private:
    enum Phase { Idle, Preflight, Set, Verify } phase=Idle;
    QMap<QString,float> pending;
    QHash<QString,float> stagedBaseline;
    QHash<QString,QString> outcomes;
    QHash<QString,uint8_t> types;
    QHash<QString,float> actual;
    QStringList queue;
    QString target;
    float desired=0, baseline=0;
    uint8_t targetType=0;
    int writeAttempts=0, verified=0;
    qint64 sentAt=0;
    bool readyToWrite() const;
    bool parseValue(const QString &name,const QString &text,float &value) const;
    void nextWrite();
    void dispatchWrite();
    void stopWrite(const QString &reason);
    void acceptWrite(const QString &name,float value,uint8_t type);
    void advance();
    void publish();
    void stop(const QString &reason, bool success=false);
    QTimer timer;
    QElapsedTimer clock;
    QMap<int,QVariantMap> indexed;
    QHash<QString,int> names;
    QHash<int,int> attempts;
    QVariantList published;
    int expected=0, listAttempts=0, cursor=0;
    qint64 lastProgress=0, lastList=0, lastRecovery=0, lastPublish=0;
    bool running=false, finished=false, dirty=false;
    QString message="Connect to a vehicle to read parameters";
};

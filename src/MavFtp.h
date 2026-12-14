#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QStringList>
#include <QByteArray>
#include <QList>
#include <QTimer>
#include <QFile>
#include <QSaveFile>
#include <QElapsedTimer>
#include <QQueue>
#include <QTemporaryDir>
#include <QSet>
#include <QUrl>
#include <memory>
#include <cstdint>

// One outstanding FTP operation on the selected autopilot. All offsets are bytes,
// except ListDirectory, where they count directory entries.
class MavFtp : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool online READ online NOTIFY changed)
    Q_PROPERTY(bool writable READ writable NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool listingComplete READ listingComplete NOTIFY changed)
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed)
    Q_PROPERTY(QString remotePath READ remotePath NOTIFY changed)
    Q_PROPERTY(QString localPath READ localPath NOTIFY changed)
    Q_PROPERTY(QVariantList remoteRows READ remoteRows NOTIFY rowsChanged)
    Q_PROPERTY(QVariantList localRows READ localRows NOTIFY localChanged)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString transfer READ transfer NOTIFY changed)
    Q_PROPERTY(int queued READ queued NOTIFY changed)
public:
    explicit MavFtp(QObject *parent=nullptr);
    bool online() const {return connected;}
    bool blocked() const {return operationBlocked;}
    void setBlocked(bool value) {if(operationBlocked!=value){operationBlocked=value;emit changed();}}
    bool writable() const {return connected && !armed;}
    bool listingComplete() const {return directoryLoaded;}
    bool busy() const {return op!=Idle || !jobs.isEmpty();}
    QString remotePath() const {return remoteDir;}
    QString localPath() const {return localDir;}
    QVariantList remoteRows() const {return remote;}
    QVariantList localRows() const {return local;}
    QString status() const {return text;}
    double progress() const {return total ? qMin(1.0,double(done)/double(total)):0.0;}
    QString transfer() const;
    int queued() const {return jobs.size();}
    void setLink(bool on, bool isArmed=false);
    void accept(const QByteArray &payload);
    Q_INVOKABLE void browse(const QString &path);
    Q_INVOKABLE void refresh(){browse(remoteDir);}
    Q_INVOKABLE void up();
    Q_INVOKABLE void browseLocal(const QString &path);
    Q_INVOKABLE void upLocal();
    Q_INVOKABLE void download(const QStringList &names);
    Q_INVOKABLE void openInTextEditor(bool remoteFile,const QString &name);
    Q_INVOKABLE void upload(const QStringList &names);
    Q_INVOKABLE void uploadUrls(const QList<QUrl> &urls);
    Q_INVOKABLE void terminalCommand(const QString &line);
    Q_INVOKABLE void remove(const QStringList &names);
    Q_INVOKABLE void renameEntry(const QString &name,const QString &newName);
    Q_INVOKABLE void makeDirectory(const QString &name);
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void resetSessions();
signals:
    void changed();
    void rowsChanged();
    void localChanged();
    void sendPayload(const QByteArray &payload);
    void terminalOutput(const QString &line);
private:
    enum Operation {Idle, Listing, Download, Upload, Mutation};
    enum Opcode {Terminate=1, Reset=2, List=3, Open=4, Read=5, Create=6, Write=7, Remove=8, Mkdir=9, Rmdir=10, Rename=13, Crc=14, Burst=15, Ack=128, Nak=129};
    struct Job {Operation kind; QString name; QString localFile; QString remoteFile; int command=0; QByteArray argument; bool openInEditor=false; bool copySource=false;};
    Operation op=Idle;
    QQueue<Job> jobs;
    Job current{};
    QTimer timeout;
    QElapsedTimer elapsed;
    bool operationBlocked=false;
    bool connected=false,armed=false,sessionOpen=false,burstMode=true,closingSuccess=false;
    quint8 session=0, requestOp=0;
    quint16 seq=0, expected=0;
    quint32 requestOffset=0, listOffset=0, fileCrc=0;
    int retries=0, succeeded=0, failed=0;
    bool hadMutation=false, directoryLoaded=false;
    quint64 total=0,done=0;
    int pendingWrite=0;
    QByteArray packet;
    QString remoteDir="/", listDir, localDir, text="Disconnected", tempRemote, finishText, listSummary;
    QVariantList remote, local, listing;
    QSet<QString> listedNames;
    bool terminalListing=false, terminalListOnly=false, terminalPending=false;
    std::unique_ptr<QTemporaryDir> copyDir;
    void copyEntry(const QString &from,const QString &target);
    void moveOrCopy(const QString &command,const QString &from,const QString &to);
    void performMoveOrCopy(const QString &command,const QString &from,const QString &target);
    QString pendingFileCommand, pendingSource, pendingTarget;
    void terminalDone(const QString &message);
    QString resolveRemote(const QString &path) const;
    std::unique_ptr<QSaveFile> output;
    std::unique_ptr<QTemporaryDir> editorCopy;
    static bool launchTextEditor(const QString &path);
    QFile input;
    void request(int code,quint32 offset=0,const QByteArray &data={},int readSize=-1);
    void onTimeout();
    void next();
    void startList(const QString &path);
    void finishList();
    void finish(bool ok,const QString &message);
    void terminate(bool ok,const QString &message);
    void readNext();
    void writeNext();
    void finishDownload();
    void enqueue(const QList<Job> &batch);
    void resetOperation();
    bool validName(const QString &name) const;
    QString join(const QString &base,const QString &name) const;
    QVariantMap entry(const QVariantList &rows,const QString &name) const;
    bool canStart(bool write=false);
};

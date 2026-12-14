#include "ParameterStore.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QDebug>
#define CHECK(x) do { if(!(x)){qCritical()<<"Check failed at"<<__LINE__<<#x;return 1;} }while(false)
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);ParameterStore store;bool safe=true;
    store.writeReady=[&]{return safe;};int reads=0,writes=0;QString last;float sent=0;uint8_t sentType=0;
    QObject::connect(&store,&ParameterStore::requestName,&app,[&](const QString &n){++reads;last=n;});
    QObject::connect(&store,&ParameterStore::setValue,&app,[&](const QString &n,float v,uint8_t t){++writes;last=n;sent=v;sentType=t;});
    auto snapshot=[&]{store.reset();store.start();store.accept("TEST_INT",10,2,0,3);store.accept("TEST_FLOAT",1.25f,9,1,3);store.accept("TEST_BIG",1,6,2,3);};
    snapshot();CHECK(store.complete());
    // An editor opened against value 10 must not stage against an unseen value 13.
    store.accept("TEST_INT",13,2,0,3);
    CHECK(!store.stageReviewed("TEST_INT","12","10")&&store.pendingCount()==0&&writes==0);
    CHECK(store.stageReviewed("TEST_INT","12","13")&&store.pendingCount()==1);
    store.accept("TEST_INT",14,2,0,3);
    CHECK(!store.stageReviewed("TEST_INT","15","14")&&store.pendingCount()==1);
    CHECK(store.stageReviewed("TEST_INT","14","14")&&store.pendingCount()==0);
    snapshot();CHECK(store.complete());CHECK(!store.stage("TEST_INT","128"));CHECK(!store.stage("TEST_INT","1.5"));CHECK(!store.stage("TEST_FLOAT","nan"));CHECK(!store.stage("TEST_BIG","16777217"));CHECK(!store.stage("UNKNOWN","1"));
    CHECK(store.stage("TEST_INT","11"));CHECK(store.pendingCount()==1&&writes==0);CHECK(!store.writePending(false));
    CHECK(store.writePending(true));CHECK(store.busy()&&reads==1&&writes==0&&last=="TEST_INT");
    store.accept("TEST_FLOAT",1.25f,9,1,3);CHECK(writes==0);
    store.accept("TEST_INT",10,2,0,3);CHECK(writes==1&&sent==11&&sentType==2);
    store.accept("TEST_INT",10,2,0,3);CHECK(reads==1&&store.busy());
    store.accept("TEST_INT",11,9,0,3);CHECK(reads==1&&store.busy());
    store.accept("TEST_INT",11,2,0,3);CHECK(reads==2&&store.busy()&&store.pendingCount()==1);
    store.accept("TEST_INT",11,2,0,3);CHECK(!store.busy()&&store.complete()&&store.pendingCount()==0);
    CHECK(store.rows().last().toMap().value("writeState").toString()=="verified");
    QTemporaryDir tmp;CHECK(tmp.isValid());const auto path=tmp.filePath("test.param");CHECK(store.saveFile(path));
    QFile file(path);CHECK(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write("# test\nTEST_INT,12\nTEST_FLOAT 1.25\nNOT_ON_VEHICLE,1\n");file.close();
    CHECK(store.loadFile(path)&&store.pendingCount()==1&&writes==1);
    // An externally changed baseline must stop the batch, not overwrite it silently.
    store.accept("TEST_INT",13,2,0,3);CHECK(store.writePending(true));store.accept("TEST_INT",13,2,0,3);CHECK(!store.busy()&&!store.complete()&&writes==1);
    snapshot();CHECK(store.stage("TEST_INT","12"));CHECK(store.writePending(true));store.accept("TEST_INT",10,2,0,3);CHECK(writes==2);
    safe=false;store.checkWriteSafety();CHECK(!store.busy()&&!store.complete()&&store.pendingCount()==1);store.accept("TEST_INT",12,2,0,3);CHECK(writes==2);CHECK(!store.writePending(true));
    safe=true;snapshot();CHECK(store.stage("TEST_INT","12"));CHECK(store.stage("TEST_FLOAT","1.5"));CHECK(store.writePending(true));store.cancel();CHECK(!store.busy()&&!store.complete()&&store.pendingCount()==2);store.discard();CHECK(store.pendingCount()==0);
    qInfo()<<"Parameter staging, type validation, preflight, echo/readback, file comparison and safety abort passed";return 0;
}

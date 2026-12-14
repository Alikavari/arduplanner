#pragma once
#include <QQmlNetworkAccessManagerFactory>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QDir>
class MapManager : public QNetworkAccessManager {
public:
    explicit MapManager(QObject *parent):QNetworkAccessManager(parent) {
        auto *cache=new QNetworkDiskCache(this);
        cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)+"/map-tiles");
        cache->setMaximumCacheSize(128*1024*1024);setCache(cache);
    }
protected:
    QNetworkReply *createRequest(Operation op,const QNetworkRequest &request,QIODevice *data=nullptr) override {
        QNetworkRequest r(request);
        if(r.url().host()=="tile.openstreetmap.org") {
            r.setRawHeader("User-Agent","ArduPlanner/0.2 (https://github.com/Alikavari/arduplanner)");
            r.setAttribute(QNetworkRequest::CacheLoadControlAttribute,QNetworkRequest::PreferCache);
        }
        return QNetworkAccessManager::createRequest(op,r,data);
    }
};
class MapNetworkFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager *create(QObject *parent) override { return new MapManager(parent); }
};

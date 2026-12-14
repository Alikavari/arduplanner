#pragma once
#include <QObject>
#include <QByteArray>
#include <QSettings>
#include <QVariant>

// UI preferences only. Never persist armed state or vehicle identity.
class UiSettings : public QObject {
    Q_OBJECT
public:
    explicit UiSettings(bool enabled, QObject *parent = nullptr)
        : QObject(parent), enabled_(enabled) {}
    Q_INVOKABLE QVariant read(const QString &key, const QVariant &fallback) const {
        return enabled_ ? settings_.value("ui/" + key, fallback) : fallback;
    }
    Q_INVOKABLE void write(const QString &key, const QVariant &value) {
        if (enabled_) settings_.setValue("ui/" + key, value);
    }
    Q_INVOKABLE QByteArray splitState(const QString &key) const {
        return enabled_ ? settings_.value("ui/" + key).toByteArray() : QByteArray{};
    }
    Q_INVOKABLE void saveSplitState(const QString &key, const QByteArray &state) {
        if (enabled_) settings_.setValue("ui/" + key, state);
    }
    Q_INVOKABLE void sync() { if (enabled_) settings_.sync(); }
private:
    bool enabled_;
    QSettings settings_;
};

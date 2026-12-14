#pragma once
#include <QObject>
#include <QGuiApplication>
#include <QClipboard>
#include <QString>

// Local desktop operations only. No vehicle or MAVLink dependencies.
class DesktopActions : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE bool copyText(const QString &text) {
        auto *clipboard = QGuiApplication::clipboard();
        if (!clipboard) return false;
        clipboard->setText(text);
        return true;
    }
};

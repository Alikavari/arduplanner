#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include "UiSettings.h"

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("ArduPlannerTest");
    QCoreApplication::setApplicationName("UiSettingsTest");
    QTemporaryDir directory;
    if (!directory.isValid()) return 1;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    {
        UiSettings settings(true);
        if (settings.read("baud", "115200").toString() != "115200") return 2;
        settings.write("baud", "57600");
        settings.saveSplitState("panel", QByteArray::fromHex("01020300"));
        settings.write("mapOnline", false);
        settings.sync();
    }
    {
        UiSettings settings(true);
        if (settings.read("baud", "").toString() != "57600") return 3;
        if (settings.splitState("panel") != QByteArray::fromHex("01020300")) return 4;
        if (settings.read("mapOnline", true).toBool()) return 5;
        UiSettings isolated(false);
        if (isolated.read("baud", "115200").toString() != "115200") return 6;
        isolated.write("baud", "9600");
        isolated.sync();
        if (settings.read("baud", "").toString() != "57600") return 7;
    }
    return 0;
}

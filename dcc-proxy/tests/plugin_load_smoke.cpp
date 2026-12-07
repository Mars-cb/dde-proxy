#include "interface/moduleinterface.h"
#include <QApplication>
#include <QPluginLoader>
#include <QDebug>
#include <QFile>
#include <QDir>
#include <QTemporaryDir>
#include <QHBoxLayout>
#include <QPointer>
#include <QAbstractItemView>
#include <QAbstractItemModel>
#include <QFileInfo>
#include <QEventLoop>
#include <DConfig>
#include <QLocalServer>
#include <QLocalSocket>
#include <QJsonDocument>
#include <QJsonObject>
#include <QElapsedTimer>

class SmokeFrame : public DCC_NAMESPACE::FrameProxyInterface {
public:
    QWidget host;
    QHBoxLayout layout{&host};
    QList<QPointer<QWidget>> pages;
    bool visible = true; int visibilityChanges = 0;
    void pushWidget(DCC_NAMESPACE::ModuleInterface *const, QWidget *const widget, PushType) override {
        pages.append(widget); layout.addWidget(widget); widget->show();
    }
    void popWidget(DCC_NAMESPACE::ModuleInterface *const) override {
        if (pages.isEmpty()) return;
        if (const auto widget = pages.takeLast()) { layout.removeWidget(widget); delete widget; }
    }
    void setModuleVisible(DCC_NAMESPACE::ModuleInterface *const, const bool value) override { visible = value; ++visibilityChanges; }
    void showModulePage(const QString &, const QString &, bool) override {}
    void setModuleSubscriptVisible(const QString &, bool) override {}
    void setRemoveableDeviceStatus(QString, bool) override {}
    bool getRemoveableDeviceStatus(QString) const override { return false; }
    void setSearchPath(DCC_NAMESPACE::ModuleInterface *const) const override {}
    void addChildPageTrans(const QString &, const QString &) override {}
    void setModuleVisible(const QString &, bool) override {}
    void setWidgetVisible(const QString &, const QString &, bool) override {}
    void setDetailVisible(const QString &, const QString &, const QString &, bool) override {}
    void updateSearchData(const QString &) override {}
    QString moduleDisplayName(const QString &name) const override { return name; }
};

int main(int argc, char **argv)
{
    QTemporaryDir temporary;
    if (!temporary.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", (temporary.path() + "/xdg").toUtf8());
    QApplication application(argc, argv);
    if (argc != 2) return 2;
    const auto metadataDir = temporary.path() + "/usr/share/dsg/configs/org.deepin.dde.proxy";
    if (!QDir().mkpath(metadataDir) || !QFile::copy(QStringLiteral(PARTY_TEST_DCONFIG), metadataDir + "/org.deepin.dde.proxy.json")) return 2;
    QFile metadata(metadataDir + "/org.deepin.dde.proxy.json");
    if (!metadata.open(QIODevice::ReadOnly)) return 2;
    auto metadataBytes = metadata.readAll(); metadata.close(); metadataBytes.replace("\"value\":true", "\"value\":false");
    if (!metadata.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 2;
    metadata.write(metadataBytes); metadata.close();
    qputenv("DSG_DCONFIG_BACKEND_TYPE", "FileBackend");
    qputenv("DSG_DCONFIG_FILE_BACKEND_LOCAL_PREFIX", temporary.path().toUtf8());
    qputenv("DCC_PROXY_DATA_DIR", temporary.path().toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent");
    QFile settings(temporary.path() + "/settings.json");
    if (!settings.open(QIODevice::WriteOnly)) return 2;
    settings.write("{\"endpoint\":\"http://127.0.0.1:1\",\"secret\":\"isolated-smoke\",\"core\":\"\",\"active\":\"00000000-0000-4000-8000-000000000001\",\"autoStart\":false,\"autoSystemProxy\":false}");
    settings.close();
    QLocalServer fakeService;
    if (!fakeService.listen(temporary.path() + "/service.sock")) return 2;
    QObject::connect(&fakeService, &QLocalServer::newConnection, &application, [&fakeService] {
        while (auto *socket = fakeService.nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket] {
                socket->readAll(); socket->write("{\"running\":true}\n"); socket->flush();
            });
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
    QPluginLoader loader(QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath());
    auto *plugin = qobject_cast<DCC_NAMESPACE::ModuleInterface *>(loader.instance());
    if (!plugin || plugin->name() != "dcc-proxy") {
        qCritical() << "Control-center plugin failed to load:" << loader.errorString();
        return 1;
    }
    SmokeFrame frame;
    frame.host.resize(1000, 700); frame.host.show();
    plugin->setFrameProxy(&frame); plugin->preInitialize();
    auto *config = loader.instance()->findChild<Dtk::Core::DConfig *>();
    if (!config || !config->isValid()) { qCritical() << "DConfig metadata not loaded"; return 1; }
    if (frame.visible || !plugin->deviceUnavailabel()) { qCritical() << "Initially hidden module was exposed before event processing"; return 1; }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    config->setValue("showModule", false); QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (frame.visible) { qCritical() << "DConfig did not hide module"; return 1; }
    QElapsedTimer wait; wait.start(); bool autostart = false;
    while (wait.elapsed() < 3000 && !autostart) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QFile state(temporary.path() + "/settings.json"); if (state.open(QIODevice::ReadOnly)) autostart = QJsonDocument::fromJson(state.readAll()).object()["autoStart"].toBool();
    }
    if (!autostart || !QFileInfo(temporary.path() + "/xdg/systemd/user/default.target.wants/dde-mihomo-daemon.service").isSymLink()) { qCritical() << "Running proxy autostart was not preserved"; return 1; }
    config->setValue("showModule", true); QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    if (!frame.visible || plugin->deviceUnavailabel() || frame.visibilityChanges < 2) { qCritical() << "DConfig did not show module"; return 1; }
    plugin->active();
    auto *navigation = frame.host.findChild<QAbstractItemView *>("proxy-secondary-pages");
    if (!navigation || navigation->model()->rowCount() != 11 || !frame.host.findChild<QWidget *>("dcc-proxy-panel")) {
        qCritical() << "Plugin did not create its navigation and content pages";
        return 1;
    }
    for (const auto &page : plugin->availPage()) {
        if (plugin->load(page) != 0) { qCritical() << "Cannot open page:" << page; return 1; }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
    }
    plugin->setFrameProxy(nullptr);
    fakeService.close(); QLocalServer::removeServer(temporary.path() + "/service.sock");
    if (QFile::exists(temporary.path() + "/service.sock")) {
        qCritical() << "Plugin smoke test unexpectedly started a daemon";
        return 1;
    }
    qInfo() << "Control-center plugin loaded and all eleven pages opened with the target interface";
    return 0;
}

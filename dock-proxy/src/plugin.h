#pragma once
#include <pluginsiteminterface_v2.h>
#include <QPointer>
class QLabel;
class Panel;
class ProxyPlugin : public QObject, public PluginsItemInterfaceV2 {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.deepin.dock.PluginsItemInterface" FILE "dock-proxy.json")
    Q_INTERFACES(PluginsItemInterface PluginsItemInterfaceV2)
public:
    ProxyPlugin();
    ~ProxyPlugin() override;
    const QString pluginName() const override { return QStringLiteral("dock-proxy"); }
    const QString pluginDisplayName() const override { return QStringLiteral("代理"); }
    void init(PluginProxyInterface *proxy) override;
    QWidget *itemWidget(const QString &) override;
    QWidget *itemTipsWidget(const QString &) override;
    QWidget *itemPopupApplet(const QString &) override;
    Dock::PluginFlags flags() const override { return Dock::Type_Tray | Dock::Attribute_Normal; }
    QIcon icon(Dock::IconType, Dock::ThemeType) const override;
    bool itemAllowContainer(const QString &) override { return true; }
    bool itemIsInContainer(const QString &) override;
    void setItemIsInContainer(const QString &, bool) override;
    bool pluginIsAllowDisable() override { return true; }
    bool pluginIsDisable() override;
    void pluginStateSwitched() override;
    int itemSortKey(const QString &) override;
    void setSortKey(const QString &, int) override;
private:
    QPointer<QWidget> m_icon;
    QPointer<QLabel> m_tip;
    QPointer<Panel> m_panel;
};

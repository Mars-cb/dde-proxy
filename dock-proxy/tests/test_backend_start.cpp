#include <QApplication>
#include <QAbstractButton>
#include <QLabel>
#include <QPluginLoader>
#include <QTimer>
#include <pluginsiteminterface.h>
#include <cstdio>
int main(int argc,char **argv)
{
    QApplication app(argc,argv);
    if(argc!=2)return 2;
    QPluginLoader loader(argv[1]);
    auto *plugin=qobject_cast<PluginsItemInterface *>(loader.instance());if(!plugin)return 3;
    auto *panel=plugin->itemPopupApplet("dock-proxy");panel->show();
    QAbstractButton *toggle=nullptr;
    for(auto *button:panel->findChildren<QAbstractButton *>())if(button->accessibleName()==QStringLiteral("代理服务开关"))toggle=button;
    if(!toggle)return 4;
    QTimer::singleShot(400,&app,[&]{
        if(qEnvironmentVariableIsSet("DCC_TEST_REMOTE")){if(toggle->isEnabled()){fprintf(stderr,"remote controller allowed local service operation\n");app.exit(8);}else app.quit();return;}
        if(!toggle->isEnabled() || toggle->isChecked()){fprintf(stderr,"unavailable backend cannot be started\n");app.exit(5);return;}toggle->click();
    });
    QTimer::singleShot(2600,&app,[&]{
        const bool failed=qEnvironmentVariableIsSet("DCC_TEST_DAEMON_FAIL");
        if(!toggle->isEnabled() || toggle->isChecked()==failed){fprintf(stderr,"backend start result incorrect\n");app.exit(6);return;}
        if(failed){auto *status=panel->findChild<QLabel *>("proxyStatus");if(!status || status->text().isEmpty()){fprintf(stderr,"backend failure not reported\n");app.exit(7);return;}}
        app.quit();
    });
    return app.exec();
}

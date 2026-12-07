#include <QApplication>
#include <QPluginLoader>
#include <QLabel>
#include <QPushButton>
#include <QAbstractButton>
#include <QTimer>
#include <pluginsiteminterface.h>
#include <cstdio>
int main(int argc,char **argv){QApplication app(argc,argv);QPluginLoader loader(argv[1]);auto *plugin=qobject_cast<PluginsItemInterface *>(loader.instance());if(!plugin)return 2;auto *panel=plugin->itemPopupApplet("dock-proxy");panel->show();auto *status=panel->findChild<QLabel *>("proxyStatus");auto *button=panel->findChild<QPushButton *>("proxySettingsButton");if(!status || !button)return 3;
QTimer::singleShot(900,[&]{if(!status->isVisible() || (!status->text().contains(QStringLiteral("内核未连接：")) || !status->text().contains(QStringLiteral("后台未连接：")))){fprintf(stderr,"initial connection error missing\n");app.exit(4);}if(panel->width()-(button->x()+button->width())<10){fprintf(stderr,"settings right margin missing\n");app.exit(5);}if(status->font().pointSizeF()>=panel->font().pointSizeF()){fprintf(stderr,"status font was not reduced\n");app.exit(6);}});
QTimer::singleShot(3700,[&]{if(status->isVisible() || !status->text().isEmpty()){fprintf(stderr,"connection error not cleared\n");app.exit(7);return;}auto *toggle=panel->findChild<QAbstractButton *>(QString(),Qt::FindChildrenRecursively);for(auto *candidate:panel->findChildren<QAbstractButton *>())if(candidate->accessibleName()==QStringLiteral("代理服务开关"))toggle=candidate;if(!toggle){app.exit(9);return;}toggle->click();});
QTimer::singleShot(6900,[&]{if(status->text()!=QStringLiteral("测试代理已启用")){fprintf(stderr,"operation status not preserved during poll\n");app.exit(8);return;}});
QTimer::singleShot(8400,[&]{if(status->isVisible() || !status->text().isEmpty()){fprintf(stderr,"operation status did not expire\n");app.exit(10);return;}puts("PASS recovery, independent operation status, timeout, footer spacing and font");app.quit();});return app.exec();}

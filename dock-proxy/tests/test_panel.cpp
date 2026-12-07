#include <QApplication>
#include <QPluginLoader>
#include <QJsonObject>
#include <QListWidget>
#include <QPushButton>
#include <QAbstractButton>
#include <QTimer>
#include <QScrollArea>
#include <QScrollBar>
#include <QLabel>
#include <QPalette>
#include <QTest>
#include <pluginsiteminterface_v2.h>
#include <pluginproxyinterface.h>
#include <QMap>
#include <cstdio>
class FakeDock : public PluginProxyInterface {
public:
 QMap<QString,QVariant> values; int added=0, removed=0;
 void itemAdded(PluginsItemInterface * const, const QString &) override { ++added; }
 void itemUpdate(PluginsItemInterface * const, const QString &) override {}
 void itemRemoved(PluginsItemInterface * const, const QString &) override { ++removed; }
 void requestWindowAutoHide(PluginsItemInterface * const, const QString &, bool) override {}
 void requestRefreshWindowVisible(PluginsItemInterface * const, const QString &) override {}
 void requestSetAppletVisible(PluginsItemInterface * const, const QString &, bool) override {}
 void saveValue(PluginsItemInterface * const, const QString &key, const QVariant &value) override { values[key]=value; }
 const QVariant getValue(PluginsItemInterface * const, const QString &key, const QVariant &fallback) override { return values.value(key,fallback); }
 void removeValue(PluginsItemInterface * const, const QStringList &) override {}
};
int main(int argc,char **argv){
 QApplication app(argc,argv);
 if(qEnvironmentVariableIsSet("DOCK_TEST_DARK")){QPalette pal=app.palette();pal.setColor(QPalette::Window,QColor(35,35,35));pal.setColor(QPalette::Base,QColor(35,35,35));pal.setColor(QPalette::WindowText,Qt::white);pal.setColor(QPalette::Text,Qt::white);app.setPalette(pal);}
 QPluginLoader loader(argv[1]);if(loader.metaData().value("MetaData").toObject().value("api").toString()!=QStringLiteral("1.1.1")){fprintf(stderr,"invalid dock API metadata\n");return 10;}auto *plugin=qobject_cast<PluginsItemInterface *>(loader.instance());if(!plugin)return 2;
 auto *v2=qobject_cast<PluginsItemInterfaceV2 *>(loader.instance());
 if(!v2 || !(v2->flags() & Dock::Type_Tray) || !(v2->flags() & Dock::Attribute_CanDrag) || !(v2->flags() & Dock::Attribute_CanSetting) || v2->icon(Dock::IconType_None, Dock::ThemeType_None).isNull() || !plugin->pluginIsAllowDisable() || !plugin->itemAllowContainer("dock-proxy")){fprintf(stderr,"dock tray/settings integration missing\n");return 12;}
 FakeDock dock; plugin->init(&dock);
 if(dock.added!=1 || plugin->pluginIsDisable()){fprintf(stderr,"dock plugin initialization failed\n");return 13;}
 plugin->pluginStateSwitched(); if(!plugin->pluginIsDisable() || dock.removed!=1){fprintf(stderr,"dock plugin hide failed\n");return 14;}
 plugin->pluginStateSwitched(); if(plugin->pluginIsDisable() || dock.added!=2){fprintf(stderr,"dock plugin show failed\n");return 15;}
 plugin->setItemIsInContainer("dock-proxy",true); if(!plugin->itemIsInContainer("dock-proxy")){fprintf(stderr,"dock container state missing\n");return 16;}
 QWidget *panel=plugin->itemPopupApplet("dock-proxy");panel->show();
 QTimer::singleShot(700,[&]{
  QListWidget *list=nullptr;QPushButton *test=nullptr;
  for(auto *w:panel->findChildren<QListWidget *>("policy-group-nodes"))if(w->property("proxyGroup").toString()==QStringLiteral("手动"))list=w;
  for(auto *w:panel->findChildren<QPushButton *>("test-policy-group"))if(w->property("proxyGroup").toString()==QStringLiteral("手动"))test=w;
  if(!list || !test || list->count()!=2){fprintf(stderr,"group/node display missing\n");app.exit(3);return;}
  if(list->gridSize().width() > list->viewport()->width() || list->viewport()->width()-list->gridSize().width()>8){fprintf(stderr,"node grid leaves excessive unused width\n");app.exit(11);return;}
  auto *scroll=panel->findChild<QScrollArea *>("proxyGroupsScroll"); auto *status=panel->findChild<QLabel *>("proxyStatus");
  if(!scroll || !status || status->isVisible() || scroll->verticalScrollBar()->width()!=2 || list->verticalScrollBar()->width()!=2 || list->gridSize().height()!=56 || scroll->verticalScrollBarPolicy()!=Qt::ScrollBarAsNeeded || list->verticalScrollBarPolicy()!=Qt::ScrollBarAsNeeded){fprintf(stderr,"layout geometry incorrect\n");app.exit(6);return;}
  QLabel *title=nullptr;QAbstractButton *proxySwitch=nullptr;
  for(auto *label:panel->findChildren<QLabel *>())if(label->text()==QStringLiteral("代理"))title=label;
  for(auto *button:panel->findChildren<QAbstractButton *>())if(button->accessibleName()==QStringLiteral("代理服务开关"))proxySwitch=button;
  if(!title || !proxySwitch || scroll->y()-qMax(title->geometry().bottom(),proxySwitch->geometry().bottom())-1!=10){fprintf(stderr,"header spacing is not 10px\n");app.exit(7);return;}
  if(list->verticalScrollBar()->isVisible() || scroll->verticalScrollBar()->isVisible()){fprintf(stderr,"scrollbar visible without overflow\n");app.exit(8);return;}
  list->setFixedHeight(60); scroll->setFixedHeight(80);QTest::qWait(100);
  if(!list->verticalScrollBar()->isVisible() || !scroll->verticalScrollBar()->isVisible()){fprintf(stderr,"scrollbar missing on overflow\n");app.exit(9);return;}
  const int outerGap=panel->width()-(scroll->verticalScrollBar()->mapTo(panel,QPoint(scroll->verticalScrollBar()->width(),0)).x());
  QWidget *groupFrame=list->parentWidget();
  const int innerGap=groupFrame->width()-(list->verticalScrollBar()->mapTo(groupFrame,QPoint(list->verticalScrollBar()->width(),0)).x());
  const int outerLeft=scroll->verticalScrollBar()->mapTo(panel,QPoint(0,0)).x();
  const int innerRight=list->verticalScrollBar()->mapTo(panel,QPoint(list->verticalScrollBar()->width(),0)).x();
  const int separation=outerLeft-innerRight;
  if(outerGap>2 || innerGap>8 || outerGap<0 || innerGap<0 || separation<4){fprintf(stderr,"scrollbar geometry invalid: outer=%d inner=%d separation=%d\n",outerGap,innerGap,separation);app.exit(13);return;}
  auto *outer=scroll->verticalScrollBar();auto *inner=list->verticalScrollBar();
  outer->setValue(outer->maximum());inner->setValue(inner->maximum());QTest::qWait(100);
  if(!outer->property("transientActive").toBool() || !inner->property("transientActive").toBool()){fprintf(stderr,"scrollbar did not appear when scrolling\n");app.exit(14);return;}
  QTest::qWait(1100);
  if(outer->property("transientActive").toBool() || inner->property("transientActive").toBool()){fprintf(stderr,"scrollbar did not hide after scrolling\n");app.exit(15);return;}
  outer->setValue(0);inner->setValue(0);
  if(list->gridSize().width()>list->viewport()->width() || list->viewport()->width()-list->gridSize().width()>8){fprintf(stderr,"node grid misaligned with visible scrollbar\n");app.exit(12);return;}
  list->setFixedHeight(120);scroll->setMinimumHeight(0);scroll->setMaximumHeight(QWIDGETSIZE_MAX);QTest::qWait(100);
  if(qEnvironmentVariableIsSet("DOCK_TEST_SCREENSHOT"))panel->grab().save(qEnvironmentVariable("DOCK_TEST_SCREENSHOT"));
  if(!list->isVisible()){for(auto *b:panel->findChildren<QPushButton *>("proxy-group-header"))if(b->property("proxyGroup").toString()==QStringLiteral("手动"))b->click();}
  test->click();
  if(!list->item(0)->data(Qt::UserRole+5).toBool() || !list->item(1)->data(Qt::UserRole+5).toBool()){fprintf(stderr,"spinner not immediate\n");app.exit(4);return;}
  QTimer::singleShot(900,[&,list]{
   if(list->item(0)->data(Qt::UserRole+3).toInt()!=123 || list->item(1)->data(Qt::UserRole+3).toInt()!=0){fprintf(stderr,"delay results incorrect\n");app.exit(5);return;}
   QRect status=list->visualItemRect(list->item(0));QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,QPoint(status.right()-30,status.top()+37));
   QTest::mouseClick(list->viewport(),Qt::LeftButton,Qt::NoModifier,list->visualItemRect(list->item(1)).topLeft()+QPoint(25,22));
   for(auto *b:panel->findChildren<QAbstractButton *>())if(b->accessibleName()==QStringLiteral("代理服务开关")){
    b->click();
    QTimer::singleShot(350,b,[b]{ if(!b->isChecked() || !b->isEnabled()) { fprintf(stderr,"start state was not reflected\n"); qApp->exit(17); return; } b->click(); });
    QTimer::singleShot(750,b,[b]{ if(b->isChecked() || !b->isEnabled()) { fprintf(stderr,"stop state was not reflected\n"); qApp->exit(18); } });
    break;
   }
  });
 });
 QTimer::singleShot(4500,&app,&QCoreApplication::quit);int code=app.exec();if(code==0)puts("PASS node cards, immediate spinner, mixed delay results and interaction");return code;
}

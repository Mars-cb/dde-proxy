#include "plugin.h"
#include "nodelist.h"
#include "nodeflags.h"
#include <DStyle>
#include <QDateTime>
#include <QScrollBar>
#include <QUrlQuery>
#include <QQueue>
#include <QSet>
#include <yaml-cpp/yaml.h>
#include <QApplication>
#include <QCheckBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPushButton>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPainter>
#include <QProcess>
#include <QFileInfo>
#include <QCoreApplication>
#include <QScrollArea>
#include <QShowEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <DSwitchButton>
#include <functional>

class StatusLabel : public QLabel {
public:
    using QLabel::QLabel;
    void setText(const QString &text) { QLabel::setText(text); setVisible(!text.isEmpty()); }
};
DWIDGET_USE_NAMESPACE
using Done = std::function<void(QJsonObject, QString)>;

static void setupTransientScrollbar(QScrollBar *bar)
{
    auto *timer = new QTimer(bar);
    timer->setSingleShot(true);
    timer->setInterval(1000);
    auto update = [bar](bool visible) {
        const QColor tint = bar->palette().color(QPalette::WindowText);
        bar->setProperty("transientActive", visible);
        bar->setStyleSheet(QStringLiteral("QScrollBar:vertical { background: transparent; width: 2px; } QScrollBar::handle:vertical { background: rgba(%1,%2,%3,%4); border-radius: 1px; min-height: 24px; } QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: none; background: transparent; } QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }").arg(tint.red()).arg(tint.green()).arg(tint.blue()).arg(visible ? 135 : 0));
    };
    update(false);
    QObject::connect(bar, &QScrollBar::valueChanged, bar, [timer, update](int) { update(true); timer->start(); });
    QObject::connect(timer, &QTimer::timeout, bar, [update] { update(false); });
}

class Panel : public QWidget {
public:
    Panel(std::function<void()> hideApplet) : m_hideApplet(std::move(hideApplet)) {
        setObjectName("dockProxyPanel"); setAttribute(Qt::WA_TranslucentBackground); setAutoFillBackground(false); setFixedWidth(360); resize(360, 500);
        auto *layout = new QVBoxLayout(this); layout->setContentsMargins(16,16,0,14); layout->setSpacing(10);
        auto *head = new QHBoxLayout; auto *title = new QLabel(QStringLiteral("代理")); QFont f=title->font(); f.setPointSize(14); f.setBold(true); title->setFont(f); head->addWidget(title); head->addStretch();
        m_switch = new DSwitchButton; m_switch->setAccessibleName(QStringLiteral("代理服务开关")); head->addWidget(m_switch); layout->addLayout(head);
        m_status = new StatusLabel; m_status->setObjectName("proxyStatus"); m_status->setWordWrap(true); QFont statusFont=m_status->font(); if(statusFont.pointSizeF()>0)statusFont.setPointSizeF(qMax(8.0,statusFont.pointSizeF()-2.0)); m_status->setFont(statusFont); m_status->hide(); m_messageTimer=new QTimer(this); m_messageTimer->setSingleShot(true); connect(m_messageTimer,&QTimer::timeout,this,[this]{m_message.clear();renderStatus();});
        auto *scroll = new QScrollArea; scroll->setObjectName("proxyGroupsScroll"); scroll->verticalScrollBar()->setFixedWidth(2); setupTransientScrollbar(scroll->verticalScrollBar()); scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded); scroll->setFrameShape(QFrame::NoFrame); scroll->setWidgetResizable(true); scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); scroll->setAutoFillBackground(false); scroll->viewport()->setAutoFillBackground(false);
        m_content = new QWidget; m_content->setAutoFillBackground(false); m_groups = new QVBoxLayout(m_content); m_groups->setContentsMargins(0,0,0,0); m_groups->setSpacing(10); scroll->setWidget(m_content); m_content->setAutoFillBackground(false); layout->addWidget(scroll,1); layout->addWidget(m_status);
        QPixmap arrow(12,12); arrow.fill(Qt::transparent); { QPainter painter(&arrow); painter.setRenderHint(QPainter::Antialiasing); painter.setPen(QPen(palette().color(QPalette::WindowText),1.1,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin)); painter.drawLine(QPointF(0.5,6),QPointF(3,6)); painter.drawLine(QPointF(4.5,6),QPointF(8.5,6)); painter.drawLine(QPointF(6.5,3.5),QPointF(9,6)); painter.drawLine(QPointF(9,6),QPointF(6.5,8.5)); }
        auto *settings = new QPushButton(QIcon(arrow), QStringLiteral("代理设置"));
        settings->setObjectName("proxySettingsButton"); settings->setAccessibleName(QStringLiteral("打开控制中心代理设置")); settings->setFixedHeight(36); settings->setIconSize(QSize(12,12)); auto *footer=new QHBoxLayout; footer->setContentsMargins(0,0,12,0); footer->addWidget(settings); layout->addLayout(footer);
        connect(settings,&QPushButton::clicked,this,[this,settings] {
            settings->setEnabled(false);
            auto message=QDBusMessage::createMethodCall("com.deepin.dde.ControlCenter","/com/deepin/dde/ControlCenter","com.deepin.dde.ControlCenter","ShowModule");
            message << QStringLiteral("dcc-proxy");
            auto *watcher=new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message,5000),this);
            connect(watcher,&QDBusPendingCallWatcher::finished,this,[this,settings](QDBusPendingCallWatcher *call) {
                QDBusPendingReply<> reply=*call; call->deleteLater(); settings->setEnabled(true);
                if(reply.isError()) { showMessage(QStringLiteral("无法打开控制中心：")+reply.error().message()); return; }
                if(m_hideApplet) m_hideApplet();
            });
        });
        updateAppearance();
        auto *poll=new QTimer(this);poll->setInterval(3000);connect(poll,&QTimer::timeout,this,[this]{if(isVisible()){refreshService();if(!m_selecting)refreshProxies();}});poll->start();
        m_net.setProxy(QNetworkProxy::NoProxy);
        connect(m_switch, &DSwitchButton::checkedChanged, this, [this](bool on) { if (m_updating || m_proxyBusy) return; ++m_serviceGeneration; m_proxyBusy=true; m_switch->setEnabled(false); setCoreRunning(on); });
    }
protected:
    void showEvent(QShowEvent *e) override { QWidget::showEvent(e); updateAppearance(); refresh(); }
    void changeEvent(QEvent *e) override { QWidget::changeEvent(e); if (e->type()==QEvent::PaletteChange || e->type()==QEvent::ApplicationPaletteChange) updateAppearance(); }
private:
    void updateAppearance() {
        const QColor tint=palette().color(QPalette::WindowText);
        const QString rgb=QStringLiteral("%1, %2, %3").arg(tint.red()).arg(tint.green()).arg(tint.blue());
        const QString sheet=QStringLiteral("QWidget#dockProxyPanel { background: transparent; border: none; } QLabel { background: transparent; } QFrame#proxyGroupCard { background: rgba(%1, 10); border: 1px solid rgba(%1, 22); border-radius: 8px; } QComboBox { background: rgba(%1, 12); border: 1px solid rgba(%1, 25); border-radius: 6px; padding: 5px 8px; } QComboBox::drop-down { background: transparent; border: none; width: 20px; } QPushButton#proxySettingsButton { text-align: left; padding: 0 10px; background: rgba(%1, 13); border: none; border-radius: 8px; } QPushButton#proxySettingsButton:hover { background: palette(highlight); color: palette(highlighted-text); } QListWidget#policy-group-nodes, QListWidget#policy-group-nodes::viewport { background: transparent; border: none; } QScrollBar:vertical { background: transparent; width: 2px; } QScrollBar::handle:vertical { background: rgba(%1, 55); border-radius: 1px; min-height: 24px; } QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; border: none; background: transparent; } QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }").arg(rgb);
        if(styleSheet()!=sheet) setStyleSheet(sheet);
    }
    void request(const QByteArray &method, const QString &path, const QJsonObject &body, Done done, int timeoutMs=12000) {
        QFile settings(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy/settings.json");
        if (!settings.open(QIODevice::ReadOnly)) { done({},QStringLiteral("无法读取控制中心代理配置")); return; }
        auto config=QJsonDocument::fromJson(settings.readAll()).object(); QUrl url(config.value("endpoint").toString("http://127.0.0.1:19999"));
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() || (!url.path().isEmpty() && url.path() != "/") || (url.scheme() != "https" && !(url.scheme()=="http" && (url.host()=="127.0.0.1" || url.host()=="localhost" || url.host()=="::1")))) { done({},QStringLiteral("控制器地址无效")); return; }
        auto secret=config.value("secret").toString().toUtf8(); if (secret.contains('\n') || secret.contains('\r')) { done({},QStringLiteral("控制器认证信息无效")); return; }
        QNetworkRequest req(QUrl::fromEncoded(url.toString(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment).toUtf8()+path.toUtf8(),QUrl::StrictMode)); req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy); req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json"); if (!secret.isEmpty()) req.setRawHeader("Authorization","Bearer "+secret);
        auto *reply=m_net.sendCustomRequest(req,method,body.isEmpty()?QByteArray():QJsonDocument(body).toJson(QJsonDocument::Compact)); QTimer::singleShot(timeoutMs,reply,&QNetworkReply::abort);
        connect(reply,&QNetworkReply::finished,this,[reply,done] { auto bytes=reply->readAll(); auto doc=QJsonDocument::fromJson(bytes); auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); QString error; if (reply->error()!=QNetworkReply::NoError || code<200 || code>=300) { error=doc.object()["message"].toString(); if(error.isEmpty()) error=reply->errorString(); } else if(!bytes.isEmpty() && !doc.isObject()) error=QStringLiteral("控制器响应无效"); reply->deleteLater(); done(doc.object(),error); });
    }
    QString dataRoot() const {
        const auto override=qgetenv("DCC_PROXY_DATA_DIR");
        return override.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy":QString::fromLocal8Bit(override);
    }
    bool localController() const {
        QFile file(dataRoot()+"/settings.json");
        if(!file.open(QIODevice::ReadOnly))return false;
        const auto settings=QJsonDocument::fromJson(file.readAll()).object();
        const QUrl url(settings.value("endpoint").toString("http://127.0.0.1:19999"));
        return url.scheme()=="http" && QStringList{"127.0.0.1","localhost","::1"}.contains(url.host());
    }
    void service(const QJsonObject &command, Done done) {
        auto *socket=new QLocalSocket(this); auto *timer=new QTimer(socket); timer->setSingleShot(true); auto completed=QSharedPointer<bool>::create(false); auto finish=[socket,done,completed](QJsonObject obj,QString error) { if (*completed) return; *completed=true; socket->disconnectFromServer(); socket->deleteLater(); done(obj,error); };
        connect(timer,&QTimer::timeout,this,[finish] { finish({},QStringLiteral("后台响应超时")); });
        connect(socket,QOverload<QLocalSocket::LocalSocketError>::of(&QLocalSocket::error),this,[socket,finish](QLocalSocket::LocalSocketError){finish({},socket->errorString());});
        connect(socket,&QLocalSocket::connected,this,[socket,command] {socket->write(QJsonDocument(command).toJson(QJsonDocument::Compact)+'\n');});
        auto buffer=QSharedPointer<QByteArray>::create(); connect(socket,&QLocalSocket::readyRead,this,[socket,buffer,finish] { buffer->append(socket->readAll()); if(buffer->size()>1024*1024) { finish({},QStringLiteral("后台响应过大")); return; } int n=buffer->indexOf('\n'); if(n<0)return; auto doc=QJsonDocument::fromJson(buffer->left(n)); if(!doc.isObject()) {finish({},QStringLiteral("后台响应无效")); return;} auto obj=doc.object(); finish(obj,obj["error"].toString()); });
        timer->start(command["action"].toString()=="start" || command["action"].toString()=="stop" ? 140000 : 20000); socket->connectToServer(dataRoot()+"/service.sock");
    }
    void launchBackground(Done done) {
        auto launch=[this,done](bool managed) {
            if(!managed) {
                const QString sibling=QCoreApplication::applicationDirPath()+"/dde-mihomo-daemon";
                const QString executable=QFileInfo::exists(sibling)?sibling:"/usr/lib/dcc-proxy/dde-mihomo-daemon";
                if(!QProcess::startDetached(executable,{"--daemon"},dataRoot())) {done({},QStringLiteral("无法启动 dde-mihomo-daemon"));return;}
            }
            QTimer::singleShot(800,this,[this,done] {service({{"action","start"}},done);});
        };
        if(qEnvironmentVariableIsSet("DCC_PROXY_DATA_DIR")){launch(false);return;}
        auto *process=new QProcess(this); auto completed=QSharedPointer<bool>::create(false);
        auto finish=[process,completed,launch](bool ok) {if(*completed)return;*completed=true;process->deleteLater();launch(ok);};
        connect(process,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),this,[finish](int code,QProcess::ExitStatus status){finish(code==0 && status==QProcess::NormalExit);});
        connect(process,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError error){if(error==QProcess::FailedToStart)finish(false);});
        QTimer::singleShot(4000,process,[process]{if(process->state()!=QProcess::NotRunning)process->kill();});
        process->start("systemctl",{"--user","start","dde-mihomo-daemon.service"});
    }
    void setCoreRunning(bool on) {
        auto done=[this,on](QJsonObject result,QString error) {
            m_proxyBusy=false;
            if(error.isEmpty() && (!result["running"].isBool() || result["running"].toBool()!=on)) error=QStringLiteral("代理服务状态未达到预期");
            if(error.isEmpty()) { m_coreRunningKnown=true; m_coreRunning=on; if(!on)connectionStatus("core",{}); }
            else { m_updating=true; m_switch->setChecked(!on); m_updating=false; }
            showMessage(error.isEmpty() ? (result["message"].toString().isEmpty() ? (on?QStringLiteral("代理服务已启动"):QStringLiteral("代理服务已停止")) : result["message"].toString()) : error);
            refresh();
        };
        if(!localController()){done({},QStringLiteral("远程控制器模式下不能操作本机代理服务"));return;}
        service({{"action","status"}},[this,on,done](QJsonObject state,QString error) {
            if(error.isEmpty() || state.contains("running")){service({{"action",on?"start":"stop"}},done);return;}
            if(!on){done({},QStringLiteral("后台未连接，无法确认内核是否已停止"));return;}
            launchBackground(done);
        });
    }
    void renderStatus() {
        QStringList errors;
        if(!m_serviceError.isEmpty()) errors << QStringLiteral("后台未连接：")+m_serviceError;
        if(!m_coreError.isEmpty()) errors << QStringLiteral("内核未连接：")+m_coreError;
        m_status->setText(errors.isEmpty()?m_message:errors.join(QStringLiteral("\n")));
    }
    void showMessage(const QString &message) {
        m_message=message;
        if(message.isEmpty())m_messageTimer->stop();else m_messageTimer->start(4000);
        renderStatus();
    }
    void connectionStatus(const QString &source,const QString &error) {
        if(source=="core")m_coreError=error;else m_serviceError=error;
        renderStatus();
    }
    void refreshService() {
        if(m_servicePolling)return;
        m_servicePolling=true;
        const auto generation=m_serviceGeneration;
        service({{"action","status"}},[this,generation](QJsonObject obj,QString error){
            m_servicePolling=false;
            if(generation!=m_serviceGeneration){refreshService();return;}
            if(error.isEmpty() && !obj["running"].isBool()) error=QStringLiteral("后台状态响应无效");
            if(error.isEmpty()){m_coreRunningKnown=true;m_coreRunning=obj["running"].toBool();if(!m_coreRunning)connectionStatus("core",{});}
            if(!m_proxyBusy){m_updating=true;if(error.isEmpty())m_switch->setChecked(m_coreRunning);m_switch->setEnabled(localController() && (error.isEmpty() || !m_coreRunningKnown || !m_coreRunning));m_updating=false;}
            connectionStatus("service",error);
        });
    }
    void refresh() { refreshService(); refreshProxies(); }
    void refreshProxies() {
        if (m_refreshing) return;
        m_refreshing=true;
        request("GET","/providers/proxies",{},[this](QJsonObject result,QString error) {
            if(!error.isEmpty()) return;
            m_providers.clear(); m_providerNodes={};
            const auto providers=result["providers"].toObject();
            for(auto it=providers.begin();it!=providers.end();++it) for(const auto &v:it.value().toObject()["proxies"].toArray()) {
                const auto node=v.toObject(); const auto name=node["name"].toString(); if(!name.isEmpty()) {m_providers[name]=it.key();m_providerNodes[name]=node;}
            }
            for(auto it=m_providerNodes.begin();it!=m_providerNodes.end();++it) if(!m_proxyData.contains(it.key()))m_proxyData[it.key()]=it.value();
            renderGroups();
        });
        request("GET","/proxies",{},[this](QJsonObject result,QString error){
            m_refreshing=false;
            if(!error.isEmpty()){if(!m_coreRunningKnown || m_coreRunning)connectionStatus("core",error);return;}
            connectionStatus("core",{});
            m_proxyData=result["proxies"].toObject();
            for(auto it=m_providerNodes.begin();it!=m_providerNodes.end();++it)if(!m_proxyData.contains(it.key()))m_proxyData[it.key()]=it.value();
            renderGroups();
        });
    }
    QString testUrl(const QString &group) const {
        QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy/settings.json"); QJsonObject settings;
        if(file.open(QIODevice::ReadOnly))settings=QJsonDocument::fromJson(file.readAll()).object();
        QString target=settings["delayTestUrl"].toString().trimmed();
        if(target.isEmpty()) target=m_proxyData[group].toObject()["testUrl"].toString();
        if(target.isEmpty()) {
            try { const QString path=QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy/work/config.yaml"; auto root=YAML::LoadFile(path.toStdString()); auto groups=root["proxy-groups"]; if(groups && groups.IsSequence()) for(const auto &item:groups) if(item["name"] && item["url"] && QString::fromStdString(item["name"].as<std::string>())==group) {target=QString::fromStdString(item["url"].as<std::string>());break;} } catch(const std::exception &) {}
        }
        if(target.isEmpty()) target="https://www.gstatic.com/generate_204";
        return target;
    }
    void startTests(const QString &group,const QString &node=QString()) {
        QStringList names; if(!node.isEmpty())names<<node; else for(const auto &v:m_proxyData[group].toObject()["all"].toArray())names<<v.toString();
        names.removeDuplicates();
        QStringList accepted; for(const auto &name:names)if(!name.isEmpty() && !m_testing.contains(name)){m_testing.insert(name);m_errors.remove(name);accepted<<name;}
        if(accepted.isEmpty())return;
        renderGroups();for(const auto &card:m_cards){card.nodes->syncAnimation();if(card.nodes->isVisible())card.nodes->viewport()->repaint();}
        QTimer::singleShot(0,this,[this,group,accepted]{
        QFile file(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy/settings.json");QJsonObject settings;if(file.open(QIODevice::ReadOnly))settings=QJsonDocument::fromJson(file.readAll()).object();
        const int timeout=qBound(1,settings["delayTestTimeout"].toInt(5000),30000);m_concurrency=qBound(1,settings["delayTestConcurrency"].toInt(50),256);
        const QUrl url(testUrl(group));if(!url.isValid() || (url.scheme()!="http" && url.scheme()!="https")){for(const auto &name:accepted)m_testing.remove(name);renderGroups();showMessage(QStringLiteral("测速地址无效"));return;}
        QUrlQuery query;query.addQueryItem("url",url.toString());query.addQueryItem("timeout",QString::number(timeout));
        for(const auto &name:accepted)m_testQueue.enqueue({name,m_providers.value(name),query.toString(QUrl::FullyEncoded),timeout});
        runTests();
        });
    }
    void runTests() {
        while(m_activeTests<m_concurrency && !m_testQueue.isEmpty()) {
            auto task=m_testQueue.dequeue();++m_activeTests;
            const auto segment=[](const QString &s){return QString::fromLatin1(QUrl::toPercentEncoding(s));};
            const auto path=task.provider.isEmpty()?"/proxies/"+segment(task.name)+"/delay?"+task.query:"/providers/proxies/"+segment(task.provider)+"/"+segment(task.name)+"/healthcheck?"+task.query;
            request("GET",path,{},[this,task](QJsonObject result,QString error){--m_activeTests;m_testing.remove(task.name);m_errors[task.name]=error;m_results[task.name]=qMakePair(QDateTime::currentDateTimeUtc(),error.isEmpty()?result["delay"].toInt():0);renderGroups();runTests();},task.timeout+2000);
        }
    }
    void chooseNode(const QString &group,const QString &node) {
        auto info=m_proxyData[group].toObject();const auto type=info["type"].toString();
        if(m_selecting || type=="Relay" || type=="LoadBalance" || info["now"].toString()==node)return;
        m_selecting=true;request("PUT","/proxies/"+QString::fromLatin1(QUrl::toPercentEncoding(group)),{{"name",node}},[this](QJsonObject,QString error){m_selecting=false;showMessage(error.isEmpty()?QStringLiteral("节点已切换"):error);refreshProxies();});
    }
    void renderGroups() {
        QStringList order,names;for(const auto &v:m_proxyData["GLOBAL"].toObject()["all"].toArray())order<<v.toString();for(auto it=m_proxyData.begin();it!=m_proxyData.end();++it)if(!order.contains(it.key()))order<<it.key();for(const auto &name:order){auto obj=m_proxyData[name].toObject();if(obj["all"].isArray() && !obj["hidden"].toBool())names<<name;}
        if(names!=m_groupOrder){for(const auto &card:m_cards)delete card.frame;m_cards.clear();m_groupOrder=names;
            while(auto *item=m_groups->takeAt(0)){if(item->widget())delete item->widget();delete item;}
            for(const auto &name:names){
                auto *frame=new QFrame;frame->setObjectName("proxyGroupCard");auto *layout=new QVBoxLayout(frame);layout->setContentsMargins(6,5,6,5);layout->setSpacing(3);auto *row=new QHBoxLayout;row->setSpacing(4);
                auto *header=new QPushButton;header->setCheckable(true);header->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);header->setObjectName("proxy-group-header");header->setProperty("proxyGroup",name);header->setFixedHeight(24); QFont compactFont=header->font(); if(compactFont.pointSizeF()>0)compactFont.setPointSizeF(qMax(8.0,compactFont.pointSizeF()-1.0)); header->setFont(compactFont);row->addWidget(header,1);
                auto *automatic=new QPushButton(QStringLiteral("恢复自动"));automatic->setObjectName("automatic-policy-group");automatic->setFixedHeight(24);automatic->setFont(compactFont);row->addWidget(automatic);
                auto *test=new QPushButton(QStringLiteral("测速"));test->setObjectName("test-policy-group");test->setProperty("proxyGroup",name);test->setFixedHeight(24);test->setFont(compactFont);row->addWidget(test);layout->addLayout(row);
                auto *route=new QLabel;route->setTextFormat(Qt::PlainText);route->setWordWrap(true);route->setObjectName("proxy-group-route");route->setFont(compactFont);layout->addWidget(route);
                auto *nodes=new Party::NodeList;nodes->setObjectName("policy-group-nodes");nodes->setProperty("proxyGroup",name);nodes->setMinimumWidth(0);nodes->verticalScrollBar()->setFixedWidth(2);setupTransientScrollbar(nodes->verticalScrollBar());nodes->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);nodes->setAutoFillBackground(false);nodes->viewport()->setAutoFillBackground(false);layout->addWidget(nodes);
                bool expanded=m_expanded.contains(name)?m_expanded.value(name):name==names.first();header->setChecked(expanded);nodes->setVisible(expanded);
                m_cards.insert(name,{frame,header,route,test,automatic,nodes});m_groups->addWidget(frame);
                connect(header,&QPushButton::toggled,this,[this,name,nodes](bool checked){m_expanded[name]=checked;nodes->setVisible(checked);renderGroups();});
                connect(nodes,&QListWidget::itemClicked,this,[this,name](QListWidgetItem *item){chooseNode(name,item->data(Qt::UserRole).toString());});
                connect(nodes,&QListWidget::itemActivated,this,[this,name](QListWidgetItem *item){chooseNode(name,item->data(Qt::UserRole).toString());});
                connect(nodes,&Party::NodeList::delayClicked,this,[this,name](const QString &node){startTests(name,node);});
                connect(test,&QPushButton::clicked,this,[this,name]{startTests(name);});
                connect(automatic,&QPushButton::clicked,this,[this,name]{request("DELETE","/proxies/"+QString::fromLatin1(QUrl::toPercentEncoding(name)),{},[this](QJsonObject,QString error){if(!error.isEmpty())showMessage(error);refreshProxies();});});
            }m_groups->addStretch();
        }
        for(const auto &name:names){auto card=m_cards.value(name);auto info=m_proxyData[name].toObject();auto values=info["all"].toArray();const QString type=info["type"].toString();card.header->setText(QString(card.header->isChecked()?"▾  ":"▸  ")+info["displayName"].toString(name)+"  ·  "+type+QStringLiteral("  ·  %1 个").arg(values.size()));QStringList route;QSet<QString> visited;QString current=name;while(!current.isEmpty()){route<<current;if(visited.contains(current)){route<<QStringLiteral("循环引用");break;}visited.insert(current);auto step=m_proxyData[current].toObject();if(!step["all"].isArray())break;if(step["type"].toString()=="LoadBalance"){route<<QStringLiteral("按连接负载均衡");break;}if(step["type"].toString()=="Relay"){route<<QStringLiteral("链式转发");break;}current=step["now"].toString();if(current.isEmpty())route<<QStringLiteral("启动后显示出口");}card.route->setText(route.join(QString::fromUtf8(" → ")));card.automatic->setVisible(type=="URLTest" || type=="Fallback");
            if(!card.header->isChecked())continue;
            auto *list=card.nodes;bool same=list->count()==values.size();for(int i=0;same && i<values.size();++i)same=list->item(i)->data(Qt::UserRole).toString()==values[i].toString();
            int scroll=list->verticalScrollBar()->value();if(!same){list->setUpdatesEnabled(false);list->clear();}
            for(int i=0;i<values.size();++i){const QString node=values[i].toString();auto details=m_proxyData[node].toObject();auto history=details["history"].toArray();int delay=history.isEmpty()?-1:history.last().toObject()["delay"].toInt();if(m_results.contains(node)){auto measured=m_results.value(node);auto time=history.isEmpty()?QDateTime():QDateTime::fromString(history.last().toObject()["time"].toString(),Qt::ISODateWithMs);if(!time.isValid() || time<=measured.first)delay=measured.second;}
                auto *item=same?list->item(i):new QListWidgetItem(QIcon(Party::nodeFlagPath(node)),QString(),list);item->setData(Qt::UserRole,node);item->setData(Party::NodeActiveRole,info["now"].toString()==node);item->setData(Party::NodeTypeRole,details["type"].toString());item->setData(Party::NodeDelayRole,delay);item->setData(Party::NodeDisplayNameRole,Party::nodeDisplayName(node));item->setData(Party::NodeTestingRole,m_testing.contains(node));item->setData(Party::NodeTestErrorRole,m_errors.value(node));item->setToolTip(m_errors.value(node));
            }
            if(!same){list->doItemsLayout();list->verticalScrollBar()->setValue(scroll);list->setUpdatesEnabled(true);}list->syncAnimation();list->setFixedHeight(qBound(64,values.size()*Party::NodeCardHeight+8,8*Party::NodeCardHeight+8));
        }
        if(names.isEmpty() && m_groups->count()==0){m_groups->addWidget(new QLabel(QStringLiteral("没有可用的代理组")));m_groups->addStretch();}
    }
    struct GroupCard {QFrame *frame; QPushButton *header; QLabel *route; QPushButton *test; QPushButton *automatic; Party::NodeList *nodes;};
    struct TestTask {QString name;QString provider;QString query;int timeout;};
    QMap<QString,GroupCard> m_cards;QStringList m_groupOrder;QMap<QString,bool> m_expanded;QJsonObject m_proxyData,m_providerNodes;QMap<QString,QString> m_providers,m_errors;QMap<QString,QPair<QDateTime,int>> m_results;QSet<QString> m_testing;QQueue<TestTask> m_testQueue;int m_activeTests=0,m_concurrency=50;bool m_refreshing=false,m_selecting=false;
    std::function<void()> m_hideApplet; QNetworkAccessManager m_net; DSwitchButton *m_switch=nullptr; StatusLabel *m_status=nullptr; QWidget *m_content=nullptr; QVBoxLayout *m_groups=nullptr; bool m_updating=false,m_servicePolling=false,m_proxyBusy=false,m_coreRunningKnown=false,m_coreRunning=false; quint64 m_serviceGeneration=0; QTimer *m_messageTimer=nullptr; QString m_message,m_serviceError,m_coreError;
};
class ProxyIcon : public QWidget {
public: ProxyIcon(){setFixedSize(16,16);setAccessibleName(QStringLiteral("代理"));}
protected: void paintEvent(QPaintEvent *) override { QPainter p(this);p.setRenderHint(QPainter::Antialiasing);p.setPen(QPen(palette().color(QPalette::WindowText),1.3));p.drawEllipse(QRectF(1.5,1.5,13,13));p.drawArc(QRectF(4.5,1.5,7,13),0,5760);p.drawLine(QPointF(2,8),QPointF(14,8)); }
};
ProxyPlugin::ProxyPlugin(){connect(qApp,&QCoreApplication::aboutToQuit,this,[this]{delete m_panel.data();delete m_tip.data();delete m_icon.data();});}
ProxyPlugin::~ProxyPlugin(){delete m_panel.data();delete m_tip.data();delete m_icon.data();}
void ProxyPlugin::init(PluginProxyInterface *proxy){m_proxyInter=proxy;if(!pluginIsDisable())m_proxyInter->itemAdded(this,"dock-proxy");}
QWidget *ProxyPlugin::itemWidget(const QString &){if(!m_icon)m_icon=new ProxyIcon;return m_icon;}
QWidget *ProxyPlugin::itemTipsWidget(const QString &){if(!m_tip){m_tip=new QLabel(QStringLiteral("代理"));m_tip->setContentsMargins(8,4,8,4);}return m_tip;}
QWidget *ProxyPlugin::itemPopupApplet(const QString &){if(!m_panel)m_panel=new Panel([this]{if(m_proxyInter)m_proxyInter->requestSetAppletVisible(this,"dock-proxy",false);});return m_panel;}
bool ProxyPlugin::pluginIsDisable(){return m_proxyInter && m_proxyInter->getValue(this,"disabled",false).toBool();}
void ProxyPlugin::pluginStateSwitched(){if(!m_proxyInter)return;bool disabled=!pluginIsDisable();m_proxyInter->saveValue(this,"disabled",disabled);if(disabled)m_proxyInter->itemRemoved(this,"dock-proxy");else m_proxyInter->itemAdded(this,"dock-proxy");}
int ProxyPlugin::itemSortKey(const QString &){return m_proxyInter?m_proxyInter->getValue(this,"sort-key",8).toInt():8;}
void ProxyPlugin::setSortKey(const QString &,int order){if(m_proxyInter)m_proxyInter->saveValue(this,"sort-key",order);}

QIcon ProxyPlugin::icon(Dock::IconType, Dock::ThemeType) const {
    QPixmap pixmap(32, 32); pixmap.fill(Qt::transparent); QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing); painter.setPen(QPen(Qt::white, 2));
    painter.drawEllipse(QRectF(3, 3, 26, 26)); painter.drawArc(QRectF(9, 3, 14, 26), 0, 5760); painter.drawLine(QPointF(4, 16), QPointF(28, 16));
    return QIcon(pixmap);
}
bool ProxyPlugin::itemIsInContainer(const QString &) { return m_proxyInter && m_proxyInter->getValue(this, "in-container", false).toBool(); }
void ProxyPlugin::setItemIsInContainer(const QString &, bool container) { if (m_proxyInter) m_proxyInter->saveValue(this, "in-container", container); }

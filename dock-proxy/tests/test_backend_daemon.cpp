#include <QCoreApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QStandardPaths>
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (qEnvironmentVariableIsSet("DCC_TEST_DAEMON_FAIL")) return 1;
    const auto override=qgetenv("DCC_PROXY_DATA_DIR");
    const QString root=override.isEmpty()?QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)+"/dcc-proxy":QString::fromLocal8Bit(override);
    QFile pid(root+"/daemon.pid"); if(pid.open(QIODevice::WriteOnly)){pid.write(QByteArray::number(QCoreApplication::applicationPid()));pid.close();}
    QLocalServer server; if(!server.listen(root+"/service.sock"))return 2;
    bool running=false;
    QObject::connect(&server,&QLocalServer::newConnection,&app,[&] {
        while(auto *socket=server.nextPendingConnection()) {
            QObject::connect(socket,&QLocalSocket::readyRead,socket,[&,socket] {
                const auto object=QJsonDocument::fromJson(socket->readAll().trimmed()).object();
                const auto action=object["action"].toString();
                if(action=="start") {running=true; QFile marker(root+"/start-called"); if(marker.open(QIODevice::WriteOnly)){marker.write("yes");marker.close();}}
                if(action=="stop")running=false;
                socket->write(QJsonDocument(QJsonObject{{"running",running}}).toJson(QJsonDocument::Compact)+'\n');
                socket->flush();
            });
            QObject::connect(socket,&QLocalSocket::disconnected,socket,&QObject::deleteLater);
        }
    });
    QTimer::singleShot(8000,&app,&QCoreApplication::quit);
    return app.exec();
}

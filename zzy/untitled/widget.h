#ifndef WIDGET_H
#define WIDGET_H

#include <QtWidgets>
#include <winsock2.h>
#include "showdate.h"
#include "facerecognizerwidget.h"
#include "resourcedefines.h"
#include "globalval.h"
#include "mqtthandler.h"
#include "historyrecordwidget.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QTimer>
#include "showdate.h"
#include "controlcwidget.h"

namespace Ui {
class Widget;
}

class Widget : public QWidget
{
    Q_OBJECT

public:
    explicit Widget(QWidget *parent = nullptr);
    ~Widget();

private slots:
    //切换界面
    void on_listWidget_currentRowChanged(int currentRow);
    //搜索设备
    void on_searchbutton_clicked();
    //UDP接收
    void onReadyRead();
    // 定时发送广播
    void sendBroadcastTimer();

    void handleMqttDataUp(const QByteArray &payload);

    void onTcpConnected();          // TCP连接成功
    void onTcpDisconnected();       // TCP断开连接
    void onTcpError(QAbstractSocket::SocketError error); // TCP错误
    void onTcpReadyRead();          // TCP接收数据
    void on_upgradebutton_clicked();

signals:

private:
    Ui::Widget *ui;
    QTimer *broadcastTimer;
    QUdpSocket *udpsocket;
    QTcpSocket *tcpsocket;
    QHostAddress senderAddr; // 发送方（设备）IP
    quint16 senderPort;      // 发送方端口

    ShowDate *showDateWidget = nullptr;
    ControlCWidget *controlWidget = nullptr;
    FaceRecognizerWidget *facerecognizerwidget = nullptr;
    HistoryRecordWidget *historyrecordwidget = nullptr;
    bool IsMqttConnected = false; // 标记MQTT是否连接成功
    bool isTcpConnected = false;

    void initTcpClient();
};

#endif // WIDGET_H

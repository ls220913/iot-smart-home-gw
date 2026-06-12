#include "widget.h"
#include "ui_widget.h"

Widget::Widget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::Widget)
{
    ui->setupUi(this);
    showDateWidget = new ShowDate(this);
    controlWidget = new ControlCWidget(this);
    facerecognizerwidget = new FaceRecognizerWidget(this);
    historyrecordwidget = new HistoryRecordWidget(this);
    QPalette pal = this->palette();
    pal.setBrush(QPalette::Background,QBrush(QPixmap(RES_BACKGROUND)));
    setPalette(pal);

    ui->stackedWidget->addWidget(showDateWidget);
    ui->stackedWidget->addWidget(controlWidget);
    ui->stackedWidget->addWidget(facerecognizerwidget);
    ui->stackedWidget->addWidget(historyrecordwidget);
    ui->stackedWidget->setCurrentIndex(0);
    udpsocket=new QUdpSocket(this);
    tcpsocket=new QTcpSocket(this);
    broadcastTimer = new QTimer(this);
    initTcpClient();
    bool bindOk = udpsocket->bind(QHostAddress::Any,8080,QUdpSocket::ShareAddress);
    if (!bindOk) {
        qDebug() << "[Widget] UDP端口绑定失败：" << udpsocket->errorString();
    } else {
        qDebug() << "[Widget] UDP端口8080绑定成功，等待接收数据...";
    }

    connect(broadcastTimer, &QTimer::timeout, this, &Widget::sendBroadcastTimer);
    connect(udpsocket, &QUdpSocket::readyRead, this, &Widget::onReadyRead);
    connect(facerecognizerwidget,&FaceRecognizerWidget::opendoor,controlWidget,&ControlCWidget::ReFaceSign);
}

Widget::~Widget()
{
    if (tcpsocket->isOpen()) {
        tcpsocket->disconnectFromHost();
    }
    delete ui;
}

void Widget::initTcpClient()
{
    // TCP连接成功
    connect(tcpsocket, &QTcpSocket::connected, this, &Widget::onTcpConnected);
    // TCP断开连接
    connect(tcpsocket, &QTcpSocket::disconnected, this, &Widget::onTcpDisconnected);
    // TCP错误
    connect(tcpsocket, SIGNAL(error(QAbstractSocket::SocketError)),
            this, SLOT(onTcpError(QAbstractSocket::SocketError)));
    // TCP接收数据（升级响应）
    connect(tcpsocket, &QTcpSocket::readyRead, this, &Widget::onTcpReadyRead);
}

// TCP连接成功
void Widget::onTcpConnected()
{
    isTcpConnected = true;
    qDebug() << "[TCP] 连接设备成功：" << senderAddr.toString() << ":" << senderPort;
    // 更新状态标签（在线）
    ui->label_status->setText(QString("设备：在线"));
}

// TCP断开连接
void Widget::onTcpDisconnected()
{
    isTcpConnected = false;
    qDebug() << "[TCP] 与设备断开连接";
    // 更新状态标签（离线）
    ui->label_status->setText(QString("设备：离线"));
}

// TCP错误处理
void Widget::onTcpError(QAbstractSocket::SocketError error)
{
    isTcpConnected = false;
    QString errorMsg = QString("[TCP] 连接错误：%1").arg(tcpsocket->errorString());
    qDebug() << errorMsg;
    // 更新状态标签（错误）
    ui->label_status->setText(QString("设备：离线"));
    QMessageBox::critical(this, "TCP错误", errorMsg);
}

// TCP接收数据
void Widget::onTcpReadyRead()
{
    QByteArray recvData = tcpsocket->readAll();
    QString recvStr = QString::fromUtf8(recvData).trimmed();
    qDebug() << "[TCP] 接收设备响应：" << recvStr;

    if (recvStr == "UPGRADE_SUCCESS") {
        QMessageBox::information(this, "升级成功", "设备升级成功！");
    } else if (recvStr == "UPGRADE_FAILED") {
        QMessageBox::critical(this, "升级失败", "设备升级指令执行失败，请重试！");
    }
}
void Widget::on_listWidget_currentRowChanged(int currentRow)
{
    ui->stackedWidget->setCurrentIndex(currentRow);
}

void Widget::on_searchbutton_clicked()
{
    broadcastTimer->stop();
    QByteArray sendData = QString(SEARCH_CMD).toUtf8();
    qint64 sendLen = udpsocket->writeDatagram(sendData, QHostAddress::Broadcast, 8888);
    if (sendLen == -1) {
        qDebug() << "[Widget] 广播发送失败：" << udpsocket->errorString();
    } else {
        qDebug() << "[Widget] 发送广播成功，数据：" << SEARCH_CMD;
        ui->label_status->setText("正在搜索设备...");
        broadcastTimer->start(3000);  // 3秒重复发送
    }
}

void Widget::onReadyRead()
{
    while (udpsocket->hasPendingDatagrams()) {
        QByteArray recvData;
        recvData.resize(udpsocket->pendingDatagramSize());
        // 读取数据
        qint64 readLen = udpsocket->readDatagram(recvData.data(), recvData.size(), &senderAddr, &senderPort);
        if (readLen == -1) {
            qDebug() << "读取数据失败：" << udpsocket->errorString();
            continue;
        }
        QString recvStr = QString::fromUtf8(recvData).trimmed();
        if (recvStr != SEARCH_CMD) {
            QString tipMsg = QString("设备已连接！\nIP地址：%1\n端口号：%2!")
                    .arg(senderAddr.toString())
                    .arg(senderPort);
            QMessageBox::information(this, "设备连接成功", tipMsg);
            broadcastTimer->stop();

            ui->label_status->setText(QString("设备：在线"));
            if (tcpsocket->isOpen()) {
                tcpsocket->disconnectFromHost();
            }
            tcpsocket->connectToHost(senderAddr, senderPort);
            if(GlobaLVal::mqtt){
                GlobaLVal::mqtt->disconnectFromHost();
                delete GlobaLVal::mqtt;
                GlobaLVal::mqtt = nullptr;
            }
            GlobaLVal::mqtt = new MqttHandler(this);
            GlobaLVal::mqtt->setHost(QHostAddress(senderAddr));
            GlobaLVal::mqtt->setPort(MQTT_BROKER_PORT);
            GlobaLVal::mqtt->connectToHost();
            connect(GlobaLVal::mqtt, &MqttHandler::dataUpSignal,
                                this, &Widget::handleMqttDataUp,
                                Qt::UniqueConnection);
        }
    }
}
void Widget::sendBroadcastTimer()
{
    QByteArray sendData = QString(SEARCH_CMD).toUtf8();
    udpsocket->writeDatagram(sendData, QHostAddress::Broadcast, 8888);
}

void Widget::handleMqttDataUp(const QByteArray &payload)
{
    QJsonParseError jsonErr;
        QJsonDocument jsonDoc = QJsonDocument::fromJson(payload, &jsonErr);
        if (jsonErr.error != QJsonParseError::NoError || !jsonDoc.isObject()) {
            qDebug() << "[Widget] MQTT数据解析失败：" << jsonErr.errorString() << " 原始数据：" << payload;
            return;
        }
        QJsonObject dataObj = jsonDoc.object();

        // 2. 提取设备开关状态
        bool lamp = dataObj["lamp"].toBool();
        bool light = dataObj["light"].toBool();
        bool sound = dataObj["buzz"].toBool();
        bool fan = dataObj["fan"].toBool();
        bool door = dataObj["motor"].toBool();
        controlWidget->setDeviceState(lamp, light, sound, fan, door);

        // 3. 提取传感器数据
        showDateWidget->onSensorDataReceived(payload);

        qDebug() << "[Widget] MQTT数据分发完成";
}

void Widget::on_upgradebutton_clicked()
{
    if (!isTcpConnected) {
        QMessageBox::warning(this, "升级失败", "TCP未连接设备，无法发送升级指令！");
        return;
    }

    int ret = QMessageBox::question(this, "确认升级", "是否发送升级指令给设备？",
                                    QMessageBox::Yes | QMessageBox::No);
    if (ret != QMessageBox::Yes) {
        return;
    }

    QByteArray upgradeData = QString(UPGRADE_CMD).toUtf8();
    qint64 sendLen = tcpsocket->write(upgradeData);
    if (sendLen == -1) {
        qDebug() << "[TCP] 升级指令发送失败：" << tcpsocket->errorString();
        QMessageBox::critical(this, "发送失败", "升级指令发送失败：" + tcpsocket->errorString());
    } else {
        qDebug() << "[TCP] 升级指令发送成功：" << UPGRADE_CMD;
        QMessageBox::information(this, "发送成功", "升级指令已发送，等待设备响应...");
    }

}

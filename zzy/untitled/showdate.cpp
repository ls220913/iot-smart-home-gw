#include "showdate.h"
#include "ui_showdate.h"

ShowDate::ShowDate(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ShowDate),
    msgId(1)
{
    ui->setupUi(this);
    setTemperatureValue(0.0);
    setHumidityValue(0.0);
    setVoltageValue(0.0);
    setIlluminanceValue(0.0);
    ui->refreshbutton->setEnabled(false);
}

ShowDate::~ShowDate()
{
    delete ui;
}
// 设置温度值
void ShowDate:: setTemperatureValue(double value) {
    ui->temperature_Number->display(value);
}

// 设置湿度值
void ShowDate:: setHumidityValue(double value) {
    ui->humidity_Number->display(value);
}

// 设置电压值
void ShowDate::setVoltageValue(double value) {
    ui->voltage_Number->display(value);
}

// 设置光照值
void ShowDate::setIlluminanceValue(int value) {
    ui->illuminance_Number->display(value);
}

// 获取当前温度值
double ShowDate:: getTemperatureValue() const {
    return ui->temperature_Number->value();
}

// 获取当前湿度值
double ShowDate:: getHumidityValue() const {
    return ui->humidity_Number->value();
}

// 获取当前电压值
double ShowDate:: getVoltageValue() const {
    return ui->voltage_Number->value();
}

// 获取当前光照值
int ShowDate:: getIlluminanceValue() const {
    return ui->illuminance_Number->value();
}


void ShowDate::onSensorDataReceived(const QByteArray &payload)
{
    QJsonObject dataobj;
    if (!parseSensorData(payload, dataobj)) {
        qDebug() << "[ShowDate] 传感器数据解析失败，原始数据：" << payload;
        return;
    }
    qDebug() << "[ShowDate] 传感器数据解析成功：" << dataobj;

    // 解析温湿度、电压
    double tem = dataobj["tem"].toDouble();
    double hum = dataobj["hum"].toDouble();
    double volt = dataobj["volt"].toDouble();
    int illuminance = dataobj["L"].toInt();
    setTemperatureValue(tem);
    setHumidityValue(hum);
    setVoltageValue(volt);
    setIlluminanceValue(illuminance);

    bool saveOk = saveSensorDataToDB(tem, hum, volt, illuminance);
    if (saveOk) {
        qDebug() << "[ShowDate] 传感器数据已保存到数据库 - 温度：" << tem << " 湿度：" << hum << " 电压：" << volt<< " 光照：" << illuminance;
    } else {
        qDebug() << "[ShowDate] 传感器数据保存到数据库失败！";
    }

    qDebug() << "[ShowDate] 数据更新 - 温度：" << tem << " 湿度：" << hum << " 电压：" << volt<< " 光照：" << illuminance;
}

bool ShowDate::parseSensorData(const QByteArray &payload, QJsonObject &result)
{
    QJsonParseError jsonErr;
    QJsonDocument json_doc = QJsonDocument::fromJson(payload, &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !json_doc.isObject()) {
        return false;
    }
    result = json_doc.object();
    return true;
}

bool ShowDate::saveSensorDataToDB(double temp, double humi, double volt, int L)
{
    QString dataContent = QString("温度:%1,湿度:%2,电压:%3,光照:%4")
            .arg(temp, 0, 'f', 2)
            .arg(humi, 0, 'f', 2)
            .arg(volt, 0, 'f', 2)
            .arg(L);

    // 调用数据库单例保存数据
    qDebug() << "[ShowDate] "<<dataContent;
    return DataBaseManger::getInstance().saveData(dataContent);
}

void ShowDate::publishModelCmd(const int &type,const int &mode)
{
    if (!GlobaLVal::mqtt) {
        QMessageBox::warning(this,
                             tr("设备连接异常"),
                             tr("未连接设备，请先与设备建立连接"),
                             QMessageBox::Ok);
        return;
    }
    if (!GlobaLVal::mqtt->isConnected()) {
        qWarning() << "[ShowDate] MQTT未连接，发布失败";
        return;
    }

    // 构造控制指令JSON
    QJsonObject cmdobj;
    cmdobj["type"] = type;
    cmdobj["mode"] = mode;               // 模式类型

    // 转换为JSON字节数组
    QJsonDocument doc(cmdobj);
    QByteArray payload = doc.toJson(QJsonDocument::Compact);
     // 构造MQTT消息（目标Topic + 载荷）
    QMQTT::Message msg(msgId,
                       TOPIC_CTL_DOWN,
                       payload);
    msg.setQos(1);// QoS=1，确保消息至少送达一次

    // 直接调用全局MQTT的publish
    GlobaLVal::mqtt->publish(msg);
    msgId++;
    qDebug() << "[ControlCWidget] 发布模式切换指令：" << mode << " | " << payload;
}

void ShowDate::on_comboBox_currentIndexChanged(const QString &arg1)
{
    bool isRefresh = (arg1 == "手动刷新");
    ui->refreshbutton->setEnabled(isRefresh);
    if (arg1 == "周期刷新") {
        publishModelCmd(1,0); // 周期上报模式
    } else if (arg1 == "对比模式") {
        publishModelCmd(1,1); // 对比模式
    } else if (arg1 == "手动刷新") {
        publishModelCmd(1,2); // 手动刷新模式
    }

    qDebug() << "[ShowDate] 切换到模式：" << arg1
             << " | 刷新按钮状态：" << (isRefresh ? "启用" : "禁用");
}

void ShowDate::on_refreshbutton_clicked()
{
    publishModelCmd(2,-1);
    qDebug() << "[ShowDate] 手动刷新按钮被点击，触发数据刷新";
}

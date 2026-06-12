#include "controlcwidget.h"
#include "ui_controlcwidget.h"
ControlCWidget::ControlCWidget(QWidget *parent) :
    QWidget(parent),
    ui(new Ui::ControlCWidget),
    msgId(1)
{
    ui->setupUi(this);
}

ControlCWidget::~ControlCWidget()
{
    delete ui;
}

void ControlCWidget::publishControlCmd(const QString &cmd, const QJsonObject &params)
{
    if (!GlobaLVal::mqtt) {
        QMessageBox::warning(this,
                             tr("设备连接异常"),
                             tr("未连接设备，请先与设备建立连接"),
                             QMessageBox::Ok);
        return;
    }
    if (!GlobaLVal::mqtt->isConnected()) {
        qWarning() << "[ControlCWidget] MQTT未连接，发布失败";
        return;
    }

    // 构造控制指令JSON
    QJsonObject cmdobj;
    cmdobj["type"] = 0;
    cmdobj["cmd"] = params;// 指令参数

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
    qDebug() << "[ControlCWidget] 发布控制指令：" << cmd << " | " << payload;
}

void ControlCWidget::setDeviceState(bool lamp, bool light, bool sound, bool fan, bool door)
{
    // 更新台灯状态
    lampclicked = lamp;
    ui->lampbutton->setIcon(QIcon(lamp ? RES_LAMP_ON : RES_LAMP_OFF));
    ui->lamplabel->setText(lamp ? "台灯：开" : "台灯：关");

    // 更新客厅灯状态
    lightclicked = light;
    ui->lightbutton->setIcon(QIcon(lightclicked ? RES_LIGHT_ON : RES_LIGHT_OFF));
    ui->lightlabel->setText(light ? "灯光：开" : "灯光：关");

    // 更新音响状态
    soundclicked = sound;
    ui->soundbutton->setIcon(QIcon(soundclicked ? RES_SOUND_ON : RES_SOUND_OFF));
    ui->soundlabel->setText(sound ? "音响：开" : "音响：关");

    // 更新风扇状态
    fanclicked = fan;
    ui->fanbutton->setIcon(QIcon(fanclicked ? RES_FAN_ON : RES_FAN_OFF));
    ui->fanlabel->setText(fan ? "风扇：开" : "风扇：关");

    // 更新门状态
    doorclicked = door;
    ui->doorbutton->setIcon(QIcon(doorclicked ? RES_DOOR_OPEN : RES_DOOR_CLOSED));
    ui->doorlabel->setText(fan ? "门：开" : "门：关");

    qDebug() << "[ControlCWidget] 设备状态更新 - lamp:" << lamp
             << " lamp:" << lamp << " light:" << light << " sound:" << sound << " fan:" << fan<< " door:" << door;
}
void ControlCWidget::on_fanbutton_clicked()
{
    fanclicked = !fanclicked;
//    ui->fanbutton->setIcon(QIcon(fanclicked ? RES_FAN_ON : RES_FAN_OFF));
//    ui->fanlabel->setText(fanclicked ? "风扇：开" : "风扇：关");
    QJsonObject params;
    params["fan"] = fanclicked ? true : false;
    publishControlCmd("set_switch", params); // 风扇设备ID：fan

}

void ControlCWidget::on_lightbutton_clicked()
{
    lightclicked = !lightclicked;
//    ui->lightbutton->setIcon(QIcon(lightclicked ? RES_LIGHT_ON : RES_LIGHT_OFF));
//    ui->lightlabel->setText(lightclicked ? "灯：开" : "灯：关");
    QJsonObject params;
    params["light"] = lightclicked ? true : false;
    publishControlCmd("set_switch", params); // 灯光设备ID：light
}

void ControlCWidget::on_doorbutton_clicked()
{
    doorclicked = !doorclicked;
//    ui->doorbutton->setIcon(QIcon(doorclicked ? RES_DOOR_OPEN : RES_DOOR_CLOSED));
//    ui->doorlabel->setText(doorclicked ? "门：开" : "门：关");
    QJsonObject params;
    params["motor"] = doorclicked ? true : false;
    publishControlCmd("set_switch", params); // 门设备ID：door
}

void ControlCWidget::on_soundbutton_clicked()
{
    soundclicked = !soundclicked;
//    ui->soundbutton->setIcon(QIcon(soundclicked ? RES_SOUND_ON : RES_SOUND_OFF));
//    ui->soundlabel->setText(soundclicked ? "音响：开" : "音响：关");
    QJsonObject params;
    params["buzz"] = soundclicked ? true : false;
    publishControlCmd("set_switch", params); // 音响设备ID：sound
}

void ControlCWidget::on_lampbutton_clicked()
{
    lampclicked = !lampclicked;
//    ui->lampbutton->setIcon(QIcon(lampclicked ? RES_LAMP_ON : RES_LAMP_OFF));
//    ui->lamplabel->setText(lampclicked ? "台灯：开" : "台灯：关");
    QJsonObject params;
    params["lamp"] = lampclicked ? true : false;
    publishControlCmd("set_switch", params); // 台灯设备ID：lamp
}

void ControlCWidget::ReFaceSign()
{
    QJsonObject params1;
    params1["motor"] = true;
    params1["buzz"] = true;
    publishControlCmd("set_switch", params1);

    QTimer::singleShot(3000, this, [this]() {
    QJsonObject closeParams1;
    closeParams1["buzz"] = false;
    closeParams1["motor"] = false;
    publishControlCmd("set_switch", closeParams1);
    });
}

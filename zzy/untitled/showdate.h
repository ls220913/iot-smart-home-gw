#ifndef SHOWDATE_H
#define SHOWDATE_H

#include <QWidget>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QDebug>
#include <QMessageBox>
#include <QTimer>
#include "globalval.h"
#include "resourcedefines.h"
#include "databasemanger.h"

namespace Ui {
class ShowDate;
}

class ShowDate : public QWidget
{
    Q_OBJECT

public:
    explicit ShowDate(QWidget *parent = nullptr);
    ~ShowDate();
    void publishModelCmd(const int &type,const int &mode);

    // 设置温度值
    void setTemperatureValue(double value);

    // 设置湿度值
    void setHumidityValue(double value);

    // 设置电压值
    void setVoltageValue(double value);

    // 设置光照值
    void setIlluminanceValue(int value);

    // 获取当前温度值
    double getTemperatureValue() const ;

    // 获取当前湿度值
    double getHumidityValue() const ;

    // 获取当前电压值
    double getVoltageValue() const ;

    // 获取当前光照值
    int getIlluminanceValue() const ;

    // 处理传感器数据
    void onSensorDataReceived(const QByteArray &payload);
private slots:
    // 处理传感器数据

    void on_comboBox_currentIndexChanged(const QString &arg1);

    void on_refreshbutton_clicked();

private:
    bool parseSensorData(const QByteArray &payload, QJsonObject &result);
    bool saveSensorDataToDB(double temp, double humi, double volt, int L);
    Ui::ShowDate *ui;
    quint16 msgId;
};

#endif // SHOWDATE_H

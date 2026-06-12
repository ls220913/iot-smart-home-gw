#ifndef HISTORYRECORDWIDGET_H
#define HISTORYRECORDWIDGET_H

#include <QWidget>
#include <QList>
#include <QMessageBox>
#include <QDebug>
#include <algorithm>
#include "databasemanger.h"
#include "qcustomplot.h"

struct SensorData {
    double temp;   // 温度
    double humi;   // 湿度
    double volt;   // 电压
    int light;  // 光照
};


namespace Ui {
class HistoryRecordWidget;
}

class HistoryRecordWidget : public QWidget
{
    Q_OBJECT

public:
    explicit HistoryRecordWidget(QWidget *parent = nullptr);
    ~HistoryRecordWidget();

private slots:
    void on_pushButton_clicked();

private:
    Ui::HistoryRecordWidget *ui;
    QCustomPlot *plotTemp;   // 温度图表
    QCustomPlot *plotHumi;   // 湿度图表
    QCustomPlot *plotVolt;   // 电压图表
    QCustomPlot *plotLight;  // 光照图表
    QList<SensorData> latestData;
    QList<QDateTime> dataTimeList;
    bool parseSensorContent(const QString &content, double &temp, double &humi, double &volt, int &light);
    // 初始化图表
    void initSinglePlot(QCustomPlot *plot, const QString &title, const QString &yLabel, const QPen &pen);
    // 更新图表数据
    void updateSinglePlot(QCustomPlot *plot, const QVector<double> &xData, const QVector<double> &yData);
};

#endif // HISTORYRECORDWIDGET_H

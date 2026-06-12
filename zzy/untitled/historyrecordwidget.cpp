#include "historyrecordwidget.h"
#include "ui_historyrecordwidget.h"

HistoryRecordWidget::HistoryRecordWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::HistoryRecordWidget)
    , plotTemp(new QCustomPlot(this))
    , plotHumi(new QCustomPlot(this))
    , plotVolt(new QCustomPlot(this))
    , plotLight(new QCustomPlot(this))
{
    ui->setupUi(this);
    QVBoxLayout *layoutTemp = new QVBoxLayout(ui->plotContainer);
    layoutTemp->setContentsMargins(0, 0, 0, 0);
    layoutTemp->addWidget(plotTemp);
    // 湿度图表 - plotContainer_2
    QVBoxLayout *layoutHumi = new QVBoxLayout(ui->plotContainer_2);
    layoutHumi->setContentsMargins(0, 0, 0, 0);
    layoutHumi->addWidget(plotHumi);
    // 电压图表 - plotContainer_3
    QVBoxLayout *layoutVolt = new QVBoxLayout(ui->plotContainer_3);
    layoutVolt->setContentsMargins(0, 0, 0, 0);
    layoutVolt->addWidget(plotVolt);
    // 光照图表 - plotContainer_4
    QVBoxLayout *layoutLight = new QVBoxLayout(ui->plotContainer_4);
    layoutLight->setContentsMargins(0, 0, 0, 0);
    layoutLight->addWidget(plotLight);

    // 初始化每个图表
    initSinglePlot(plotTemp, "温度", "温度 (°C)", QPen(Qt::red, 2));
    initSinglePlot(plotHumi, "湿度", "湿度 (%)", QPen(Qt::blue, 2));
    initSinglePlot(plotVolt, "电压", "电压 (V)", QPen(Qt::green, 2));
    initSinglePlot(plotLight, "光照", "光照 (lux)", QPen(Qt::magenta, 2));
}

HistoryRecordWidget::~HistoryRecordWidget()
{
    delete plotTemp;
    delete plotHumi;
    delete plotVolt;
    delete plotLight;
    delete ui;
}

// 初始化图表
void HistoryRecordWidget::initSinglePlot(QCustomPlot *plot, const QString &title, const QString &yLabel, const QPen &pen)
{
    // 图表标题
    plot->plotLayout()->insertRow(0);
    plot->plotLayout()->addElement(0, 0, new QCPPlotTitle(plot, title));

    // X轴：时间轴
    plot->xAxis->setTickLabelType(QCPAxis::ltDateTime);
    plot->xAxis->setDateTimeFormat("yyyy-MM-dd\nHH:mm:ss");
    plot->xAxis->setLabel("记录时间");
    // Y轴：对应数据标签
    plot->yAxis->setLabel(yLabel);

    // 创建单条折线
    plot->addGraph();
    plot->graph(0)->setPen(pen);
    plot->graph(0)->setName(yLabel);

    // 显示图例
    plot->legend->setVisible(true);
    plot->legend->setFont(QFont("Arial", 9));

    // 启用鼠标交互
    plot->setInteractions(QCP::iRangeDrag | QCP::iRangeZoom | QCP::iSelectPlottables);

}

// 解析传感器content字符串（格式：temp:25.5,humi:60.2,volt:3.3,light:800）
bool HistoryRecordWidget::parseSensorContent(const QString &content, double &temp, double &humi, double &volt, int &light)
{
    if (content.isEmpty()) {
        qDebug() << "[解析失败] 数据内容为空";
        return false;
    }

    // 第一步：清理字符串（移除两端引号、空格）
    QString cleanContent = content.trimmed()
                                  .replace("\"", "")  // 移除双引号
                                  .replace("'", "");   // 移除单引号（防止有其他引号）

    // 第二步：拆分字段
    QStringList parts = cleanContent.split(",");
    if (parts.size() != 4) {
        qDebug() << "[解析失败] 数据格式错误，应为4个字段：" << content;
        return false;
    }

    // 第三步：通用拆分函数（兼容中文/英文冒号）
    auto getValue = [](const QString &part) -> QString {
        QString val = part.trimmed();
        // 优先匹配中文冒号，再匹配英文冒号
        if (val.contains("：")) {
            val = val.split("：").last().trimmed();
        } else if (val.contains(":")) {
            val = val.split(":").last().trimmed();
        } else {
            val = ""; // 无冒号，解析失败
        }
        return val;
    };

    // 第四步：提取并转换数值
    bool ok1 = false, ok2 = false, ok3 = false, ok4 = false;
    temp = getValue(parts[0]).toDouble(&ok1);       // 温度（浮点数）
    humi = getValue(parts[1]).toDouble(&ok2);       // 湿度（浮点数）
    volt = getValue(parts[2]).toDouble(&ok3);       // 电压（浮点数）
    // 光照是0.00（浮点数），先转double再转int
    double lightDouble = getValue(parts[3]).toDouble(&ok4);
    light = static_cast<int>(lightDouble);

    // 第五步：校验转换结果
    if (!ok1 || !ok2 || !ok3 || !ok4) {
        qDebug() << "[解析失败] 数值转换错误：" << content;
        qDebug() << "  拆分结果：" << getValue(parts[0]) << "," << getValue(parts[1]) << ","
                 << getValue(parts[2]) << "," << getValue(parts[3]);
        return false;
    }

    return true;
}

// 更新折线图数据
void HistoryRecordWidget::updateSinglePlot(QCustomPlot *plot, const QVector<double> &xData, const QVector<double> &yData)
{
    plot->graph(0)->setData(xData, yData);
    // 重新计算坐标轴范围
    plot->xAxis->rescale();
    plot->yAxis->rescale();
    // 刷新图表
    plot->replot();
}

// 刷新按钮点击事件
void HistoryRecordWidget::on_pushButton_clicked()
{
    // 清空旧数据
    latestData.clear();
    dataTimeList.clear();

    // 1. 从数据库读取所有记录
    QList<DateRecord> dbRecords = DataBaseManger::getInstance().getAllRecords();
    if (dbRecords.isEmpty()) {
        QMessageBox::warning(this, "警告", "数据库中无历史记录");
        return;
    }

    const int MAX_RECORDS = 20;
    if (dbRecords.size() > MAX_RECORDS) {
        dbRecords = dbRecords.mid(0, MAX_RECORDS);
    }

    // 反转列表
    std::reverse(dbRecords.begin(), dbRecords.end());

    // 解析每条记录
    int validCount = 0;
    for (const DateRecord &record : dbRecords) {
        double temp, humi, volt;
        int light;
        if (parseSensorContent(record.content, temp, humi, volt, light)) {
            SensorData data{temp, humi, volt, light};
            latestData.append(data);
            dataTimeList.append(record.createTime);
            validCount++;
        }
    }

    if (latestData.isEmpty() || dataTimeList.isEmpty()) {
        QMessageBox::information(this, "提示", "暂无有效传感器数据");
        return;
    }

    QVector<double> xData(latestData.size());
    QVector<double> tempData(latestData.size());
    QVector<double> humiData(latestData.size());
    QVector<double> voltData(latestData.size());
    QVector<double> lightData(latestData.size());

    for (int i = 0; i < latestData.size(); ++i) {
        xData[i] = dataTimeList[i].toTime_t();
        tempData[i] = latestData[i].temp;
        humiData[i] = latestData[i].humi;
        voltData[i] = latestData[i].volt;
        lightData[i] = latestData[i].light;
    }

    // 分别更新四个图表
    updateSinglePlot(plotTemp, xData, tempData);
    updateSinglePlot(plotHumi, xData, humiData);
    updateSinglePlot(plotVolt, xData, voltData);
    updateSinglePlot(plotLight, xData, lightData);

    QMessageBox::information(this, "刷新完成",
        QString("共读取最新 %1 条记录，其中有效数据 %2 条")
        .arg(dbRecords.size()).arg(validCount));
}

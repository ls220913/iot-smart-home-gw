#ifndef CONTROLCWIDGET_H
#define CONTROLCWIDGET_H

#include <QWidget>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QDebug>
#include <QMessageBox>
#include "globalval.h"
#include "resourcedefines.h"

namespace Ui {
class ControlCWidget;
}

class ControlCWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ControlCWidget(QWidget *parent = nullptr);
    ~ControlCWidget();
    void publishControlCmd(const QString &cmd, const QJsonObject &params);
    void setDeviceState(bool lamp, bool light, bool sound, bool fan, bool door);
public slots:
    void ReFaceSign();

private slots:
    void on_fanbutton_clicked();

    void on_lightbutton_clicked();

    void on_doorbutton_clicked();

    void on_soundbutton_clicked();

    void on_lampbutton_clicked();

private:
    Ui::ControlCWidget *ui;
    bool fanclicked = false;
    bool lightclicked = false;
    bool lampclicked = false;
    bool doorclicked = false;
    bool soundclicked = false;
    quint16 msgId;
};

#endif // CONTROLCWIDGET_H

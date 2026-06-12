#ifndef GLOBALVAL_H
#define GLOBALVAL_H

#include <QObject>
#include "mqtthandler.h"
/**
 * @brief 此类只处理全局变量
 */
class GlobaLVal
{
public:
    GlobaLVal();
    static MqttHandler *mqtt;


};

#endif // GLOBALVAL_H

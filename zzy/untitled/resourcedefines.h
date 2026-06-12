#ifndef RESOURCEDEFINES_H
#define RESOURCEDEFINES_H

// 背景图
#define RES_BACKGROUND  ":/picture/background.png"

// 门相关图标
#define RES_DOOR_CLOSED ":/picture/closedoor.png"
#define RES_DOOR_OPEN   ":/picture/opendoor.png"

// 风扇相关图标
#define RES_FAN_OFF     ":/picture/fan_off.png"
#define RES_FAN_ON      ":/picture/fan_on.png"

// 灯光相关图标
#define RES_LIGHT_OFF   ":/picture/light_off.png"
#define RES_LIGHT_ON    ":/picture/light_on.png"

// 台灯相关图标
#define RES_LAMP_OFF   ":/picture/lamp_off.png"
#define RES_LAMP_ON    ":/picture/lamp_on.png"

// 声音相关图标
#define RES_SOUND_OFF   ":/picture/sound_off.png"
#define RES_SOUND_ON    ":/picture/sound_on.png"

// MQTT 主题
#define TOPIC_DATA_UP       "/app/data/up"
#define TOPIC_DATA_DOWN     "/app/data/down"
#define TOPIC_CTL_UP        "/app/control/up"
#define TOPIC_CTL_DOWN      "/app/command"

// 搜索指令
#define SEARCH_CMD "DEVICE_DISCOVER"
// 升级指令
#define UPGRADE_CMD "OTA_UPGRADE_START"
// 升级成功指令
#define UPGRADE_SUCCESS_CMD "DEVICE_UPGRADE"
// MQTT Broker地址
#define MQTT_BROKER_HOST    "192.168.43.6"
// MQTT端口
#define MQTT_BROKER_PORT    1883

//=====================视频流=====================
// 本地绑定端口
#define UDP_BIND_PORT       8888
// 服务端IP
#define UDP_SERVER_IP       "192.168.43.8"
// 请求视频流指令
#define UDP_CMD_GET_STREAM  "get_stream"
// 停止视频流指令
#define UDP_CMD_STOP_STREAM  "stop_stream"


#endif // RESOURCEDEFINES_H

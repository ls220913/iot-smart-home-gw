// mq_common.h
#ifndef MQ_COMMON_H
#define MQ_COMMON_H

#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>

#define MAX_MSG_SIZE 256
#define MSG_KEY 0x1234

// 消息类型定义
#define MSG_TYPE_MQTT_TO_TCP 1    // MQTT进程向TCP进程发送消息
#define MSG_TYPE_TCP_TO_MQTT 2    // TCP进程向MQTT进程发送消息
#define MSG_TYPE_HWY_TO_TCP 3     // HWY进程向TCP进程发送消息
#define MSG_TYPE_TCP_TO_HWY 4     // TCP进程向HWY进程发送消息
#define MSG_TYPE_UDP_BROADCAST 5  // UDP广播消息类型
#define MSG_TYPE_EXIT 255         // 退出消息

// 操作模式定义
typedef enum {
    MODE_LOOP = 0,     // 循环模式（默认）
    MODE_COMPARE = 1,  // 对比模式
    MODE_REFRESH = 2   // 刷新上报模式
} operation_mode_t;

// 指令类型定义
typedef enum {
    CMD_OPERATE_DEVICE = 0,  // 操作设备指令
    CMD_SWITCH_MODE = 1,     // 切换模式指令
    CMD_REFRESH_REPORT = 2   // 刷新上报指令
} command_type_t;

// 函数声明
void* udp_broadcast_receiver(void* arg);
int mq_init(void);//初始化共享内存和信号量
int mq_send_message(long mtype, const char* data);//向指定消息通道发送数据
int mq_receive_message(long mtype, char* buffer, size_t buffer_size, int flags);//从指定消息通道接收数据
void mq_destroy(void);//清理资源

#endif
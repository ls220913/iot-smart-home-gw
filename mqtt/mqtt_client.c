#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "MQTTClient.h"
#include "cJSON.h"
#include "mq_common.h"

// MQTT配置
#define ADDRESS "tcp://localhost:1883"
#define CLIENTID "ExampleClientPub"
#define PAYLOAD "Hello World!"
#define QOS 1
#define TIMEOUT 10000L
#define TOPIC_DATA_UP "/app/data/up"
#define TOPIC_CONTRLO_UP "/app/control/up"
#define TOPIC_COMMAND "/app/command"  // 命令主题

volatile MQTTClient_deliveryToken deliveredtoken;
volatile int g_running = 1;

// 全局状态变量
static operation_mode_t g_current_mode = MODE_LOOP;
static char g_last_tcp_data[MAX_MSG_SIZE] = {0};
static int g_has_previous_data = 0;
static int g_refresh_requested = 0;

void signal_handler(int sig)
{
    printf("\n收到信号 %d，正在关闭...\n", sig);
    g_running = 0;
}

void delivered(void* context, MQTTClient_deliveryToken dt)
{
    printf("消息投递确认，token: %d\n", dt);
    deliveredtoken = dt;
}

// 解析MQTT命令
int parse_mqtt_command(const char* payload, command_type_t* cmd_type, char* device_cmd,
                       operation_mode_t* new_mode)
{
    cJSON* json_obj = cJSON_Parse(payload);
    if (!json_obj) {
        printf("无效的JSON格式命令: %s\n", cJSON_GetErrorPtr());
        return -1;
    }

    cJSON* type_obj = cJSON_GetObjectItem(json_obj, "type");
    if (type_obj && type_obj->type == cJSON_Number) {
        int type = type_obj->valueint;

        if (type == CMD_OPERATE_DEVICE) {
            *cmd_type = CMD_OPERATE_DEVICE;
            cJSON* cmd_obj = cJSON_GetObjectItem(json_obj, "cmd");

            if (cmd_obj && cmd_obj->type == cJSON_Object) {
                char* cmd_str = cJSON_PrintUnformatted(cmd_obj);
                if (cmd_str) {
                    strncpy(device_cmd, cmd_str, MAX_MSG_SIZE - 1);
                    device_cmd[MAX_MSG_SIZE - 1] = '\0';
                    free(cmd_str);
                    printf("收到设备操作指令: %s\n", device_cmd);
                } else {
                    printf("无法序列化命令对象\n");
                    cJSON_Delete(json_obj);
                    return -1;
                }
            } else {
                printf("命令字段缺失或不是对象\n");
                cJSON_Delete(json_obj);
                return -1;
            }
        } else if (type == CMD_SWITCH_MODE) {
            *cmd_type = CMD_SWITCH_MODE;
            cJSON* mode_obj = cJSON_GetObjectItem(json_obj, "mode");
            if (mode_obj && mode_obj->type == cJSON_Number) {
                *new_mode = (operation_mode_t)mode_obj->valueint;
            }
            printf("收到模式切换指令: %d\n", *new_mode);
        } else if (type == CMD_REFRESH_REPORT) {
            *cmd_type = CMD_REFRESH_REPORT;
            printf("收到刷新上报指令\n");
        } else {
            printf("未知指令类型: %d\n", type);
            cJSON_Delete(json_obj);
            return -1;
        }
    } else {
        printf("缺少type字段或type不是数字\n");
        cJSON_Delete(json_obj);
        return -1;
    }

    cJSON_Delete(json_obj);
    return 0;
}

// 处理设备操作指令
void handle_device_operation(const char* device_cmd)
{
    // 直接发送设备命令的JSON字符串，不加前缀
    if (mq_send_message(MSG_TYPE_MQTT_TO_TCP, device_cmd) == 0) {
        printf("设备操作指令已发送到TCP进程: %s\n", device_cmd);
    } else {
        fprintf(stderr, "发送设备操作指令失败\n");
    }
}

// 处理模式切换指令
void handle_mode_switch(operation_mode_t new_mode)
{
    g_current_mode = new_mode;
    const char* mode_names[] = {"循环模式", "对比模式", "刷新上报模式"};

    if (new_mode >= MODE_LOOP && new_mode <= MODE_REFRESH) {
        printf("已切换到%s\n", mode_names[new_mode]);

        // 重置状态
        if (new_mode == MODE_COMPARE) {
            g_has_previous_data = 0;  // 对比模式需要重置之前的数据
        } else if (new_mode == MODE_REFRESH) {
            g_refresh_requested = 1;  // 刷新模式立即请求一次数据
        }
    }
}

// 处理刷新上报指令
void handle_refresh_command(void)
{
    g_refresh_requested = 1;
    printf("刷新上报指令已接收，将立即获取最新数据\n");
}

int msgarrvd(void* context, char* topicName, int topicLen, MQTTClient_message* message)
{
    char* payloadptr = message->payload;
    char recv_str[MAX_MSG_SIZE] = {0};

    printf("收到MQTT消息\n");
    printf("    主题: %s\n", topicName);
    printf("    消息: ");

    // 提取消息内容
    int str_len = message->payloadlen < MAX_MSG_SIZE - 1 ? message->payloadlen : MAX_MSG_SIZE - 1;
    strncpy(recv_str, payloadptr, str_len);
    recv_str[str_len] = '\0';
    printf("%s\n", recv_str);

    // 解析命令
    command_type_t cmd_type;
    char device_cmd[MAX_MSG_SIZE] = {0};
    operation_mode_t new_mode;

    if (parse_mqtt_command(recv_str, &cmd_type, device_cmd, &new_mode) == 0) {
        switch (cmd_type) {
            case CMD_OPERATE_DEVICE:
                handle_device_operation(device_cmd);
                break;
            case CMD_SWITCH_MODE:
                handle_mode_switch(new_mode);
                break;
            case CMD_REFRESH_REPORT:
                handle_refresh_command();
                break;
            default:
                printf("未知命令类型\n");
                break;
        }
    }

    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;
}

void connlost(void* context, char* cause)
{
    printf("\nMQTT连接断开\n");
    printf("原因: %s\n", cause);
}

// 根据当前模式处理TCP数据
void process_tcp_data(const char* tcp_data, MQTTClient client, MQTTClient_message* pubmsg,
                      MQTTClient_deliveryToken* token)
{
    int should_publish = 0;
    const char* mode_names[] = {"循环模式", "对比模式", "刷新上报模式"};

    printf("当前模式: %s, 收到TCP数据: %s\n", mode_names[g_current_mode], tcp_data);

    switch (g_current_mode) {
        case MODE_LOOP:
            // 循环模式：直接发布
            should_publish = 1;
            break;

        case MODE_COMPARE:
            // 对比模式：只有数据不同时才发布
            if (!g_has_previous_data || strcmp(tcp_data, g_last_tcp_data) != 0) {
                should_publish = 1;
                strncpy(g_last_tcp_data, tcp_data, sizeof(g_last_tcp_data) - 1);
                g_has_previous_data = 1;
                printf("数据发生变化，将发布到MQTT\n");
            } else {
                printf("数据未发生变化，不发布\n");
            }
            break;

        case MODE_REFRESH:
            // 刷新上报模式：只在有刷新请求时发布
            if (g_refresh_requested) {
                should_publish = 1;
                g_refresh_requested = 0;
                // g_current_mode = MODE_LOOP;  // 发布后自动切换回循环模式
                printf("刷新请求处理，发布数据到MQTT\n");
            } else {
                printf("刷新模式：等待刷新指令\n");
            }
            break;
    }

    if (should_publish) {
        pubmsg->payload = (void*)tcp_data;
        pubmsg->payloadlen = (int)strlen(tcp_data);
        MQTTClient_publishMessage(client, TOPIC_DATA_UP, pubmsg, token);
        MQTTClient_publishMessage(client, TOPIC_CONTRLO_UP, pubmsg, token);
        printf("发布数据到MQTT: %s\n", tcp_data);
    }
}

int main(int argc, char* argv[])
{
    MQTTClient client;
    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    MQTTClient_deliveryToken token;
    int rc;

    // 注册信号处理
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    // ========== 初始化消息队列 ==========
    printf("=== 数据上报进程启动 ===\n");
    if (mq_init() < 0) {
        fprintf(stderr, "消息队列初始化失败！\n");
        exit(EXIT_FAILURE);
    }

    // ========== MQTT客户端逻辑 ==========
    MQTTClient_create(&client, ADDRESS, CLIENTID, MQTTCLIENT_PERSISTENCE_NONE, NULL);
    conn_opts.keepAliveInterval = 20;
    conn_opts.cleansession = 1;

    MQTTClient_setCallbacks(client, NULL, connlost, msgarrvd, delivered);

    if ((rc = MQTTClient_connect(client, &conn_opts)) != MQTTCLIENT_SUCCESS) {
        printf("连接失败, 返回码 %d\n", rc);
        mq_destroy();
        exit(EXIT_FAILURE);
    }

    // 订阅命令主题

    rc = MQTTClient_subscribe(client, TOPIC_COMMAND, QOS);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("订阅命令主题失败, 返回码 %d\n", rc);
        MQTTClient_disconnect(client, TIMEOUT);
        mq_destroy();
        exit(EXIT_FAILURE);
    }

    printf("\n=== 数据上报进程运行中 ===\n");
    printf("初始模式: 循环模式\n");
    printf("等待MQTT消息和TCP服务器数据... (按 Ctrl+C 退出)\n");

    // 主循环
    while (g_running) {
        // 检查是否有从TCP服务器发来的数据
        char tcp_msg[MAX_MSG_SIZE];
        if (mq_receive_message(MSG_TYPE_TCP_TO_MQTT, tcp_msg, sizeof(tcp_msg), IPC_NOWAIT) == 0) {
            process_tcp_data(tcp_msg, client, &pubmsg, &token);
        }
        sleep(1);
    }

    printf("\n正在关闭数据上报进程...\n");
    MQTTClient_disconnect(client, TIMEOUT);
    MQTTClient_destroy(&client);
    mq_destroy();

    printf("数据上报进程已安全退出\n");
    return 0;
}
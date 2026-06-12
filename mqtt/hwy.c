#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "MQTTClient.h"
#include "mq_common.h"
#include "cJSON.h"  // 使用cJSON库解析和构建JSON

// ===================== 华为云MQTT配置 =====================
#define HUAWEI_IOTDA_HOST "tcp://8e73faceb7.st1.iotda-device.cn-east-3.myhuaweicloud.com:1883"

// 直接使用您提供的固定参数
#define CLIENT_ID "695e1ab2e094d61592128088_dev1_0_0_2026011406"
#define USERNAME "695e1ab2e094d61592128088_dev1"
#define PASSWORD "1fc7f80d1b90615ba1f7ad504e6a7a142c4e77d706df314e53f27f0c83c20c40"

// 华为云主题格式
#define TOPIC_DATA_UP "$oc/devices/" USERNAME "/sys/properties/report"
#define TOPIC_CMD_DOWN "$oc/devices/" USERNAME "/sys/commands/#"
#define TOPIC_MESSAGE_DOWN "$oc/devices/" USERNAME "/sys/messages/down"

#define QOS 1
#define TIMEOUT 10000L

volatile MQTTClient_deliveryToken deliveredtoken;
volatile int g_running = 1;

// ===================== 信号处理函数 =====================
void signal_handler(int sig) {
    printf("\n收到信号 %d，正在关闭...\n", sig);
    g_running = 0;
}

// ===================== MQTT回调函数 =====================
void delivered(void *context, MQTTClient_deliveryToken dt) {
    printf("消息投递确认，token: %d\n", dt);
    deliveredtoken = dt;
}

int msgarrvd(void *context, char *topicName, int topicLen,
             MQTTClient_message *message) {
    char *payloadptr = message->payload;
    char recv_str[MAX_MSG_SIZE] = {0};

    printf("\n收到华为云平台消息：\n");
    printf("    主题: %s\n", topicName);
    
    int str_len = message->payloadlen < MAX_MSG_SIZE - 1 ?
                  message->payloadlen : MAX_MSG_SIZE - 1;
    strncpy(recv_str, payloadptr, str_len);
    recv_str[str_len] = '\0';
    printf("    消息: %s\n", recv_str);

    // 判断消息类型
    if (strstr(topicName, "/sys/commands/")) {
        printf("    类型: 平台命令下发\n");
        
        // 解析命令JSON
        cJSON *root = cJSON_Parse(recv_str);
        if (root != NULL) {
            cJSON *service_id = cJSON_GetObjectItem(root, "service_id");
            cJSON *command_name = cJSON_GetObjectItem(root, "command_name");
            cJSON *paras = cJSON_GetObjectItem(root, "paras");
            
            if (service_id && service_id->type == cJSON_String) 
                printf("    服务ID: %s\n", service_id->valuestring);
            if (command_name && command_name->type == cJSON_String) 
                printf("    命令名: %s\n", command_name->valuestring);
            if (paras) {
                char *paras_str = cJSON_Print(paras);
                if (paras_str) {
                    printf("    参数: %s\n", paras_str);
                    free(paras_str);
                }
            }
            
            cJSON_Delete(root);
        }
    } else if (strstr(topicName, "/sys/messages/down")) {
        printf("    类型: 平台消息下发\n");
    } else {
        printf("    类型: 其他消息\n");
    }

    // 将收到的平台消息通过消息队列发送给TCP服务器
    if (mq_send_message(MSG_TYPE_HWY_TO_TCP, recv_str) == 0) {
        printf("成功通过消息队列发送到TCP服务器\n");
    } else {
        fprintf(stderr, "通过消息队列发送失败\n");
    }

    MQTTClient_freeMessage(&message);
    MQTTClient_free(topicName);
    return 1;
}

void connlost(void *context, char *cause) {
    printf("\nMQTT连接断开\n");
    printf("原因: %s\n", cause ? cause : "未知");
}

// ===================== 检查cJSON是否为数组（兼容版本） =====================
int is_cjson_array(cJSON *item) {
    // 兼容性检查：不同版本的cJSON可能有不同的API
    if (item == NULL) return 0;
    
    // 方法1：直接检查type字段（如果可用）
    #ifdef cJSON_Array
    return (item->type == cJSON_Array);
    #else
    // 方法2：尝试遍历（如果item是数组，child不为NULL）
    if (item->child != NULL) {
        // 简单检查：如果是数组，第一个子项应该没有字符串表示
        return (item->child->string == NULL);
    }
    return 0;
    #endif
}

// ===================== 解析TCP消息并转换为华为云格式 =====================
char* convert_to_huawei_format(const char *tcp_msg) {
    // 示例TCP消息格式：
    // {
    //     "services": [
    //         {
    //             "service_id": "1",
    //             "properties": {
    //                 "lamp": true
    //             }
    //         }
    //     ]
    // }
    
    static char result[MAX_MSG_SIZE];
    memset(result, 0, sizeof(result));
    
    // 如果消息为空或太短，直接返回默认格式
    if (tcp_msg == NULL || strlen(tcp_msg) < 2) {
        snprintf(result, sizeof(result),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"data\":\"%s\"}}]}",
                 tcp_msg ? tcp_msg : "null");
        return result;
    }
    
    // 尝试解析JSON
    cJSON *root = cJSON_Parse(tcp_msg);
    if (root == NULL) {
        // 如果不是有效的JSON，创建默认格式
        snprintf(result, sizeof(result),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"raw_data\":\"%s\"}}]}",
                 tcp_msg);
        return result;
    }
    
    // 检查是否有services字段
    cJSON *services = cJSON_GetObjectItem(root, "services");
    if (services == NULL || !is_cjson_array(services)) {
        // 如果没有services数组，检查是否是其他格式
        cJSON_Delete(root);
        
        // 尝试解析为简单键值对
        cJSON *simple_root = cJSON_Parse(tcp_msg);
        if (simple_root != NULL && simple_root->type == cJSON_Object) {
            // 如果是对象，将其作为properties
            cJSON *huawei_root = cJSON_CreateObject();
            cJSON *services_array = cJSON_CreateArray();
            cJSON *service = cJSON_CreateObject();
            
            cJSON_AddItemToObject(service, "service_id", cJSON_CreateString("1"));
            cJSON_AddItemToObject(service, "properties", cJSON_Duplicate(simple_root, 1));
            cJSON_AddItemToArray(services_array, service);
            cJSON_AddItemToObject(huawei_root, "services", services_array);
            
            char *json_str = cJSON_PrintUnformatted(huawei_root);
            if (json_str != NULL) {
                strncpy(result, json_str, sizeof(result) - 1);
                free(json_str);
            }
            
            cJSON_Delete(simple_root);
            cJSON_Delete(huawei_root);
        } else {
            // 完全不是JSON，返回默认格式
            snprintf(result, sizeof(result),
                     "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"data\":\"%s\"}}]}",
                     tcp_msg);
            if (simple_root) cJSON_Delete(simple_root);
        }
        return result;
    }
    
    // 创建华为云格式的JSON
    cJSON *huawei_root = cJSON_CreateObject();
    cJSON *huawei_services = cJSON_CreateArray();
    cJSON_AddItemToObject(huawei_root, "services", huawei_services);
    
    // 遍历services数组中的所有service
    cJSON *service = services->child;
    while (service != NULL) {
        cJSON *service_id = cJSON_GetObjectItem(service, "service_id");
        cJSON *properties = cJSON_GetObjectItem(service, "properties");
        
        if (service_id != NULL && service_id->type == cJSON_String &&
            properties != NULL && properties->type == cJSON_Object) {
            
            cJSON *huawei_service = cJSON_CreateObject();
            cJSON_AddItemToObject(huawei_service, "service_id", 
                                 cJSON_CreateString(service_id->valuestring));
            
            // 复制properties对象
            cJSON *huawei_properties = cJSON_Duplicate(properties, 1);
            cJSON_AddItemToObject(huawei_service, "properties", huawei_properties);
            
            cJSON_AddItemToArray(huawei_services, huawei_service);
        }
        
        service = service->next;
    }
    
    // 如果转换后数组为空，创建默认service
    if (huawei_services->child == NULL) {
        cJSON *default_service = cJSON_CreateObject();
        cJSON_AddItemToObject(default_service, "service_id", 
                             cJSON_CreateString("1"));
        
        cJSON *default_properties = cJSON_CreateObject();
        cJSON_AddItemToObject(default_properties, "original_data", 
                             cJSON_CreateString(tcp_msg));
        cJSON_AddItemToObject(default_service, "properties", default_properties);
        
        cJSON_AddItemToArray(huawei_services, default_service);
    }
    
    // 转换为字符串
    char *json_str = cJSON_PrintUnformatted(huawei_root);
    if (json_str != NULL) {
        strncpy(result, json_str, sizeof(result) - 1);
        free(json_str);
    } else {
        snprintf(result, sizeof(result),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"error\":\"format_failed\"}}]}");
    }
    
    // 清理
    cJSON_Delete(root);
    cJSON_Delete(huawei_root);
    
    return result;
}

// ===================== 构造属性上报消息（简化版） =====================
void construct_property_report(char *buffer, size_t size, const char *tcp_msg) {
    // 直接使用转换后的华为云格式
    char *huawei_format = convert_to_huawei_format(tcp_msg);
    strncpy(buffer, huawei_format, size - 1);
    buffer[size - 1] = '\0';
}

// ===================== 测试示例消息 =====================
void test_example_messages() {
    printf("\n=== 测试消息格式转换 ===\n");
    
    const char *test_messages[] = {
        // 您的示例
        "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"lamp\":true}}]}",
        
        // 更多示例
        "{\"services\":[{\"service_id\":\"2\",\"properties\":{\"temperature\":25.5,\"humidity\":60}}]}",
        
        "{\"services\":["
            "{\"service_id\":\"light\",\"properties\":{\"switch\":true,\"brightness\":80}},"
            "{\"service_id\":\"sensor\",\"properties\":{\"motion\":false,\"light_level\":300}}"
        "]}",
        
        // 简单键值对（不是services格式）
        "{\"temp\":25,\"humi\":60}",
        
        // 简单文本
        "Hello Huawei Cloud",
        
        // 无效JSON
        "{invalid json}",
        
        NULL
    };
    
    for (int i = 0; test_messages[i] != NULL; i++) {
        printf("\n测试 %d:\n", i + 1);
        printf("输入: %s\n", test_messages[i]);
        
        char result[MAX_MSG_SIZE];
        construct_property_report(result, sizeof(result), test_messages[i]);
        printf("输出: %s\n", result);
    }
}

// ===================== 简化版华为云格式转换（不需要cJSON） =====================
void simple_convert_to_huawei_format(const char *tcp_msg, char *output, size_t output_size) {
    // 简单检查是否是services格式
    if (strstr(tcp_msg, "\"services\"") != NULL && 
        strstr(tcp_msg, "\"service_id\"") != NULL &&
        strstr(tcp_msg, "\"properties\"") != NULL) {
        // 看起来已经是华为云格式，直接使用
        strncpy(output, tcp_msg, output_size - 1);
        output[output_size - 1] = '\0';
    } else {
        // 转换为华为云格式
        snprintf(output, output_size,
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"data\":\"%s\"}}]}",
                 tcp_msg);
    }
}

// ===================== 主函数 =====================
int main(int argc, char *argv[]) {
    MQTTClient client;
    MQTTClient_connectOptions conn_opts = MQTTClient_connectOptions_initializer;
    MQTTClient_message pubmsg = MQTTClient_message_initializer;
    MQTTClient_deliveryToken token;
    
    char payload_buffer[MAX_MSG_SIZE];
    int rc;
    
    // 捕获信号
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    printf("========================================\n");
    printf("华为云IoT设备连接客户端\n");
    printf("支持的消息格式：\n");
    printf("1. {\"services\":[{\"service_id\":\"1\",\"properties\":{\"lamp\":true}}]}\n");
    printf("2. 简单JSON: {\"temperature\":25.5}\n");
    printf("3. 纯文本: Hello World\n");
    printf("========================================\n");
    
    // 测试示例消息
    test_example_messages();
    
    printf("\n========================================\n");
    printf("连接参数：\n");
    printf("  客户端ID: %s\n", CLIENT_ID);
    printf("  用户名: %s\n", USERNAME);
    printf("  MQTT服务器: %s\n", HUAWEI_IOTDA_HOST);
    printf("========================================\n\n");

    // 消息队列初始化
    if (mq_init() < 0) {
        fprintf(stderr, "错误: 消息队列初始化失败！\n");
        exit(EXIT_FAILURE);
    }

    printf("正在创建MQTT客户端...\n");
    rc = MQTTClient_create(&client, HUAWEI_IOTDA_HOST, CLIENT_ID,
                          MQTTCLIENT_PERSISTENCE_NONE, NULL);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("错误: 创建MQTT客户端失败, 返回码 %d\n", rc);
        
        // 网络不通，运行本地模拟模式
        printf("\n网络连接失败，运行本地模拟模式...\n");
        printf("等待TCP服务器数据... (按 Ctrl+C 退出)\n\n");
        
        int message_count = 0;
        while (g_running) {
            char tcp_msg[MAX_MSG_SIZE];

            if (mq_receive_message(MSG_TYPE_TCP_TO_HWY, tcp_msg,
                                  sizeof(tcp_msg), IPC_NOWAIT) == 0) {
                message_count++;
                printf("[%d] [TCP->模拟华为云] 收到数据: %s\n", message_count, tcp_msg);

                if (strlen(tcp_msg) >= MAX_MSG_SIZE) {
                    tcp_msg[MAX_MSG_SIZE - 1] = '\0';
                }

                // 使用简化版转换
                simple_convert_to_huawei_format(tcp_msg, payload_buffer, sizeof(payload_buffer));
                
                int msg_len = strlen(payload_buffer);
                printf("  转换后: %s\n", payload_buffer);
                printf("  长度: %d bytes (模拟发送)\n", msg_len);
                
                // 模拟发送响应回TCP服务器
                char response[256];
                snprintf(response, sizeof(response), 
                         "{\"status\":\"simulated\",\"msg\":\"%s\"}", tcp_msg);
                mq_send_message(MSG_TYPE_HWY_TO_TCP, response);
            }
            
            usleep(100000);
        }
        
        mq_destroy();
        printf("程序退出\n");
        return 0;
    }
    
    printf("✓ MQTT客户端创建成功\n");
    
    // 设置连接选项
    conn_opts.keepAliveInterval = 120;
    conn_opts.cleansession = 1;
    conn_opts.username = USERNAME;
    conn_opts.password = PASSWORD;
    conn_opts.connectTimeout = 10;
    
    // 设置回调函数
    MQTTClient_setCallbacks(client, NULL, connlost, msgarrvd, delivered);

    // 连接华为云IoT平台
    printf("正在连接华为云IoT平台...\n");
    if ((rc = MQTTClient_connect(client, &conn_opts)) != MQTTCLIENT_SUCCESS) {
        printf("错误: 连接失败, 返回码 %d\n", rc);
        MQTTClient_destroy(&client);
        
        // 运行模拟模式
        printf("\n切换到模拟模式...\n");
        
        int message_count = 0;
        while (g_running) {
            char tcp_msg[MAX_MSG_SIZE];

            if (mq_receive_message(MSG_TYPE_TCP_TO_HWY, tcp_msg,
                                  sizeof(tcp_msg), IPC_NOWAIT) == 0) {
                message_count++;
                printf("[%d] [TCP->模拟] 收到: %s\n", message_count, tcp_msg);

                // 简单处理
                simple_convert_to_huawei_format(tcp_msg, payload_buffer, sizeof(payload_buffer));
                printf("  处理后: %s\n", payload_buffer);
            }
            
            usleep(100000);
        }
        
        mq_destroy();
        printf("程序退出\n");
        return 0;
    }
    
    printf("✓ 成功连接到华为云IoT平台！\n");
    
    // 订阅命令下发主题
    rc = MQTTClient_subscribe(client, TOPIC_CMD_DOWN, QOS);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("警告: 订阅命令下发主题失败, 返回码 %d\n", rc);
    } else {
        printf("✓ 已订阅命令下发主题\n");
    }

    // 订阅消息下发主题
    rc = MQTTClient_subscribe(client, TOPIC_MESSAGE_DOWN, QOS);
    if (rc != MQTTCLIENT_SUCCESS) {
        printf("警告: 订阅消息下发主题失败, 返回码 %d\n", rc);
    } else {
        printf("✓ 已订阅消息下发主题\n");
    }

    printf("\n========================================\n");
    printf("设备已就绪，开始运行\n");
    printf("等待TCP服务器数据... (按 Ctrl+C 退出)\n\n");

    int message_count = 0;
    while (g_running) {
        char tcp_msg[MAX_MSG_SIZE];

        if (mq_receive_message(MSG_TYPE_TCP_TO_HWY, tcp_msg,
                              sizeof(tcp_msg), IPC_NOWAIT) == 0) {
            message_count++;
            printf("[%d] [TCP->华为云] 收到: %s\n", message_count, tcp_msg);

            if (strlen(tcp_msg) >= MAX_MSG_SIZE) {
                tcp_msg[MAX_MSG_SIZE - 1] = '\0';
            }

            // 使用简化版转换（避免cJSON兼容性问题）
            simple_convert_to_huawei_format(tcp_msg, payload_buffer, sizeof(payload_buffer));
            
            int msg_len = strlen(payload_buffer);
            if (msg_len >= MAX_MSG_SIZE) {
                snprintf(payload_buffer, sizeof(payload_buffer), "{\"d\":\"%s\"}", tcp_msg);
                msg_len = strlen(payload_buffer);
            }
            
            pubmsg.payload = payload_buffer;
            pubmsg.payloadlen = msg_len;
            pubmsg.qos = QOS;
            pubmsg.retained = 0;
            
            printf("  上报: %s\n", payload_buffer);
            rc = MQTTClient_publishMessage(client, TOPIC_DATA_UP, &pubmsg, &token);
            if (rc == MQTTCLIENT_SUCCESS) {
                printf("✓ 上报成功 (%d bytes)\n", msg_len);
            } else {
                printf("✗ 上报失败: %d\n", rc);
            }
        }
        
        usleep(100000);
    }

    printf("\n断开连接...\n");
    MQTTClient_disconnect(client, TIMEOUT);
    MQTTClient_destroy(&client);
    mq_destroy();
    
    printf("程序退出\n");
    return 0;
}
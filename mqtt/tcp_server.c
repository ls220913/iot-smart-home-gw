// 第一步：先放宏保护和自定义内容，避免编译错误
#ifndef __MY_HEAD_H__
#define __MY_HEAD_H__

// 系统头文件
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/types.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <time.h>

#endif // __MY_HEAD_H__

// 外部头文件
#include "mq_common.h"

// 核心宏定义
#define PORT 8888
#define BACKLOG 5
#define BUFFER_SIZE 1024
#define PORT_UDP 8888
#define BUFFER_SIZE_UDP 1024

// 全局变量
volatile int g_running = 1;

// TCP客户端线程参数结构
typedef struct {
    int client_fd;
    struct sockaddr_in client_addr;
} client_thread_args_t;

// 线程参数结构
typedef struct {
    int sockfd;
} thread_args_t;

// ========== OTA升级相关宏定义 ==========
#define OTA_FTP_SERVER_IP "192.168.1.100"
#define OTA_FTP_SERVER_PORT 21
#define OTA_FIRMWARE_FILE "firmware_v2.bin"
#define OTA_TIMEOUT 300
#define OTA_PROGRESS_INTERVAL 5

// OTA升级状态枚举
typedef enum {
    OTA_STATE_IDLE = 0,
    OTA_STATE_START = 1,
    OTA_STATE_DOWNLOADING = 2,
    OTA_STATE_VERIFYING = 3,
    OTA_STATE_UPGRADING = 4,
    OTA_STATE_SUCCESS = 5,
    OTA_STATE_FAILED = 6,
    OTA_STATE_CANCEL = 7
} ota_state_t;

// OTA升级上下文（全局）
typedef struct {
    ota_state_t state;
    int progress;
    char target_device_ip[INET_ADDRSTRLEN];
    int initiator_fd;          // 新增：记录发起方的文件描述符
    time_t start_time;
    char error_msg[128];
    pthread_mutex_t ota_mutex;
} ota_context_t;

// 全局OTA上下文
static ota_context_t g_ota_ctx = {
    .state = OTA_STATE_IDLE,
    .progress = 0,
    .target_device_ip = "",
    .initiator_fd = -1,        // 初始化为-1
    .start_time = 0,
    .error_msg = "",
};

// ============== 函数声明 ==============

// 全局客户端连接管理
#define MAX_CLIENTS 10
static int client_fds[MAX_CLIENTS] = {0};
static pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

// 基础函数声明
void send_udp_ack(int udp_sockfd, struct sockaddr_in* client_addr, const char* ack_msg);
void process_udp_broadcast(const char* data, int data_len, struct sockaddr_in* client_addr,
                           int udp_sockfd);
void* tcp_client_thread(void* arg);
void* tcp_server_thread(void* arg);
void* udp_server_thread(void* arg);
void check_client_messages(void);
void check_udp_message_queue(void);
void signal_handler(int sig);
void add_client(int client_fd);
void remove_client(int client_fd);
void send_to_client(int client_fd, const char* message);
int get_local_ip(char* buffer);

// OTA相关函数声明
void ota_init(void);
void ota_set_state(ota_state_t state, const char* error_msg);
void ota_update_progress(int progress);
void ota_broadcast_progress(void);
void ota_check_timeout(void);
void ota_send_command_to_device(int client_fd, const char* ota_cmd);

// 新增函数声明
int split_mixed_message(const char* buffer, char* ota_msg, char* json_data);
void process_ota_messages(const char* messages, const char* client_ip);
void ota_handle_single_command(const char* cmd, const char* client_ip);
void ota_start_upgrade_by_initiator(int initiator_fd, const char* initiator_info);

// ============== 函数实现 ==============

// 获取本地IP地址的函数
int get_local_ip(char* buffer) {
    int sockfd;
    struct sockaddr_in serv_addr;
    struct sockaddr_in name_addr;
    socklen_t name_addr_len = sizeof(name_addr);
    
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        perror("创建UDP socket失败");
        return 0;
    }
    
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = inet_addr("8.8.8.8");
    serv_addr.sin_port = htons(53);
    
    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("connect失败");
        close(sockfd);
        return 0;
    }
    
    if (getsockname(sockfd, (struct sockaddr*)&name_addr, &name_addr_len) < 0) {
        perror("getsockname失败");
        close(sockfd);
        return 0;
    }
    
    const char* ip_str = inet_ntoa(name_addr.sin_addr);
    if (ip_str) {
        strcpy(buffer, ip_str);
        close(sockfd);
        return 1;
    }
    
    close(sockfd);
    return 0;
}

// 信号处理函数（优雅退出）
void signal_handler(int sig) {
    printf("\n收到信号 %d，正在关闭...\n", sig);
    g_running = 0;
}

// 发送UDP ACK的函数
void send_udp_ack(int udp_sockfd, struct sockaddr_in* client_addr, const char* ack_msg) {
    char ack_buffer[128];
    snprintf(ack_buffer, sizeof(ack_buffer), "%s", ack_msg);

    ssize_t sent = sendto(udp_sockfd, ack_buffer, strlen(ack_buffer), 0,
                          (struct sockaddr*)client_addr, sizeof(struct sockaddr_in));

    if (sent < 0) {
        perror("发送ACK失败");
    } else {
        printf("已发送ACK到 %s:%d: %s\n", inet_ntoa(client_addr->sin_addr),
               ntohs(client_addr->sin_port), ack_buffer);
    }
}

// 处理UDP广播消息的函数
void process_udp_broadcast(const char* data, int data_len, struct sockaddr_in* client_addr,
                           int udp_sockfd) {
    printf("处理UDP广播消息: %s\n", data);

    if (strstr(data, "DEVICE_DISCOVER") != NULL || strstr(data, "MY_PROTOCOL") != NULL) {
        printf("发现设备 %s:%d，返回ACK...\n", inet_ntoa(client_addr->sin_addr),
               ntohs(client_addr->sin_port));

        char ack_msg[256];
        snprintf(ack_msg, sizeof(ack_msg),
                 "DEVICE_RESPONSE,ONLINE,DEVICE_VERSION=V1.0.0,CMD_PORT=8888");

        send_udp_ack(udp_sockfd, client_addr, ack_msg);
    }

    if (strstr(data, "OTA_UPGRADE_START") != NULL) {
        printf("收到UDP广播OTA升级指令 from %s:%d\n", inet_ntoa(client_addr->sin_addr),
               ntohs(client_addr->sin_port));
        
        // UDP广播发起，没有具体的client_fd，用-1表示
        char initiator_info[64];
        snprintf(initiator_info, sizeof(initiator_info), "UDP:%s:%d",
                 inet_ntoa(client_addr->sin_addr), ntohs(client_addr->sin_port));
        
        ota_start_upgrade_by_initiator(-1, initiator_info);
        
        // send_udp_ack(udp_sockfd, client_addr, "OTA_UPGRADE_ACK,START_OK");
    }

    if (strstr(data, "FTP_UPGRADE_START") != NULL) {
        printf("收到OTA升级广播 from %s:%d\n", inet_ntoa(client_addr->sin_addr),
               ntohs(client_addr->sin_port));
        
        char initiator_info[64];
        snprintf(initiator_info, sizeof(initiator_info), "UDP:%s:%d",
                 inet_ntoa(client_addr->sin_addr), ntohs(client_addr->sin_port));
        
        ota_start_upgrade_by_initiator(-1, initiator_info);
    }
}

// 添加客户端到全局列表
void add_client(int client_fd) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (client_fds[i] == 0) {
            client_fds[i] = client_fd;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

// 从全局列表移除客户端
void remove_client(int client_fd) {
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (client_fds[i] == client_fd) {
            client_fds[i] = 0;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

// 发送消息给特定TCP客户端
void send_to_client(int client_fd, const char* message) {
    if (client_fd > 0) {
        ssize_t bytes_sent = send(client_fd, message, strlen(message), 0);
        if (bytes_sent < 0) {
            perror("向客户端发送消息失败");
            remove_client(client_fd);
            close(client_fd);
        } else {
            printf("向客户端发送消息: %s\n", message);
        }
    }
}

// ========== 消息分离函数 ==========

// 分离混合消息（OTA消息 + JSON数据）
int split_mixed_message(const char* buffer, char* ota_msg, char* json_data) {
    if (buffer == NULL) return 0;
    
    // 寻找OTA消息开始
    char *ota_start = strstr(buffer, "OTA_");
    if (ota_start == NULL) return 0;
    
    // 寻找OTA消息结束（遇到{或换行或结束符）
    char *json_start = strchr(ota_start, '{');
    if (json_start == NULL) {
        // 没有JSON数据，整个都是OTA消息
        strcpy(ota_msg, ota_start);
        json_data[0] = '\0';
        return 1;
    }
    
    // 分离OTA消息（到{之前）
    int ota_len = json_start - ota_start;
    if (ota_len <= 0 || ota_len >= 256) return 0;
    
    strncpy(ota_msg, ota_start, ota_len);
    ota_msg[ota_len] = '\0';
    
    // 复制JSON数据
    strcpy(json_data, json_start);
    
    return 1;
}

// 处理可能包含多个OTA指令的字符串
void process_ota_messages(const char* messages, const char* client_ip) {
    if (messages == NULL) return;
    
    printf("[OTA] 处理OTA消息串: %s\n", messages);
    
    char buffer[1024];
    strcpy(buffer, messages);
    
    // 按"OTA_"分割消息
    char *token = strtok(buffer, "OTA_");
    while (token != NULL) {
        // 重新构建完整的OTA指令
        char ota_cmd[256];
        if (strlen(token) > 0) {
            snprintf(ota_cmd, sizeof(ota_cmd), "OTA_%s", token);
            
            // 清理指令结尾（去除可能的JSON开头或换行）
            char *clean_end = ota_cmd;
            while (*clean_end != '\0') {
                if (*clean_end == '{' || *clean_end == '\n' || *clean_end == '\r') {
                    *clean_end = '\0';
                    break;
                }
                clean_end++;
            }
            
            if (strlen(ota_cmd) > 4) {
                printf("[OTA] 提取到指令: %s\n", ota_cmd);
                ota_handle_single_command(ota_cmd, client_ip);
            }
        }
        
        token = strtok(NULL, "OTA_");
    }
}

// ========== OTA核心函数实现 ==========

// 初始化OTA上下文
void ota_init(void) {
    pthread_mutex_init(&g_ota_ctx.ota_mutex, NULL);
    g_ota_ctx.state = OTA_STATE_IDLE;
    g_ota_ctx.progress = 0;
    memset(g_ota_ctx.target_device_ip, 0, INET_ADDRSTRLEN);
    g_ota_ctx.initiator_fd = -1;
    g_ota_ctx.start_time = 0;
    memset(g_ota_ctx.error_msg, 0, 128);
    printf("OTA模块初始化完成\n");
}

// 设置OTA状态（加锁保护）
void ota_set_state(ota_state_t state, const char* error_msg) {
    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
    
    ota_state_t old_state = g_ota_ctx.state;
    
    if (old_state != state) {
        printf("[OTA] 状态变化: %d -> %d\n", old_state, state);
    }
    
    g_ota_ctx.state = state;
    
    // 处理状态变化
    switch(state) {
        case OTA_STATE_IDLE:
            g_ota_ctx.progress = 0;
            g_ota_ctx.start_time = 0;
            g_ota_ctx.initiator_fd = -1;  // 重置发起方
            memset(g_ota_ctx.target_device_ip, 0, INET_ADDRSTRLEN);
            break;
            
        case OTA_STATE_START:
            g_ota_ctx.progress = 0;
            g_ota_ctx.start_time = time(NULL);
            break;
            
        case OTA_STATE_SUCCESS:
            g_ota_ctx.progress = 100;
            printf("[OTA] 升级成功！进度: 100%%\n");
            break;
            
        case OTA_STATE_FAILED:
        case OTA_STATE_CANCEL:
            break;
            
        default:
            break;
    }
    
    if (error_msg != NULL) {
        strncpy(g_ota_ctx.error_msg, error_msg, sizeof(g_ota_ctx.error_msg)-1);
    } else {
        memset(g_ota_ctx.error_msg, 0, sizeof(g_ota_ctx.error_msg));
    }
    
    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
    
    // 状态变化时自动广播进度
    ota_broadcast_progress();
}

// 更新OTA进度
void ota_update_progress(int progress) {
    if (progress < 0) progress = 0;
    if (progress > 100) progress = 100;
    
    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
    if (g_ota_ctx.state == OTA_STATE_DOWNLOADING || g_ota_ctx.state == OTA_STATE_UPGRADING) {
        if (g_ota_ctx.progress != progress) {
            printf("[OTA] 进度更新: %d%% -> %d%%\n", g_ota_ctx.progress, progress);
            g_ota_ctx.progress = progress;
        }
    }
    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
}

// 广播OTA进度到消息队列
void ota_broadcast_progress(void) {
    char progress_msg[MAX_MSG_SIZE];
    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
    
    snprintf(progress_msg, sizeof(progress_msg),
             "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_state\":%d,\"ota_progress\":%d,\"ota_error\":\"%s\"}}]}",
             g_ota_ctx.state, g_ota_ctx.progress, g_ota_ctx.error_msg);
    
    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
    
    // 上传到HWY进程（华为云）
    if (mq_send_message(MSG_TYPE_TCP_TO_HWY, progress_msg) == 0) {
        printf("OTA进度已上报华为云: state=%d, progress=%d%%\n", 
               g_ota_ctx.state, g_ota_ctx.progress);
    }
}

// 发送OTA指令到指定TCP设备
void ota_send_command_to_device(int client_fd, const char* ota_cmd) {
    if (client_fd <= 0 || ota_cmd == NULL) return;
    
    char full_cmd[256];
    snprintf(full_cmd, sizeof(full_cmd), "%s,FTP_IP=%s,FTP_PORT=%d,FIRMWARE=%s",
             ota_cmd, OTA_FTP_SERVER_IP, OTA_FTP_SERVER_PORT, OTA_FIRMWARE_FILE);
    
    send_to_client(client_fd, full_cmd);
    printf("已向设备发送OTA指令: %s\n", full_cmd);
    
    // ========== 只在上传OTA_START指令时上报 ==========
    if (strcmp(ota_cmd, "OTA_START") == 0) {
        // 获取当前时间
        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);
        char timestamp[64];
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", tm_info);
        
        char ota_start_event[MAX_MSG_SIZE];
        
        // 上报OTA开始事件
        snprintf(ota_start_event, sizeof(ota_start_event),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_event\":\"UPGRADE_STARTED\",\"ftp_server\":\"%s:%d\",\"firmware\":\"%s\",\"start_time\":\"%s\"}}]}",
                 OTA_FTP_SERVER_IP, OTA_FTP_SERVER_PORT, OTA_FIRMWARE_FILE, timestamp);
        
        // 上报到HWY进程（华为云）
        if (mq_send_message(MSG_TYPE_TCP_TO_HWY, ota_start_event) == 0) {
            printf("[OTA] 升级开始事件已上报华为云: %s\n", ota_start_event);
        }
    }
}

// 网关主动发起OTA升级（记录发起方）
void ota_start_upgrade_by_initiator(int initiator_fd, const char* initiator_info) {
    printf("[OTA] 网关发起OTA升级，发起方fd: %d, 信息: %s\n", 
           initiator_fd, initiator_info ? initiator_info : "未知");
    
    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
    if (g_ota_ctx.state != OTA_STATE_IDLE && g_ota_ctx.state != OTA_STATE_SUCCESS && 
        g_ota_ctx.state != OTA_STATE_FAILED) {
        printf("[OTA] 当前状态 %d 不能启动OTA\n", g_ota_ctx.state);
        
        // 回复发起方：BUSY（仅限TCP客户端）
        if (initiator_fd > 0) {
            send_to_client(initiator_fd, "OTA_START_RESPONSE,BUSY");
        }
        
        pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
        return;
    }
    
    // 记录发起方
    g_ota_ctx.initiator_fd = initiator_fd;
    
    if (initiator_info) {
        strncpy(g_ota_ctx.target_device_ip, initiator_info, INET_ADDRSTRLEN-1);
    }
    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
    
    ota_set_state(OTA_STATE_START, NULL);
    
    // 向所有TCP客户端下发升级指令
    pthread_mutex_lock(&clients_mutex);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (client_fds[i] > 0) {
            char ota_cmd[256];
            snprintf(ota_cmd, sizeof(ota_cmd), "OTA_START");
            ota_send_command_to_device(client_fds[i], ota_cmd);
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

// 检查OTA升级超时
void ota_check_timeout(void) {
    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
    if (g_ota_ctx.state != OTA_STATE_IDLE && g_ota_ctx.start_time > 0) {
        time_t now = time(NULL);
        if (difftime(now, g_ota_ctx.start_time) > OTA_TIMEOUT) {
            ota_set_state(OTA_STATE_FAILED, "升级超时（超过5分钟）");
            printf("OTA升级超时，强制终止\n");
        }
    }
    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
}

// 处理单个OTA指令
void ota_handle_single_command(const char* cmd, const char* client_ip) {
    if (cmd == NULL) return;
    
    printf("[OTA] 处理指令: %s, 来自: %s\n", cmd, client_ip ? client_ip : "未知");
    
    if (strstr(cmd, "OTA_START_RESPONSE") != NULL) {
        if (strstr(cmd, "OTA_START_RESPONSE,OK") != NULL) {
            printf("[OTA] 设备接受OTA升级请求\n");
            
            // 上传设备接受状态
            char accept_msg[MAX_MSG_SIZE];
            snprintf(accept_msg, sizeof(accept_msg),
                     "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_state\":%d,\"ota_progress\":%d,\"ota_status\":\"ACCEPTED\"}}]}",
                     OTA_STATE_START, 0);
            
            if (mq_send_message(MSG_TYPE_TCP_TO_HWY, accept_msg) == 0) {
                printf("[OTA] 设备接受状态已上报\n");
            }
            
        } else if (strstr(cmd, "OTA_START_RESPONSE,BUSY") != NULL) {
            printf("[OTA] 设备忙，拒绝OTA升级\n");
            ota_set_state(OTA_STATE_IDLE, "设备忙，拒绝升级");
            
            // 上传设备拒绝状态
            char reject_msg[MAX_MSG_SIZE];
            snprintf(reject_msg, sizeof(reject_msg),
                     "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_state\":%d,\"ota_progress\":%d,\"ota_status\":\"REJECTED\",\"ota_error\":\"设备忙\"}}]}",
                     OTA_STATE_IDLE, 0);
            
            if (mq_send_message(MSG_TYPE_TCP_TO_HWY, reject_msg) == 0) {
                printf("[OTA] 设备拒绝状态已上报\n");
            }
        }
        
    } else if (strstr(cmd, "OTA_PROGRESS") != NULL) {
        int state = 0, progress = 0;
        
        if (sscanf(cmd, "OTA_PROGRESS,STATE=%d,PROGRESS=%d", &state, &progress) == 2) {
            printf("[OTA] 设备上报: state=%d, progress=%d%%\n", state, progress);
            
            // 更新本地状态
            switch(state) {
                case 0: 
                    printf("[OTA] 设备状态: 空闲\n");
                    ota_set_state(OTA_STATE_IDLE, NULL); 
                    break;
                case 1: 
                    printf("[OTA] 设备状态: 下载中\n");
                    ota_set_state(OTA_STATE_DOWNLOADING, NULL); 
                    ota_broadcast_progress();
                    break;
                case 2: 
                    printf("[OTA] 设备状态: 校验中\n");
                    ota_set_state(OTA_STATE_VERIFYING, NULL); 
                    ota_broadcast_progress();
                    break;
                case 3: 
                    printf("[OTA] 设备状态: 烧录中\n");
                    ota_set_state(OTA_STATE_UPGRADING, NULL); 
                    ota_broadcast_progress();
                    break;
                case 5: 
                    printf("[OTA] 设备状态: 升级成功！\n");
                    ota_set_state(OTA_STATE_SUCCESS, NULL); 
                    
                    // ========== 关键：只发送给发起方 ==========
                    pthread_mutex_lock(&g_ota_ctx.ota_mutex);
                    if (g_ota_ctx.initiator_fd > 0) {
                        printf("[OTA] 向发起方(fd=%d)发送UPGRADE_SUCCESS\n", g_ota_ctx.initiator_fd);
                        
                        // 检查发起方是否仍然连接
                        int found = 0;
                        pthread_mutex_lock(&clients_mutex);
                        for (int i = 0; i < MAX_CLIENTS; i++) {
                            if (client_fds[i] == g_ota_ctx.initiator_fd) {
                                found = 1;
                                break;
                            }
                        }
                        pthread_mutex_unlock(&clients_mutex);
                        
                        if (found) {
                            // 发送简单的成功消息
                            send_to_client(g_ota_ctx.initiator_fd, "UPGRADE_SUCCESS");
                            
                            // 或者发送带详细信息的消息
                            // char detailed_msg[128];
                            // time_t now = time(NULL);
                            // struct tm *tm_info = localtime(&now);
                            // char time_str[32];
                            // strftime(time_str, sizeof(time_str), "%H:%M:%S", tm_info);
                            // snprintf(detailed_msg, sizeof(detailed_msg), 
                            //          "UPGRADE_SUCCESS,TIME=%s,PROGRESS=100", time_str);
                            // send_to_client(g_ota_ctx.initiator_fd, detailed_msg);
                            
                            printf("[OTA] 已向发起方发送UPGRADE_SUCCESS\n");
                        } else {
                            printf("[OTA] 发起方已断开连接，无法发送UPGRADE_SUCCESS\n");
                        }
                    } else if (g_ota_ctx.initiator_fd == -1) {
                        printf("[OTA] 发起方是系统(HWY/MQTT/UDP)，不上送TCP消息\n");
                    } else {
                        printf("[OTA] 无效的发起方fd: %d\n", g_ota_ctx.initiator_fd);
                    }
                    pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
                    
                    // ========== 上报到消息队列（系统级上报） ==========
                    char success_msg[MAX_MSG_SIZE];
                    time_t now = time(NULL);
                    struct tm *tm_info = localtime(&now);
                    char timestamp[64];
                    strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", tm_info);
                    
                    snprintf(success_msg, sizeof(success_msg),
                             "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_event\":\"UPGRADE_SUCCESS\",\"ota_state\":%d,\"ota_progress\":%d,\"complete_time\":\"%s\"}}]}",
                             OTA_STATE_SUCCESS, 100, timestamp);
                    
                    // 上传到HWY进程（华为云）
                    if (mq_send_message(MSG_TYPE_TCP_TO_HWY, success_msg) == 0) {
                        printf("[OTA] 升级成功状态已上报华为云\n");
                    }
                    
                    // 上传到MQTT进程
                    if (mq_send_message(MSG_TYPE_TCP_TO_MQTT, success_msg) == 0) {
                        printf("[OTA] 升级成功状态已发送到MQTT进程\n");
                    }
                    break;
                case 6: 
                    printf("[OTA] 设备状态: 失败\n");
                    ota_set_state(OTA_STATE_FAILED, "设备上报失败"); 
                    
                    // 上传失败状态
                    char fail_msg[MAX_MSG_SIZE];
                    time_t fail_time = time(NULL);
                    struct tm *fail_tm = localtime(&fail_time);
                    char fail_timestamp[64];
                    strftime(fail_timestamp, sizeof(fail_timestamp), "%Y-%m-%d %H:%M:%S", fail_tm);
                    
                    snprintf(fail_msg, sizeof(fail_msg),
                             "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_event\":\"UPGRADE_FAILED\",\"ota_state\":%d,\"ota_progress\":%d,\"fail_time\":\"%s\",\"error\":\"设备升级失败\"}}]}",
                             OTA_STATE_FAILED, g_ota_ctx.progress, fail_timestamp);
                    
                    if (mq_send_message(MSG_TYPE_TCP_TO_HWY, fail_msg) == 0) {
                        printf("[OTA] 升级失败状态已上报\n");
                    }
                    break;
                default: 
                    printf("[OTA] 设备状态: 未知(%d)\n", state);
                    break;
            }
            
            // 更新进度
            if (progress >= 0 && progress <= 100) {
                pthread_mutex_lock(&g_ota_ctx.ota_mutex);
                g_ota_ctx.progress = progress;
                pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
            }
        } else {
            printf("[OTA] 无法解析进度消息: %s\n", cmd);
        }
        
    } else if (strstr(cmd, "OTA_SUCCESS") != NULL) {
        printf("[OTA] 设备上报OTA_SUCCESS\n");
        ota_set_state(OTA_STATE_SUCCESS, NULL);
        
        // 也向发起方发送UPGRADE_SUCCESS
        pthread_mutex_lock(&g_ota_ctx.ota_mutex);
        if (g_ota_ctx.initiator_fd > 0) {
            printf("[OTA] 向发起方(fd=%d)发送UPGRADE_SUCCESS (OTA_SUCCESS格式)\n", g_ota_ctx.initiator_fd);
            
            int found = 0;
            pthread_mutex_lock(&clients_mutex);
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (client_fds[i] == g_ota_ctx.initiator_fd) {
                    found = 1;
                    break;
                }
            }
            pthread_mutex_unlock(&clients_mutex);
            
            if (found) {
                send_to_client(g_ota_ctx.initiator_fd, "UPGRADE_SUCCESS");
            }
        }
        pthread_mutex_unlock(&g_ota_ctx.ota_mutex);
        
        // 上报到消息队列
        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);
        char timestamp[64];
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", tm_info);
        
        char success_msg[MAX_MSG_SIZE];
        snprintf(success_msg, sizeof(success_msg),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_event\":\"UPGRADE_SUCCESS\",\"ota_state\":%d,\"ota_progress\":%d,\"complete_time\":\"%s\"}}]}",
                 OTA_STATE_SUCCESS, 100, timestamp);
        
        if (mq_send_message(MSG_TYPE_TCP_TO_HWY, success_msg) == 0) {
            printf("[OTA] OTA_SUCCESS已上报华为云\n");
        }
        
    } else if (strstr(cmd, "OTA_FAILED") != NULL) {
        printf("[OTA] 设备上报OTA_FAILED\n");
        ota_set_state(OTA_STATE_FAILED, "设备上报失败");
        
        // 上报升级失败
        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);
        char timestamp[64];
        strftime(timestamp, sizeof(timestamp), "%Y-%m-%d %H:%M:%S", tm_info);
        
        char fail_msg[MAX_MSG_SIZE];
        snprintf(fail_msg, sizeof(fail_msg),
                 "{\"services\":[{\"service_id\":\"1\",\"properties\":{\"ota_event\":\"UPGRADE_FAILED\",\"ota_state\":%d,\"ota_progress\":%d,\"fail_time\":\"%s\",\"error\":\"设备上报失败\"}}]}",
                 OTA_STATE_FAILED, g_ota_ctx.progress, timestamp);
        
        if (mq_send_message(MSG_TYPE_TCP_TO_HWY, fail_msg) == 0) {
            printf("[OTA] OTA_FAILED已上报华为云\n");
        }
        
    } else if (strstr(cmd, "OTA_START,") != NULL) {
        printf("[OTA] 忽略网关下发的OTA_START指令\n");
        
    } else {
        printf("[OTA] 未知OTA指令: %s\n", cmd);
    }
}

// 检查来自HWY和MQTT客户端的消息
void check_client_messages(void) {
    char msg_buffer[MAX_MSG_SIZE];

    // 检查来自HWY客户端的消息
    if (mq_receive_message(MSG_TYPE_HWY_TO_TCP, msg_buffer, sizeof(msg_buffer), IPC_NOWAIT) == 0) {
        printf("收到HWY客户端消息: %s\n", msg_buffer);

        if (strstr(msg_buffer, "OTA_") != NULL) {
            printf("[HWY->TCP] 处理OTA指令: %s\n", msg_buffer);
            
            if (strstr(msg_buffer, "OTA_START") != NULL) {
                // HWY通过消息队列发起，没有具体的client_fd，用-1表示
                ota_start_upgrade_by_initiator(-1, "HWY_SYSTEM");
            } else {
                pthread_mutex_lock(&clients_mutex);
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (client_fds[i] > 0) {
                        send_to_client(client_fds[i], msg_buffer);
                    }
                }
                pthread_mutex_unlock(&clients_mutex);
            }
            return;
        }

        pthread_mutex_lock(&clients_mutex);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (client_fds[i] > 0) {
                send_to_client(client_fds[i], msg_buffer);
            }
        }
        pthread_mutex_unlock(&clients_mutex);
    }

    // 检查来自MQTT客户端的消息
    if (mq_receive_message(MSG_TYPE_MQTT_TO_TCP, msg_buffer, sizeof(msg_buffer), IPC_NOWAIT) == 0) {
        printf("收到MQTT客户端消息: %s\n", msg_buffer);

        if (strstr(msg_buffer, "OTA_") != NULL) {
            printf("[MQTT->TCP] 处理OTA指令: %s\n", msg_buffer);
            
            if (strstr(msg_buffer, "OTA_START") != NULL) {
                ota_start_upgrade_by_initiator(-1, "MQTT_SYSTEM");
            } else {
                pthread_mutex_lock(&clients_mutex);
                for (int i = 0; i < MAX_CLIENTS; i++) {
                    if (client_fds[i] > 0) {
                        send_to_client(client_fds[i], msg_buffer);
                    }
                }
                pthread_mutex_unlock(&clients_mutex);
            }
            
            if (mq_send_message(MSG_TYPE_TCP_TO_HWY, msg_buffer) == 0) {
                printf("OTA指令已转发给HWY进程: %s\n", msg_buffer);
            }
            return;
        }

        pthread_mutex_lock(&clients_mutex);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (client_fds[i] > 0) {
                send_to_client(client_fds[i], msg_buffer);
            }
        }
        pthread_mutex_unlock(&clients_mutex);
        
        if (mq_send_message(MSG_TYPE_TCP_TO_HWY, msg_buffer) == 0) {
            printf("MQTT消息已转发给HWY进程: %s\n", msg_buffer);
        }
    }

    ota_check_timeout();
}

// TCP客户端处理线程函数
void* tcp_client_thread(void* arg) {
    client_thread_args_t* args = (client_thread_args_t*)arg;
    int client_fd = args->client_fd;
    struct sockaddr_in client_addr = args->client_addr;

    printf("启动TCP客户端处理线程: %s:%d\n", inet_ntoa(client_addr.sin_addr),
           ntohs(client_addr.sin_port));

    add_client(client_fd);
    free(args);

    char buffer[BUFFER_SIZE];
    int connection_active = 1;

    while (connection_active && g_running) {
        fd_set readfds;
        struct timeval timeout = {1, 0};

        FD_ZERO(&readfds);
        FD_SET(client_fd, &readfds);

        int ready = select(client_fd + 1, &readfds, NULL, NULL, &timeout);

        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("TCP客户端select失败");
            break;
        }

        if (ready > 0 && FD_ISSET(client_fd, &readfds)) {
            ssize_t bytes_received = recv(client_fd, buffer, BUFFER_SIZE - 1, 0);

            if (bytes_received <= 0) {
                if (bytes_received == 0) {
                    printf("TCP客户端 %s:%d 断开连接\n", inet_ntoa(client_addr.sin_addr),
                           ntohs(client_addr.sin_port));
                } else {
                    perror("TCP recv失败");
                }
                connection_active = 0;
                break;
            }

            buffer[bytes_received] = '\0';
            printf("收到TCP客户端原始数据: %s\n", buffer);

            // ========== 客户端直接发送OTA_UPGRADE_START ==========
            if (strstr(buffer, "OTA_UPGRADE_START") != NULL) {
                printf("[TCP客户端] 收到OTA_UPGRADE_START指令，来自: %s:%d\n", 
                       inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
                
                char initiator_info[64];
                snprintf(initiator_info, sizeof(initiator_info), "%s:%d", 
                         inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
                
                ota_start_upgrade_by_initiator(client_fd, initiator_info);
                
                // send_to_client(client_fd, "OTA_UPGRADE_ACK,START_OK");
                continue;
            }
            
            // ========== 客户端发送OTA_START ==========
            if (strstr(buffer, "OTA_START") != NULL && 
                !strstr(buffer, "OTA_START_RESPONSE")) {
                printf("[TCP客户端] 收到OTA_START指令，来自: %s:%d\n", 
                       inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
                
                char initiator_info[64];
                snprintf(initiator_info, sizeof(initiator_info), "%s:%d", 
                         inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
                
                ota_start_upgrade_by_initiator(client_fd, initiator_info);
                continue;
            }
            
            // ========== 处理混合消息（OTA + JSON） ==========
            char ota_msg[256] = {0};
            char json_data[1024] = {0};
            
            if (split_mixed_message(buffer, ota_msg, json_data)) {
                printf("成功分离消息:\n");
                printf("  OTA部分: %s\n", ota_msg);
                printf("  JSON部分: %s\n", json_data);
                
                process_ota_messages(ota_msg, inet_ntoa(client_addr.sin_addr));
                
                if (strlen(json_data) > 0) {
                    if (mq_send_message(MSG_TYPE_TCP_TO_MQTT, json_data) == 0) {
                        printf("JSON数据已发送到MQTT进程: %s\n", json_data);
                    }
                    
                    char huawei_format[MAX_MSG_SIZE];
                    snprintf(huawei_format, sizeof(huawei_format),
                             "{\"services\":[{\"service_id\":\"1\",\"properties\":%s}]}",
                             json_data);
                    
                    if (mq_send_message(MSG_TYPE_TCP_TO_HWY, huawei_format) == 0) {
                        printf("数据已发送到HWY进程: %s\n", huawei_format);
                    }
                }
                continue;
            }
            
            // ========== 处理纯OTA消息 ==========
            if (strstr(buffer, "OTA_") != NULL) {
                printf("收到纯OTA消息: %s\n", buffer);
                process_ota_messages(buffer, inet_ntoa(client_addr.sin_addr));
                continue;
            }
            
            // ========== 处理纯JSON数据 ==========
            if (strlen(buffer) > 0 && buffer[0] == '{' && buffer[strlen(buffer)-1] == '}') {
                printf("收到纯JSON数据: %s\n", buffer);
                
                if (mq_send_message(MSG_TYPE_TCP_TO_MQTT, buffer) == 0) {
                    printf("JSON数据已发送到MQTT进程: %s\n", buffer);
                }
                
                char huawei_format[MAX_MSG_SIZE];
                snprintf(huawei_format, sizeof(huawei_format),
                         "{\"services\":[{\"service_id\":\"1\",\"properties\":%s}]}",
                         buffer);
                
                if (mq_send_message(MSG_TYPE_TCP_TO_HWY, huawei_format) == 0) {
                    printf("数据已发送到HWY进程: %s\n", huawei_format);
                }
                continue;
            }
            
            printf("未识别消息格式: %s\n", buffer);
        }
    }

    remove_client(client_fd);
    close(client_fd);
    printf("TCP客户端线程结束: %s:%d\n", inet_ntoa(client_addr.sin_addr),
           ntohs(client_addr.sin_port));
    return NULL;
}

// TCP服务器线程函数
void* tcp_server_thread(void* arg) {
    thread_args_t* args = (thread_args_t*)arg;
    int tcp_sockfd = args->sockfd;
    free(args);
    
    printf("=== TCP服务器线程启动，socket fd: %d ===\n", tcp_sockfd);

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        fd_set readfds;
        struct timeval timeout = {1, 0};

        FD_ZERO(&readfds);
        FD_SET(tcp_sockfd, &readfds);

        int ready = select(tcp_sockfd + 1, &readfds, NULL, NULL, &timeout);

        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("TCP服务器select失败");
            break;
        }

        if (ready == 0) {
            check_client_messages();
            continue;
        }

        if (FD_ISSET(tcp_sockfd, &readfds)) {
            int client_fd = accept(tcp_sockfd, (struct sockaddr*)&client_addr, &client_len);

            if (client_fd >= 0) {
                printf("新的TCP客户端连接: %s:%d\n", inet_ntoa(client_addr.sin_addr),
                       ntohs(client_addr.sin_port));

                pthread_t client_thread;
                client_thread_args_t* args = malloc(sizeof(client_thread_args_t));
                if (args != NULL) {
                    args->client_fd = client_fd;
                    args->client_addr = client_addr;

                    if (pthread_create(&client_thread, NULL, tcp_client_thread, args) != 0) {
                        perror("TCP客户端线程创建失败");
                        close(client_fd);
                        free(args);
                    } else {
                        pthread_detach(client_thread);
                        printf("TCP客户端处理线程已启动\n");
                    }
                } else {
                    perror("内存分配失败");
                    close(client_fd);
                }
            } else {
                if (errno != EINTR) {
                    perror("TCP accept失败");
                }
            }
        }
    }

    printf("TCP服务器线程结束\n");
    return NULL;
}

// UDP服务器线程函数
void* udp_server_thread(void* arg) {
    thread_args_t* args = (thread_args_t*)arg;
    int udp_sockfd = args->sockfd;
    free(args);
    
    printf("=== UDP服务器线程启动 ===\n");

    while (g_running) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        char buffer[BUFFER_SIZE_UDP];

        fd_set readfds;
        struct timeval timeout = {1, 0};

        FD_ZERO(&readfds);
        FD_SET(udp_sockfd, &readfds);

        int ready = select(udp_sockfd + 1, &readfds, NULL, NULL, &timeout);

        if (ready < 0) {
            if (errno == EINTR) continue;
            perror("UDP服务器select失败");
            break;
        }

        if (ready > 0 && FD_ISSET(udp_sockfd, &readfds)) {
            memset(buffer, 0, BUFFER_SIZE_UDP);
            ssize_t recv_len = recvfrom(udp_sockfd, buffer, BUFFER_SIZE_UDP - 1, 0,
                                        (struct sockaddr*)&client_addr, &client_len);

            if (recv_len > 0) {
                buffer[recv_len] = '\0';
                printf("[UDP广播] 从 %s:%d 接收到: %s\n", inet_ntoa(client_addr.sin_addr),
                       ntohs(client_addr.sin_port), buffer);
                process_udp_broadcast(buffer, recv_len, &client_addr, udp_sockfd);
            }
        }

        check_udp_message_queue();
    }

    printf("UDP服务器线程结束\n");
    return NULL;
}

// 检查UDP消息队列
void check_udp_message_queue() {
    char udp_msg[MAX_MSG_SIZE];
    if (mq_receive_message(MSG_TYPE_UDP_BROADCAST, udp_msg, sizeof(udp_msg), IPC_NOWAIT) == 0) {
        printf("从消息队列收到UDP广播消息: %s\n", udp_msg);
    }
}

// ============== main函数 ==============
int main(int argc, char const* argv[]) {
    int tcp_sockfd, udp_sockfd;
    struct sockaddr_in tcp_addr, udp_addr;
    pthread_t tcp_thread, udp_thread;
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    ota_init();
    
    printf("=== TCP/UDP服务器启动 ===\n");
    if (mq_init() < 0) {
        fprintf(stderr, "消息队列初始化失败！\n");
        exit(EXIT_FAILURE);
    }
    
    tcp_sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp_sockfd < 0) {
        perror("TCP socket创建失败");
        mq_destroy();
        return -1;
    }
    
    int opt = 1;
    if (setsockopt(tcp_sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("TCP setsockopt失败");
    }
    
    memset(&tcp_addr, 0, sizeof(tcp_addr));
    tcp_addr.sin_family = AF_INET;
    tcp_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    tcp_addr.sin_port = htons(PORT);
    
    if (bind(tcp_sockfd, (struct sockaddr*)&tcp_addr, sizeof(tcp_addr)) < 0) {
        perror("TCP bind失败");
        fprintf(stderr, "错误码: %d, 绑定端口: %d\n", errno, PORT);
        close(tcp_sockfd);
        mq_destroy();
        return -1;
    }
    
    if (listen(tcp_sockfd, BACKLOG) < 0) {
        perror("TCP listen失败");
        close(tcp_sockfd);
        mq_destroy();
        return -1;
    }
    
    char local_ip[INET_ADDRSTRLEN] = {0};
    if (get_local_ip(local_ip)) {
        printf("本地IP地址: %s\n", local_ip);
    }
    printf("TCP服务器启动在 0.0.0.0:%d (监听所有接口)\n", PORT);
    
    udp_sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp_sockfd < 0) {
        perror("UDP socket创建失败");
        close(tcp_sockfd);
        mq_destroy();
        return -1;
    }
    
    int broadcast_enable = 1;
    if (setsockopt(udp_sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("UDP setsockopt SO_REUSEADDR失败");
    }
    if (setsockopt(udp_sockfd, SOL_SOCKET, SO_BROADCAST, &broadcast_enable,
                   sizeof(broadcast_enable)) < 0) {
        perror("UDP setsockopt SO_BROADCAST失败");
    }
    
    memset(&udp_addr, 0, sizeof(udp_addr));
    udp_addr.sin_family = AF_INET;
    udp_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    udp_addr.sin_port = htons(PORT_UDP);
    
    if (bind(udp_sockfd, (struct sockaddr*)&udp_addr, sizeof(udp_addr)) < 0) {
        perror("UDP bind失败");
        close(tcp_sockfd);
        close(udp_sockfd);
        mq_destroy();
        return -1;
    }
    printf("UDP广播接收器监听端口: %d\n", PORT_UDP);
    
    thread_args_t* tcp_args = malloc(sizeof(thread_args_t));
    thread_args_t* udp_args = malloc(sizeof(thread_args_t));
    
    if (!tcp_args || !udp_args) {
        perror("内存分配失败");
        close(tcp_sockfd);
        close(udp_sockfd);
        mq_destroy();
        return -1;
    }
    
    tcp_args->sockfd = tcp_sockfd;
    udp_args->sockfd = udp_sockfd;
    
    printf("=== 服务器初始化完成，启动线程 ===\n");
    if (pthread_create(&tcp_thread, NULL, tcp_server_thread, tcp_args) != 0) {
        fprintf(stderr, "TCP服务器线程创建失败！\n");
        free(tcp_args);
        free(udp_args);
        close(tcp_sockfd);
        close(udp_sockfd);
        mq_destroy();
        return -1;
    }
    
    if (pthread_create(&udp_thread, NULL, udp_server_thread, udp_args) != 0) {
        fprintf(stderr, "UDP服务器线程创建失败！\n");
        g_running = 0;
        free(tcp_args);
        free(udp_args);
        close(tcp_sockfd);
        close(udp_sockfd);
        mq_destroy();
        return -1;
    }
    
    printf("TCP和UDP服务器线程已启动\n");
    printf("等待客户端连接... (按 Ctrl+C 退出)\n");
    
    while (g_running) {
        sleep(1);
    }
    
    printf("正在关闭服务器...\n");
    
    pthread_join(tcp_thread, NULL);
    pthread_join(udp_thread, NULL);
    
    close(tcp_sockfd);
    close(udp_sockfd);
    
    free(tcp_args);
    free(udp_args);
    
    mq_destroy();
    printf("服务器已安全退出\n");
    
    return 0;
}
// mq_common.c
#include "mq_common.h"
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/sem.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>

// 共享内存核心定义
#define SHM_KEY 0x87654321  // 共享内存的唯一标识（key）
#define SEM_KEY 0x11223344 // 信号量的唯一标识（key）

// 共享内存数据结构体
typedef struct {
    int mqtt_to_tcp_ready; // 消息就绪标记（1=有数据，0=无数据）
    char mqtt_to_tcp_data[MAX_MSG_SIZE]; // 消息内容
    // 以下是其他消息通道（结构一致，仅名称不同）
    int tcp_to_mqtt_ready;
    char tcp_to_mqtt_data[MAX_MSG_SIZE];
    
    int hwy_to_tcp_ready;
    char hwy_to_tcp_data[MAX_MSG_SIZE];
    
    int tcp_to_hwy_ready;
    char tcp_to_hwy_data[MAX_MSG_SIZE];
    
    int udp_broadcast_ready;
    char udp_broadcast_data[MAX_MSG_SIZE];
    
    int exit_ready;
    char exit_data[MAX_MSG_SIZE];
} ShmData;

// 全局共享内存指针和信号量ID
static ShmData* g_shm_ptr = NULL;
static int g_semid = -1;

// 在mq_common.c开头增加semun的定义
// 定义semun联合体（信号量控制需要，部分系统未默认定义）
union semun {
    int val; // 用于SETVAL（设置信号量值）
    struct semid_ds *buf; // 用于IPC_STAT/IPC_SET
    unsigned short *array; // 用于GETALL/SETALL
    struct seminfo *__buf;// 用于IPC_INFO
};

// P操作（申请锁：信号量-1，若无锁则阻塞）
static int sem_p() {
    struct sembuf sem_op = {0, -1, 0}; // 移除SEM_UNDO（避免进程异常退出时自动还原）
    return semop(g_semid, &sem_op, 1); // 操作1个信号量，序号0，值-1
}
// V操作（释放锁：信号量+1）
static int sem_v() {
    struct sembuf sem_op = {0, 1, 0};  // 移除SEM_UNDO
    return semop(g_semid, &sem_op, 1);
}

// 初始化
int mq_init(void) {
    // 创建/获取信号量
    g_semid = semget(SEM_KEY, 1, IPC_CREAT | 0666);
    if (g_semid < 0) {
        perror("semget failed");
        return -1;
    }
    
    // 初始化信号量值为1
    union semun {
        int val;
    } sem_union;
    sem_union.val = 1;
   if (semctl(g_semid, 0, SETVAL, sem_union) == -1) {
        perror("semctl SETVAL failed"); // 增加错误打印
        semctl(g_semid, 0, IPC_RMID);   // 清理无效信号量
        g_semid = -1;
        return -1;
    }

    // 创建/获取共享内存
    int shmid = shmget(SHM_KEY, sizeof(ShmData), IPC_CREAT | 0666);
    if (shmid < 0) {
        perror("shmget failed");
        semctl(g_semid, 0, IPC_RMID);// 信号量创建成功，但共享内存失败→清理信号量
        g_semid = -1;
        return -1;
    }

    // 映射共享内存
    g_shm_ptr = (ShmData*)shmat(shmid, NULL, 0);
    if (g_shm_ptr == (void*)-1) {
        perror("shmat failed");
        shmctl(shmid, IPC_RMID, NULL);
        semctl(g_semid, 0, IPC_RMID);
        g_semid = -1;
        return -1;
    }

    // 初始化共享内存
    memset(g_shm_ptr, 0, sizeof(ShmData));

    printf("共享内存初始化成功 [shm_key: 0x%x, sem_key: 0x%x]\n", SHM_KEY, SEM_KEY);
    return 0;
}

// 发送消息
int mq_send_message(long mtype, const char* data) {
    //资源未初始化/数据为空→直接返回错误
    if (g_shm_ptr == NULL || g_semid == -1) {
        fprintf(stderr, "共享内存未初始化\n");
        return -1;
    }
    if (data == NULL) {
        fprintf(stderr, "发送数据为空\n");
        return -1;
    }
//加锁（申请信号量，确保同一时间只有一个进程写）
    if (sem_p() < 0) {
        perror("sem_p failed");
        return -1;
    }

    int ret = 0;
    //根据消息类型，写入对应通道的缓冲区
    switch (mtype) {
        case MSG_TYPE_MQTT_TO_TCP:
            strncpy(g_shm_ptr->mqtt_to_tcp_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->mqtt_to_tcp_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->mqtt_to_tcp_ready = 1;
            break;
        case MSG_TYPE_TCP_TO_MQTT:
            strncpy(g_shm_ptr->tcp_to_mqtt_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->tcp_to_mqtt_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->tcp_to_mqtt_ready = 1;
            break;
        case MSG_TYPE_HWY_TO_TCP:
            strncpy(g_shm_ptr->hwy_to_tcp_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->hwy_to_tcp_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->hwy_to_tcp_ready = 1;
            break;
        case MSG_TYPE_TCP_TO_HWY:
            strncpy(g_shm_ptr->tcp_to_hwy_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->tcp_to_hwy_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->tcp_to_hwy_ready = 1;
            break;
        case MSG_TYPE_UDP_BROADCAST:
            strncpy(g_shm_ptr->udp_broadcast_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->udp_broadcast_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->udp_broadcast_ready = 1;
            break;
        case MSG_TYPE_EXIT:
            strncpy(g_shm_ptr->exit_data, data, MAX_MSG_SIZE - 1);
            g_shm_ptr->exit_data[MAX_MSG_SIZE - 1] = '\0';
            g_shm_ptr->exit_ready = 1;
            break;
        default:
            fprintf(stderr, "无效的消息类型: %ld\n", mtype);
            ret = -1;
            break;
    }
//解锁（释放信号量）
    sem_v();
 // 打印成功日志，返回结果
    if (ret == 0) {
        printf("共享内存发送消息成功 [类型:%ld]: %s\n", mtype, data);
    }
    return ret;
}

// 接收消息
int mq_receive_message(long mtype, char* buffer, size_t buffer_size, int flags) {
    if (g_shm_ptr == NULL || g_semid == -1) {
        fprintf(stderr, "共享内存未初始化\n");
        return -1;
    }
    if (buffer == NULL || buffer_size < MAX_MSG_SIZE) {
        fprintf(stderr, "缓冲区无效\n");
        return -1;
    }

    if (sem_p() < 0) {
        perror("sem_p failed");
        return -1;
    }

    int has_data = 0;
    memset(buffer, 0, buffer_size);
    switch (mtype) {
        case MSG_TYPE_MQTT_TO_TCP:
            if (g_shm_ptr->mqtt_to_tcp_ready == 1) {
                strncpy(buffer, g_shm_ptr->mqtt_to_tcp_data, buffer_size - 1);
                g_shm_ptr->mqtt_to_tcp_ready = 0;
                has_data = 1;
            }
            break;
        case MSG_TYPE_TCP_TO_MQTT:
            if (g_shm_ptr->tcp_to_mqtt_ready == 1) {
                strncpy(buffer, g_shm_ptr->tcp_to_mqtt_data, buffer_size - 1);
                g_shm_ptr->tcp_to_mqtt_ready = 0;
                has_data = 1;
            }
            break;
        case MSG_TYPE_HWY_TO_TCP:
            if (g_shm_ptr->hwy_to_tcp_ready == 1) {
                strncpy(buffer, g_shm_ptr->hwy_to_tcp_data, buffer_size - 1);
                g_shm_ptr->hwy_to_tcp_ready = 0;
                has_data = 1;
            }
            break;
        case MSG_TYPE_TCP_TO_HWY:
            if (g_shm_ptr->tcp_to_hwy_ready == 1) {
                strncpy(buffer, g_shm_ptr->tcp_to_hwy_data, buffer_size - 1);
                g_shm_ptr->tcp_to_hwy_ready = 0;
                has_data = 1;
            }
            break;
        case MSG_TYPE_UDP_BROADCAST:
            if (g_shm_ptr->udp_broadcast_ready == 1) {
                strncpy(buffer, g_shm_ptr->udp_broadcast_data, buffer_size - 1);
                g_shm_ptr->udp_broadcast_ready = 0;
                has_data = 1;
            }
            break;
        case MSG_TYPE_EXIT:
            if (g_shm_ptr->exit_ready == 1) {
                strncpy(buffer, g_shm_ptr->exit_data, buffer_size - 1);
                g_shm_ptr->exit_ready = 0;
                has_data = 1;
            }
            break;
        default:
            fprintf(stderr, "无效的消息类型: %ld\n", mtype);
            sem_v();
            return -1;
    }

    sem_v();

    if ((flags & IPC_NOWAIT) && !has_data) {
        return -1;
    }
    return has_data ? 0 : -1;
}

// 销毁
void mq_destroy(void) {
    if (g_shm_ptr != NULL) {
        shmdt(g_shm_ptr);
        g_shm_ptr = NULL;
        printf("共享内存映射已解除\n");
    }
    if (g_semid != -1) {
        int shmid = shmget(SHM_KEY, sizeof(ShmData), 0666);
        if (shmid >= 0) shmctl(shmid, IPC_RMID, NULL);
        semctl(g_semid, 0, IPC_RMID);
        g_semid = -1;
        printf("共享内存和信号量已销毁\n");
    }
}
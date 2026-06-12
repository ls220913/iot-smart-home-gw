#!/usr/bin/env bash
set -euo pipefail  # 开启严格模式，捕获未定义变量、管道错误等

# 步骤1：依赖检查函数
check_dependency() {
    local tool=$1
    local required=${2:-1}  # 1=必需依赖，0=可选依赖
    if ! command -v "$tool" &> /dev/null; then
        if [ $required -eq 1 ]; then
            echo "错误：缺少必需依赖工具 $tool，请先安装！" >&2
            exit 1
        else
            echo "警告：缺少可选依赖工具 $tool，可能影响功能！" >&2
        fi
    fi
}

# 检查核心依赖（必需）
check_dependency "bash"
check_dependency "make"
# 检查终端工具（可选，兼容无桌面环境）
check_dependency "gnome-terminal" 0

# 步骤2：编译项目（保留错误输出，方便调试）
echo "开始编译项目..." >&2
make clean && make || {
    echo "错误：项目编译失败！" >&2
    exit 1
}

# 步骤3：终端窗口配置参数
WINDOW_WIDTH=70          # 终端宽度（字符数）
WINDOW_HEIGHT=24         # 终端高度（字符数）
START_X=50               # 起始X坐标（像素）
START_Y=50               # 起始Y坐标（像素）
HORIZONTAL_GAP=100       # 终端水平间距（像素）
VERTICAL_GAP=20          # 终端垂直间距（像素）
COLUMNS_PER_ROW=3        # 每行显示的终端数

# 步骤4：任务列表（标题与程序路径对应，已同步YYZ→HWY）
TASKS=(
    "MQTT客户端" "./mqtt_client"
    "TCP服务端" "./tcp_server"
    "HWY程序" "./hwy"
)

# 步骤5：检查任务程序是否存在且可执行
echo "检查程序文件..." >&2
for ((i=0; i<${#TASKS[@]}; i+=2)); do
     title=${TASKS[$i]}
     cmd=${TASKS[$i+1]}
    if [ ! -f "$cmd" ]; then
        echo "错误：程序文件 $cmd 不存在！" >&2
        exit 1
    fi
    if [ ! -x "$cmd" ]; then
        echo "错误：程序 $cmd 无执行权限，添加权限..." >&2
        chmod +x "$cmd" || {
            echo "错误：无法为 $cmd 添加执行权限！" >&2
            exit 1
        }
    fi
done

# 步骤6：自动计算位置并启动终端
echo "启动终端进程..." >&2
for ((i=0; i<${#TASKS[@]}; i+=2)); do
     title=${TASKS[$i]}
     cmd=${TASKS[$i+1]}
     task_index=$((i/2))
     col=$((task_index % COLUMNS_PER_ROW))
     row=$((task_index / COLUMNS_PER_ROW))
    
    # 计算终端窗口坐标（字符→像素换算：1字符≈8像素宽，18像素高）
     x=$((START_X + col * (WINDOW_WIDTH * 8 + HORIZONTAL_GAP)))
     y=$((START_Y + row * (WINDOW_HEIGHT * 18 + VERTICAL_GAP)))
    
    # 启动终端并执行程序，程序退出后保留终端
    gnome-terminal --title="$title" \
                   --geometry=${WINDOW_WIDTH}x${WINDOW_HEIGHT}+$x+$y \
                   -- bash -c "echo '启动 $title...'; $cmd; echo '程序退出，按任意键关闭终端...'; read -n1; exit" &
    
    # 检查终端启动状态
    if [ $? -ne 0 ]; then
        echo "警告：启动 $title 终端失败，请检查环境！" >&2
    fi
    sleep 0.5  # 延迟启动，避免资源竞争
done

echo "所有进程已启动！" >&2
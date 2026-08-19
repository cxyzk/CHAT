#!/usr/bin/env bash
#
# Chat 项目一键启动/停止脚本
#
# 支持两种部署模式:
#   single  单机单端口     : 1 个 ChatServer @ 6000, 客户端直连
#   cluster nginx 单机多实例: 3 个 ChatServer @ 6001/6002/6003 + nginx(TCP 负载均衡) @ 6000
#
# 用法:
#   ./scripts/start.sh single             # 启动单机单端口模式 (ChatServer:6000)
#   ./scripts/start.sh cluster            # 启动 nginx 多实例模式 (ChatServer:6001~6003 + nginx:6000)
#   ./scripts/start.sh stop               # 停止本项目启动的所有进程 (ChatServer + nginx)
#   ./scripts/start.sh status             # 查看各进程运行状态
#   ./scripts/start.sh restart <模式>     # 等价于 stop 后再启动指定模式
#
# 依赖: MySQL / Redis 需先行就绪 (脚本会做轻量探测, 不可用仅告警不中止)
#
set -u

# ---------- 路径 ----------
BASE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN_DIR="$BASE_DIR/bin"
LOG_DIR="$BASE_DIR/logs"
NGINX_CONF="$BASE_DIR/config/nginx.conf"

# ---------- 实例配置 ----------
SINGLE_PORT=6000                                    # 单机单端口模式的端口
CLUSTER_PORTS=(6001 6002 6003)                      # nginx 多实例的后端端口 (需与 nginx.conf upstream 一致)
ENTRY_PORT=6000                                     # 入口端口 (直连 / nginx listen)

mkdir -p "$LOG_DIR"

# ---------- 工具函数 ----------
pid_file() { echo "$LOG_DIR/chat_server_$1.pid"; }

server_running() {
    [ -f "$(pid_file "$1")" ] && kill -0 "$(cat "$(pid_file "$1")")" 2>/dev/null
}

nginx_running() {
    [ -f "$LOG_DIR/nginx.pid" ] && kill -0 "$(cat "$LOG_DIR/nginx.pid")" 2>/dev/null
}

port_in_use() { ss -ltn 2>/dev/null | awk '{print $4}' | grep -q ":$1\$"; }

check_deps() {
    if command -v redis-cli >/dev/null 2>&1; then
        redis-cli ping >/dev/null 2>&1 \
            && echo "  [OK]   Redis 可连接" \
            || echo "  [WARN] Redis (6379) 未能连接, 请确认已启动 (跨服消息依赖它)"
    else
        echo "  [WARN] 未找到 redis-cli, 跳过 Redis 检查"
    fi
    if command -v mysqladmin >/dev/null 2>&1; then
        mysqladmin ping >/dev/null 2>&1 \
            && echo "  [OK]   MySQL 可连接" \
            || echo "  [WARN] MySQL (3306) 未能连接, 请确认已启动 (数据持久化依赖它)"
    else
        echo "  [WARN] 未找到 mysqladmin, 跳过 MySQL 检查"
    fi
}

# ---------- ChatServer ----------
start_one_server() {
    local port="$1"
    if server_running "$port"; then
        echo "  [SKIP] ChatServer@$port 已在运行 (pid $(cat "$(pid_file "$port")"))"
        return 0
    fi
    if port_in_use "$port"; then
        echo "  [ERR]  端口 $port 已被其他进程占用, 跳过"
        return 1
    fi
    nohup "$BIN_DIR/ChatServer" "$port" >> "$LOG_DIR/chat_server_$port.log" 2>&1 &
    echo $! > "$(pid_file "$port")"
    echo "  [OK]   ChatServer@$port 启动 (pid $!)  日志: logs/chat_server_$port.log"
}

stop_one_server() {
    local port="$1" pid
    local pidf; pidf="$(pid_file "$port")"
    if [ -f "$pidf" ]; then
        pid="$(cat "$pidf")"
        if kill -0 "$pid" 2>/dev/null; then
            kill "$pid" 2>/dev/null
            local i
            for i in $(seq 1 20); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
            kill -0 "$pid" 2>/dev/null && kill -9 "$pid" 2>/dev/null
            echo "  [STOP] ChatServer@$port (pid $pid)"
        else
            echo "  [INFO] ChatServer@$port 未在运行, 清理 pid 文件"
        fi
        rm -f "$pidf"
    fi
    # 兜底: 清理脚本未记录(手动启动)的同端口 ChatServer 实例
    if pkill -f "ChatServer $port\$" 2>/dev/null; then
        sleep 0.2
        pkill -9 -f "ChatServer $port\$" 2>/dev/null   # 未及时退出的强制补一枪
        echo "  [STOP] ChatServer@$port (手动启动的进程, 已兜底清理)"
    fi
}

# ---------- nginx ----------
start_nginx() {
    if ! command -v nginx >/dev/null 2>&1; then
        echo "  [ERR] 未找到 nginx, 请先安装 (apt install nginx, 需 stream 模块)"
        return 1
    fi
    if nginx_running; then
        echo "  [SKIP] nginx 已在运行 (pid $(cat "$LOG_DIR/nginx.pid"))"
        return 0
    fi
    # 校验和启动都用 -g 覆盖 pid 文件到 logs/ (否则默认写 /run/nginx.pid, 非 root 权限不足)
    nginx -t -c "$NGINX_CONF" -g "pid $LOG_DIR/nginx.pid;" >/dev/null 2>&1 || {
        echo "  [ERR] nginx 配置校验失败: $NGINX_CONF"
        nginx -t -c "$NGINX_CONF" -g "pid $LOG_DIR/nginx.pid;"
        return 1
    }
    # -g 全局指令指定 pid 文件, 便于 stop 精确管理本项目 nginx
    nginx -c "$NGINX_CONF" -g "pid $LOG_DIR/nginx.pid;"
    echo "  [OK]   nginx 启动 (pid $(cat "$LOG_DIR/nginx.pid" 2>/dev/null || echo '?')). 入口: 0.0.0.0:$ENTRY_PORT"
    echo "          确认: config/nginx.conf 内 access_log/error_log 的绝对路径需与本机路径一致"
}

stop_nginx() {
    if [ ! -f "$LOG_DIR/nginx.pid" ]; then echo "  [INFO] nginx 未在管理范围内, 跳过"; return 0; fi
    nginx -c "$NGINX_CONF" -g "pid $LOG_DIR/nginx.pid;" -s quit 2>/dev/null \
        && echo "  [STOP] nginx (优雅退出)" || echo "  [INFO] nginx 停止指令未生效"
    rm -f "$LOG_DIR/nginx.pid"
}

# ---------- 子命令 ----------
cmd_single() {
    if port_in_use "$ENTRY_PORT"; then
        echo "  [ERR] 入口端口 $ENTRY_PORT 已被占用 (可能已有集群/实例运行), 请先 ./scripts/start.sh stop"
        return 1
    fi
    echo "== 模式: 单机单端口 (ChatServer@$SINGLE_PORT, 客户端直连 :$SINGLE_PORT) =="
    check_deps
    start_one_server "$SINGLE_PORT"
    echo "  客户端: $BIN_DIR/ChatClient 127.0.0.1 $SINGLE_PORT"
}

cmd_cluster() {
    if port_in_use "$ENTRY_PORT"; then
        echo "  [ERR] 入口端口 $ENTRY_PORT 已被占用 (请确认没有 single/其他进程占用), 先 ./scripts/start.sh stop"
        return 1
    fi
    echo "== 模式: nginx 单机多实例 (ChatServer@${CLUSTER_PORTS[*]} + nginx@$ENTRY_PORT) =="
    check_deps
    local p
    for p in "${CLUSTER_PORTS[@]}"; do start_one_server "$p"; done
    start_nginx
    echo "  客户端: $BIN_DIR/ChatClient 127.0.0.1 $ENTRY_PORT   (经 nginx 负载均衡)"
}

cmd_stop() {
    echo "== 停止 nginx =="
    stop_nginx
    echo "== 停止后端实例 =="
    local p
    for p in "${CLUSTER_PORTS[@]}"; do stop_one_server "$p"; done
    stop_one_server "$SINGLE_PORT"
    echo "  全部已停止"
}

cmd_status() {
    local p s
    for p in "${CLUSTER_PORTS[@]}"; do
        s=$(server_running "$p" && echo "运行中" || echo "未运行")
        echo "  ChatServer@$p   $s"
    done
    s=$(server_running "$SINGLE_PORT" && echo "运行中" || echo "未运行")
    echo "  ChatServer@$SINGLE_PORT   $s"
    s=$(nginx_running && echo "运行中" || echo "未运行")
    echo "  nginx@$ENTRY_PORT   $s"
}

# ---------- 入口 ----------
case "${1:-help}" in
    single)   cmd_single ;;
    cluster)  cmd_cluster ;;
    stop)     cmd_stop ;;
    status)   cmd_status ;;
    restart)  cmd_stop; shift; case "${1:-cluster}" in single) cmd_single;; *) cmd_cluster;; esac ;;
    *)
        echo "用法: $0 {single|cluster|stop|status|restart [single|cluster]}"
        echo "  single   单机单端口 (ChatServer:6000)"
        echo "  cluster  nginx 单机多实例 (6001+6002+6003 -> nginx:6000)"
        echo "  stop     停止所有本项目进程"
        echo "  status   查看运行状态"
        exit 1
        ;;
esac

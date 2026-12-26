#!/usr/bin/env bash
# SDK API 探针（PLAN §9）：支撑 docs/macOS-IPC机制调研.md 定稿。
# 输出 markdown 表进 CI 日志；结果留档 macos/RESULTS.md（收尾期）。
set -u

SDK="$(xcrun --show-sdk-path 2>/dev/null)"
SW_VERS="$(sw_vers 2>/dev/null | paste -sd '; ' -)"
XCODE="$(xcodebuild -version 2>/dev/null | head -1)"
STATUS=0

echo "## SDK API 探针（$(date -u +%Y-%m-%dT%H:%MZ)）"
echo "- 环境: ${SW_VERS} | ${XCODE}"
echo "- SDK: ${SDK}"
echo ""
echo "| 探针 | 结果 | 详情 |"
echo "|---|---|---|"

probe() { # name, expected, actual
    echo "| $1 | $2 | $3 |"
}

if [[ -z "$SDK" ]]; then
    echo "| sdk_path | FAIL | xcrun 不可用 |"
    exit 1
fi

# 1. XPC peer code signing requirement 的 API_AVAILABLE（预期 12.0）
v="$(grep -A 2 'xpc_connection_set_peer_code_signing_requirement' "$SDK"/usr/include/xpc/connection.h 2>/dev/null | grep -o 'API_AVAILABLE(macos(10.[0-9]*))' | head -1)"
probe "xpc_set_peer_code_signing_requirement" "macos(12.0)" "${v:-未找到}"

# 2. lightweight requirement（预期 14.4）
v="$(grep -A 2 'xpc_connection_set_peer_lightweight_code_requirement' "$SDK"/usr/include/xpc/connection.h 2>/dev/null | grep -o 'API_AVAILABLE(macos(10.[0-9]*\|macos([0-9.]*))' | head -1)"
probe "xpc_set_peer_lightweight_requirement" "macos(14.4)" "${v:-未找到}"

# 3. set_peer_requirement / xpc_peer_requirement_t（26.0+ 待探针定稿）
v="$(grep -B 2 -A 2 'xpc_peer_requirement_t' "$SDK"/usr/include/xpc/connection.h 2>/dev/null | grep -o 'API_AVAILABLE([a-z]*([0-9.]*))' | head -1)"
probe "xpc_peer_requirement_t" "待探针定稿" "${v:-未导出/私有}"

# 4. xpc_connection_get_audit_token 声明位置（public vs private 头）
if grep -q 'xpc_connection_get_audit_token' "$SDK"/usr/include/xpc/connection.h 2>/dev/null; then
    probe "get_audit_token 声明位置" "public" "xpc/connection.h"
elif grep -rq 'xpc_connection_get_audit_token' "$SDK"/usr/include/xpc/ 2>/dev/null; then
    probe "get_audit_token 声明位置" "private/其他头" "xpc/ 下其他头"
else
    probe "get_audit_token 声明位置" "未找到" "SDK 头无声明"
fi

# 5. mach/error.h 的 MACH_SEND_Q_FULL / MACH_SEND_WOULD_BLOCK（问题 #13 定夺）
q=""
w=""
if grep -q 'MACH_SEND_Q_FULL' "$SDK"/usr/include/mach/error.h 2>/dev/null; then
    q="已定义"
else
    q="未定义"
fi
if grep -q 'MACH_SEND_WOULD_BLOCK' "$SDK"/usr/include/mach/error.h 2>/dev/null; then
    w="已定义"
else
    w="未定义"
fi
probe "MACH_SEND_Q_FULL / WOULD_BLOCK" "问题#13定夺" "Q_FULL=$q WOULD_BLOCK=$w"

# 6. 负向：mqueue.h 不存在；LOCAL_PEERCRED/PEEREID
if [[ -f "$SDK"/usr/include/mqueue.h ]]; then
    probe "mqueue.h" "应不存在" "意外存在"
else
    probe "mqueue.h" "不存在 ✓" "macOS 无 POSIX 消息队列（问题#1）"
fi
if grep -q 'LOCAL_PEERCRED' "$SDK"/usr/include/sys/socket.h 2>/dev/null; then
    probe "LOCAL_PEERCRED" "存在 ✓" "sys/socket.h"
else
    probe "LOCAL_PEERCRED" "缺失" "sys/socket.h"
fi
if grep -q 'LOCAL_PEEREID' "$SDK"/usr/include/sys/socket.h 2>/dev/null; then
    probe "LOCAL_PEEREID" "存在" "sys/socket.h"
else
    probe "LOCAL_PEEREID" "不存在 ✓" "FreeBSD 专属（问题#2，CI 实证）"
fi

# 7. S2 M16：bootstrap_register 声明与运行时行为（预期 deprecated 且拒绝普通任务）
BH="$SDK"/usr/include/servers/bootstrap.h
if [[ -f "$BH" ]] && grep -q 'bootstrap_register' "$BH" 2>/dev/null; then
    DEP="$(grep -B 1 'bootstrap_register' "$BH" | grep -o 'deprecated.*' | head -1)"
    probe "bootstrap_register 声明" "存在(deprecated)" "${DEP:-servers/bootstrap.h}"
else
    probe "bootstrap_register 声明" "未找到" "servers/bootstrap.h"
fi

TMPD="$(mktemp -d)"
if clang -x c -o "$TMPD/br_probe" - 2>"$TMPD/br_err.txt" <<'EOF'
#include <mach/mach.h>
#include <servers/bootstrap.h>
#include <stdio.h>
/* 口径与 test_mach_port_cross 一致：注册 task 的 send right
 * （现代 macOS 预期 kr=112=BOOTSTRAP_NOT_PRIVILEGED） */
int main(void) {
    mach_port_t bp = MACH_PORT_NULL;
    mach_port_t sp = MACH_PORT_NULL;
    kern_return_t kr;
    (void)task_get_bootstrap_port(mach_task_self(), &bp);
    (void)mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &sp);
    (void)mach_port_insert_right(mach_task_self(), sp, sp, MACH_MSG_TYPE_MAKE_SEND);
    kr = bootstrap_register(bp, "IPCLab.probe.bootstrap_register", sp);
    printf("kr=0x%x\n", (unsigned)kr);
    return 0;
}
EOF
then
    OUT="$("$TMPD/br_probe" 2>&1 | tail -1)"
    probe "bootstrap_register 行为" "记录（信息性，预期 kr=112）" "${OUT:-无输出}"
else
    probe "bootstrap_register 行为" "编译失败" "$(tail -1 "$TMPD/br_err.txt" 2>/dev/null)"
fi
rm -rf "$TMPD"

# 8. S2 M12：fileport SPI 头（fd↔port 显式转换）
if [[ -f "$SDK"/usr/include/sys/fileport.h ]]; then
    probe "sys/fileport.h" "存在 ✓" "fileport_makeport/makefd（M12 实证）"
else
    probe "sys/fileport.h" "缺失" "M12 走 ENOSYS 存根"
fi

echo ""
echo "探针完成。"
exit $STATUS

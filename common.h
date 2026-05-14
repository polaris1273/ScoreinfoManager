#ifndef COMMON_H
#define COMMON_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <mysql/mysql.h>

/* ============================================================
 * 数据库连接参数
 * ============================================================ */
#define DB_HOST       "127.0.0.1"
#define DB_PORT       3306
#define DB_USER       "root"
#define DB_PASS       "123456"
#define CLIENT_DB     "ClientDB"
#define SERVER_DB     "ServerDB"

/* ============================================================
 * 网络参数
 * ============================================================ */
#define SERVER_PORT   8899

/* ============================================================
 * 状态码 — 成绩业务流程状态机
 *
 *   正常路径:  1(提交) → 2(检查通过) → 3(确定) → 4(归档)
 *   异常路径:  1/2/3/4 → 0(异常) → 1(重新提交)
 *   回退路径:  2 → 1, 4 → 1
 *
 *   合法转换表:
 *     当前状态  →  允许的目标状态
 *     ─────────────────────────
 *       0       →  1
 *       1       →  2, 0
 *       2       →  3, 1, 0
 *       3       →  4, 0
 *       4       →  0, 1
 * ============================================================ */
#define STATE_EXCEPTION  0   /* 异常（修正节点） */
#define STATE_SUBMITTED  1   /* 成绩提交 */
#define STATE_CHECKED    2   /* 学院成绩检查通过 */
#define STATE_CONFIRMED  3   /* 学院成绩确定 */
#define STATE_ARCHIVED   4   /* 对象成绩结束（归档） */

static inline int state_transition_allowed(uint8_t cur, uint8_t tgt) {
    if (cur == tgt)           return 1;
    if (tgt == STATE_EXCEPTION) return 1;
    if (cur == STATE_EXCEPTION) return tgt == STATE_SUBMITTED;
    switch (cur) {
    case STATE_SUBMITTED:  return tgt == STATE_CHECKED;
    case STATE_CHECKED:    return tgt == STATE_CONFIRMED || tgt == STATE_SUBMITTED;
    case STATE_CONFIRMED:  return tgt == STATE_ARCHIVED;
    case STATE_ARCHIVED:   return tgt == STATE_SUBMITTED;
    default:               return 0;
    }
}

static inline int state_can_modify_score(uint8_t state) {
    return state == STATE_SUBMITTED
        || state == STATE_CHECKED
        || state == STATE_EXCEPTION;
}

/* 综合校验状态变更：返回修正后的 state */
static inline uint8_t state_validate_change(uint8_t old_state, uint8_t old_score,
                                             uint8_t new_state, uint8_t new_score,
                                             int record_exists) {
    if (record_exists) {
        if (!state_transition_allowed(old_state, new_state)) return STATE_EXCEPTION;
        if (!state_can_modify_score(old_state) && old_score != new_score) return STATE_EXCEPTION;
        return new_state;
    }
    return (new_state == STATE_SUBMITTED) ? new_state : STATE_EXCEPTION;
}

/* ============================================================
 * 网络传输结构体（packed 防止对齐填充）
 * ============================================================ */

/* 数据记录体 — 57 字节 */
typedef struct __attribute__((packed)) {
    uint32_t  scoreId;          /* 网络字节序 */
    uint32_t  sid;              /* 网络字节序 */
    char      courseNumber[21]; /* 含 '\0' */
    uint32_t  tid;              /* 网络字节序 */
    uint8_t   semester;         /* 1=上半年, 2=下半年 */
    uint8_t   scoreType;        /* 1=百分制, 2=五级制, 3=二级制 */
    uint8_t   score;            /* 分值（百分制0-100, 五级/二级制1-5） */
    uint8_t   state;
    char      updateTime[20];   /* 含 '\0' */
} ScoreRecord;

/* ============================================================
 * 编译期结构体大小验证
 * ============================================================ */
_Static_assert(sizeof(ScoreRecord) == 57, "ScoreRecord size must be 57");

/* ============================================================
 * 字节序转换（内联函数）
 * ============================================================ */

static inline void score_record_hton(ScoreRecord *r) {
    r->scoreId = htonl(r->scoreId);
    r->sid     = htonl(r->sid);
    r->tid     = htonl(r->tid);
}

static inline void score_record_ntoh(ScoreRecord *r) {
    r->scoreId = ntohl(r->scoreId);
    r->sid     = ntohl(r->sid);
    r->tid     = ntohl(r->tid);
}

/* ============================================================
 * MySQL 连接 / 断开（两端共用）
 * ============================================================ */
static inline MYSQL *db_connect(const char *dbName) {
    MYSQL *conn = mysql_init(NULL);
    if (!conn) return NULL;

    if (!mysql_real_connect(conn, DB_HOST, DB_USER, DB_PASS,
                            dbName, DB_PORT, NULL, 0)) {
        mysql_close(conn);
        return NULL;
    }

    mysql_set_character_set(conn, "utf8mb4");
    return conn;
}

static inline void db_disconnect(MYSQL *conn) {
    if (conn) {
        mysql_close(conn);
    }
}

#endif /* COMMON_H */

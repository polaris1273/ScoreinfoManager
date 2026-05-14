#include "common.h"

/* ============================================================
 * 发送单条记录
 * ============================================================ */
static int send_record(int fd, const struct sockaddr_in *addr,
                       const ScoreRecord *record) {
    ScoreRecord netRec = *record;
    score_record_hton(&netRec);

    ssize_t sent = sendto(fd, &netRec, sizeof(ScoreRecord), 0,
                          (const struct sockaddr *)addr, sizeof(*addr));
    return (sent == sizeof(ScoreRecord)) ? 0 : -1;
}

/* ============================================================
 * 安全复制字符串（处理 NULL 字段）
 * ============================================================ */
static void safe_strcpy(char *dst, size_t dstSize, const char *src) {
    if (src) {
        strncpy(dst, src, dstSize - 1);
        dst[dstSize - 1] = '\0';
    } else {
        dst[0] = '\0';
    }
}

/* ============================================================
 * 创建 UDP 套接字并绑定，填充服务端地址
 * ============================================================ */
static int setup_udp(struct sockaddr_in *srvAddr) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_in local;
    memset(&local, 0, sizeof(local));
    local.sin_family      = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port        = 0;

    if (bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
        close(fd);
        return -1;
    }

    memset(srvAddr, 0, sizeof(*srvAddr));
    srvAddr->sin_family = AF_INET;
    srvAddr->sin_port   = htons(SERVER_PORT);
    if (inet_pton(AF_INET, "127.0.0.1", &srvAddr->sin_addr) <= 0) {
        close(fd);
        return -1;
    }

    return fd;
}

/* ============================================================
 * 交互式输入一条成绩记录
 * 返回: 1=成功, 0=EOF, -1=格式错误
 * ============================================================ */
static int input_record(ScoreRecord *rec) {
    char line[256];

    printf("输入 (学号 课程号 教师 学期 类型 分值 状态): ");
    fflush(stdout);

    if (!fgets(line, sizeof(line), stdin)) return 0;

    int tmpSid, tmpTid, tmpSem, tmpType, tmpScore, tmpState;
    char tmpCourse[64];

    if (sscanf(line, "%d %s %d %d %d %d %d",
               &tmpSid, tmpCourse, &tmpTid, &tmpSem,
               &tmpType, &tmpScore, &tmpState) != 7) {
        printf("格式错误\n");
        return -1;
    }

    memset(rec, 0, sizeof(*rec));
    rec->sid        = (uint32_t)tmpSid;
    safe_strcpy(rec->courseNumber, sizeof(rec->courseNumber), tmpCourse);
    rec->tid        = (uint32_t)tmpTid;
    rec->semester   = (uint8_t)tmpSem;
    rec->scoreType  = (uint8_t)tmpType;
    rec->score      = (uint8_t)tmpScore;
    rec->state      = (uint8_t)tmpState;
    return 1;
}

/* ============================================================
 * 客户端入库: 查旧记录 → 状态校验 → UPSERT
 * 入库后将 scoreId / updateTime / 修正后的 state 回填到 rec
 * ============================================================ */
static int db_upsert_record(MYSQL *conn, ScoreRecord *rec) {
    char sql[512];

    snprintf(sql, sizeof(sql),
        "SELECT scoreId, state, score FROM Score "
        "WHERE sid = %u AND courseNumber = '%s' AND semester = %u",
        rec->sid, rec->courseNumber, rec->semester);

    if (mysql_query(conn, sql)) return -1;

    MYSQL_RES *result = mysql_store_result(conn);
    MYSQL_ROW row;
    int exists = 0;
    uint8_t oldState = STATE_SUBMITTED;
    uint8_t oldScore = 0;

    if (result && (row = mysql_fetch_row(result)) != NULL) {
        exists = 1;
        oldState = (uint8_t)(row[1] ? atoi(row[1]) : 0);
        oldScore = (uint8_t)(row[2] ? atoi(row[2]) : 0);
    }
    if (result) mysql_free_result(result);

    uint8_t valid = state_validate_change(oldState, oldScore,
                                          rec->state, rec->score, exists);
    if (valid != rec->state) {
        printf("状态变更被拒绝 (old=%u new=%u)，已标记为异常\n", oldState, rec->state);
        rec->state = valid;
    }

    if (exists) {
        snprintf(sql, sizeof(sql),
            "UPDATE Score SET tid=%u, scoreType=%u, score=%u, state=%u, updateTime=NOW() "
            "WHERE sid=%u AND courseNumber='%s' AND semester=%u",
            rec->tid, rec->scoreType, rec->score, rec->state,
            rec->sid, rec->courseNumber, rec->semester);
    } else {
        snprintf(sql, sizeof(sql),
            "INSERT INTO Score (sid, courseNumber, tid, semester, scoreType, score, state) "
            "VALUES (%u, '%s', %u, %u, %u, %u, %u)",
            rec->sid, rec->courseNumber, rec->tid, rec->semester,
            rec->scoreType, rec->score, rec->state);
    }

    if (mysql_query(conn, sql)) return -1;

    /* 入库后回读：获取实际的 scoreId 和 updateTime */
    snprintf(sql, sizeof(sql),
        "SELECT scoreId, state, updateTime FROM Score "
        "WHERE sid = %u AND courseNumber = '%s' AND semester = %u",
        rec->sid, rec->courseNumber, rec->semester);

    if (mysql_query(conn, sql)) return -1;
    result = mysql_store_result(conn);
    if (!result) return -1;
    row = mysql_fetch_row(result);
    if (row) {
        rec->scoreId = (uint32_t)(row[0] ? atoi(row[0]) : 0);
        rec->state   = (uint8_t)(row[1] ? atoi(row[1]) : 0);
        safe_strcpy(rec->updateTime, sizeof(rec->updateTime), row[2]);
    }
    mysql_free_result(result);
    return 0;
}

/* ============================================================
 * 主函数
 * ============================================================ */
int main(void) {
    struct sockaddr_in srvAddr;
    int fd = setup_udp(&srvAddr);
    if (fd < 0) return EXIT_FAILURE;

    MYSQL *conn = db_connect(CLIENT_DB);
    if (!conn) { close(fd); return EXIT_FAILURE; }

    ScoreRecord rec;
    int rc = input_record(&rec);
    if (rc == 0)   { db_disconnect(conn); close(fd); return EXIT_SUCCESS; }
    if (rc < 0)    { db_disconnect(conn); close(fd); return EXIT_FAILURE; }

    if (db_upsert_record(conn, &rec) != 0) {
        db_disconnect(conn); close(fd);
        return EXIT_FAILURE;
    }

    if (send_record(fd, &srvAddr, &rec) != 0) {
        db_disconnect(conn); close(fd);
        return EXIT_FAILURE;
    }

    printf("增量同步完成: scoreId=%u sid=%u course=%s state=%u\n",
           rec.scoreId, rec.sid, rec.courseNumber, rec.state);

    db_disconnect(conn);
    close(fd);
    return EXIT_SUCCESS;
}

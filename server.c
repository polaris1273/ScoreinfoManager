#include "common.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>

#define PID_FILE   "/tmp/score_server.pid"
#define BUF_SIZE   1024

/* ============================================================
 * PID 文件锁（单实例保证）
 * ============================================================ */
static int acquire_pid_lock(void) {
    int fd = open(PID_FILE, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        fprintf(stderr, "无法打开 PID 文件 %s: %s\n", PID_FILE, strerror(errno));
        return -1;
    }

    if (flock(fd, LOCK_EX | LOCK_NB) == -1) {
        if (errno == EWOULDBLOCK) {
            fprintf(stderr, "另一个实例已在运行，退出。\n");
        } else {
            fprintf(stderr, "flock 失败: %s\n", strerror(errno));
        }
        close(fd);
        return -1;
    }

    if (ftruncate(fd, 0) < 0) {
        /* 非致命错误，继续运行 */
    }
    char pidStr[16];
    int len = snprintf(pidStr, sizeof(pidStr), "%d\n", getpid());
    if (write(fd, pidStr, (size_t)len) != len) {
        /* 写入失败但不影响运行 */
    }

    return fd;
}

/* ============================================================
 * MySQL 重连
 * ============================================================ */
static MYSQL *db_reconnect(MYSQL *oldConn, const char *dbName) {
    if (oldConn) {
        mysql_close(oldConn);
    }
    return db_connect(dbName);
}

/* ============================================================
 * 查询旧记录状态（供状态机校验用）
 * 返回: 1=找到, 0=未找到, -1=查询失败
 * ============================================================ */
static int db_get_old(MYSQL *conn, uint32_t scoreId, uint8_t *state, uint8_t *score) {
    char sql[256];
    snprintf(sql, sizeof(sql), "SELECT state, score FROM Score WHERE scoreId = %u", scoreId);
    if (mysql_query(conn, sql)) return -1;
    MYSQL_RES *res = mysql_store_result(conn);
    if (!res) return -1;
    MYSQL_ROW row = mysql_fetch_row(res);
    if (!row) { mysql_free_result(res); return 0; }
    if (state) *state = (uint8_t)(row[0] ? atoi(row[0]) : 0);
    if (score) *score = (uint8_t)(row[1] ? atoi(row[1]) : 0);
    mysql_free_result(res);
    return 1;
}

/* ============================================================
 * 处理单条记录（UPSERT）
 * ============================================================ */
static void process_record(MYSQL **connPtr, const char *buffer, ssize_t n) {
    if (n < (ssize_t)sizeof(ScoreRecord)) return;

    ScoreRecord rec;
    memcpy(&rec, buffer, sizeof(ScoreRecord));
    score_record_ntoh(&rec);

    uint8_t oldState = STATE_SUBMITTED;
    uint8_t oldScore = 0;
    int found = db_get_old(*connPtr, rec.scoreId, &oldState, &oldScore);

    rec.state = state_validate_change(oldState, oldScore,
                                      rec.state, rec.score, found == 1);

    char sql[1024];
    snprintf(sql, sizeof(sql),
        "INSERT INTO Score "
        "(scoreId, sid, courseNumber, tid, semester, scoreType, score, state, updateTime) "
        "VALUES (%u, %u, '%s', %u, %u, %u, %u, %u, '%s') "
        "ON DUPLICATE KEY UPDATE "
        "sid=VALUES(sid), courseNumber=VALUES(courseNumber), "
        "tid=VALUES(tid), semester=VALUES(semester), scoreType=VALUES(scoreType), "
        "score=VALUES(score), state=VALUES(state), "
        "updateTime=VALUES(updateTime)",
        rec.scoreId, rec.sid, rec.courseNumber, rec.tid,
        rec.semester, rec.scoreType, rec.score,
        rec.state, rec.updateTime);

    if (mysql_query(*connPtr, sql)) {
        unsigned int err = mysql_errno(*connPtr);
        if (err == CR_SERVER_GONE_ERROR || err == CR_SERVER_LOST) {
            *connPtr = db_reconnect(*connPtr, SERVER_DB);
            if (*connPtr) mysql_query(*connPtr, sql);
        }
    }
}

/* ============================================================
 * 初始化服务端: daemon + pid锁 + DB连接 + UDP绑定
 * 成功则返回 socket fd 并设置 *connOut；失败直接 exit
 * ============================================================ */
static int server_init(int foreground, MYSQL **connOut) {
    int pidFd = acquire_pid_lock();
    if (pidFd < 0) {
        fprintf(stderr, "无法获取 PID 文件锁，退出。\n");
        exit(EXIT_FAILURE);
    }

    if (!foreground) {
        if (daemon(0, 0) != 0) {
            fprintf(stderr, "daemon 失败\n");
            close(pidFd);
            exit(EXIT_FAILURE);
        }
    }

    MYSQL *conn = db_connect(SERVER_DB);
    if (!conn) {
        close(pidFd);
        exit(EXIT_FAILURE);
    }

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        db_disconnect(conn);
        close(pidFd);
        exit(EXIT_FAILURE);
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(SERVER_PORT);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        db_disconnect(conn);
        close(pidFd);
        exit(EXIT_FAILURE);
    }

    *connOut = conn;
    return fd;
}

/* ============================================================
 * 服务端主循环: 收包 → 处理 → 入库
 * ============================================================ */
static void server_run(MYSQL *conn, int fd) {
    for (;;) {
        char buffer[BUF_SIZE];
        ssize_t n = recvfrom(fd, buffer, sizeof(buffer), 0, NULL, NULL);
        process_record(&conn, buffer, n);
    }
}

/* ============================================================
 * 主函数
 * ============================================================ */
int main(int argc, char *argv[]) {
    int foreground = (argc > 1 && strcmp(argv[1], "--foreground") == 0);
    MYSQL *conn = NULL;
    int fd = server_init(foreground, &conn);
    server_run(conn, fd);
}

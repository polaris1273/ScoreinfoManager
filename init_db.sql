-- ============================================================
-- UDP 教学数据同步系统 — 数据库初始化脚本（单表版）
-- ============================================================

DROP DATABASE IF EXISTS ClientDB;
DROP DATABASE IF EXISTS ServerDB;

CREATE DATABASE ClientDB DEFAULT CHARSET utf8mb4;
CREATE DATABASE ServerDB DEFAULT CHARSET utf8mb4;

-- ============================================================
-- ClientDB 建表 + 测试数据
-- ============================================================

USE ClientDB;

CREATE TABLE Score (
    scoreId      INT          PRIMARY KEY AUTO_INCREMENT,
    sid          INT          NOT NULL,
    courseNumber CHAR(20)     NOT NULL,
    tid          INT          NOT NULL,
    semester     TINYINT      NOT NULL CHECK (semester IN (1, 2)),
    scoreType    TINYINT      NOT NULL CHECK (scoreType IN (1, 2, 3)),
    score        TINYINT      NOT NULL,
    state        TINYINT      NOT NULL DEFAULT 1 CHECK (state IN (0, 1, 2, 3, 4)),
    updateTime   DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uk_sid_course_sem (sid, courseNumber, semester)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

-- score 含义由 scoreType 决定:
--   scoreType=1（百分制）: score 范围 0-100
--   scoreType=2（五级制）: score 范围 1-5
--   scoreType=3（二级制）: score 范围 1-5

-- semester: 1=上半年, 2=下半年

INSERT INTO Score (scoreId, sid, courseNumber, tid, semester, scoreType, score, state) VALUES
(1,  10001, 'CS101', 2001, 1, 1, 85, 1),
(2,  10001, 'CS102', 2001, 1, 2, 4,  1),
(3,  10002, 'CS101', 2001, 1, 1, 92, 1),
(4,  10002, 'CS103', 2002, 2, 3, 2,  1),
(5,  10003, 'CS102', 2001, 1, 1, 78, 1),
(6,  10003, 'CS104', 2003, 2, 2, 3,  1),
(7,  10004, 'CS103', 2002, 2, 3, 1,  1),
(8,  10004, 'CS105', 2002, 1, 1, 88, 1),
(9,  10005, 'CS104', 2003, 2, 2, 5,  1),
(10, 10005, 'CS105', 2002, 1, 3, 1,  1);

-- ============================================================
-- ServerDB 建表（结构相同，初始无数据）
-- ============================================================

USE ServerDB;

CREATE TABLE Score (
    scoreId      INT          PRIMARY KEY AUTO_INCREMENT,
    sid          INT          NOT NULL,
    courseNumber CHAR(20)     NOT NULL,
    tid          INT          NOT NULL,
    semester     TINYINT      NOT NULL CHECK (semester IN (1, 2)),
    scoreType    TINYINT      NOT NULL CHECK (scoreType IN (1, 2, 3)),
    score        TINYINT      NOT NULL,
    state        TINYINT      NOT NULL DEFAULT 1 CHECK (state IN (0, 1, 2, 3, 4)),
    updateTime   DATETIME     NOT NULL DEFAULT CURRENT_TIMESTAMP,
    UNIQUE KEY uk_sid_course_sem (sid, courseNumber, semester)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

INSERT INTO Score (scoreId, sid, courseNumber, tid, semester, scoreType, score, state) VALUES
(1,  10001, 'CS101', 2001, 1, 1, 85, 1),
(2,  10001, 'CS102', 2001, 1, 2, 4,  1),
(3,  10002, 'CS101', 2001, 1, 1, 92, 1),
(4,  10002, 'CS103', 2002, 2, 3, 2,  1),
(5,  10003, 'CS102', 2001, 1, 1, 78, 1),
(6,  10003, 'CS104', 2003, 2, 2, 3,  1),
(7,  10004, 'CS103', 2002, 2, 3, 1,  1),
(8,  10004, 'CS105', 2002, 1, 1, 88, 1),
(9,  10005, 'CS104', 2003, 2, 2, 5,  1),
(10, 10005, 'CS105', 2002, 1, 3, 1,  1);

CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -g
LDFLAGS = -lmysqlclient
COMMON_H = common.h

DB_USER = root
DB_PASS = 123456

.PHONY: all clean db-init check

all: client server

client: client.c $(COMMON_H)
	$(CC) $(CFLAGS) -o client client.c $(LDFLAGS)

server: server.c $(COMMON_H)
	$(CC) $(CFLAGS) -o server server.c $(LDFLAGS)

clean:
	rm -f client server *.o

db-init:
	mysql -u$(DB_USER) -p$(DB_PASS) < init_db.sql

check:
	@echo "=== ClientDB Score ==="
	@mysql -u$(DB_USER) -p$(DB_PASS) ClientDB -e \
		"SELECT COUNT(*) AS total FROM Score; SELECT state, COUNT(*) AS cnt FROM Score GROUP BY state;"
	@echo ""
	@echo "=== ServerDB Score ==="
	@mysql -u$(DB_USER) -p$(DB_PASS) ServerDB -e \
		"SELECT COUNT(*) AS total FROM Score; SELECT state, COUNT(*) AS cnt FROM Score GROUP BY state;"
	@echo ""
	@echo "=== 两端数据一致性检查（state 不一致的记录）==="
	@mysql -u$(DB_USER) -p$(DB_PASS) -e \
		"SELECT c.scoreId, c.sid, c.courseNumber, c.semester, c.state AS client_state, s.state AS server_state FROM ClientDB.Score c JOIN ServerDB.Score s USING (scoreId) WHERE c.state != s.state;"

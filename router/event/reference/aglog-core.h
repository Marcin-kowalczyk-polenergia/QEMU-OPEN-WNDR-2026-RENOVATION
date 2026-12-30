#ifndef REHOST_AGLOG_CORE_H
#define REHOST_AGLOG_CORE_H
#define AGLOG_DEVICE "/dev/aglog"
#ifndef AGLOG_STORE
#define AGLOG_STORE "/tmp/config/rehost-aglog-v10"
#endif
#define AGLOG_COUNT 256u
#define AGLOG_RECORD_BYTES 152u
#define AGLOG_TEXT_MAX 95u
#define AGLOG_CLEAR 0x80047b04UL
#define AGLOG_FILTER 0x80047b0cUL
struct ag_record { unsigned timestamp; unsigned reserved; char text[128]; unsigned char tail[16]; };
int ag_open(void);
long ag_snapshot(int fd, void *buf, unsigned long bytes);
int ag_clear(int fd);
int ag_filter(int fd,unsigned mask);
int ag_append(const char *text, unsigned len);
int ag_real_open(const char *path,int flags,unsigned mode);
long ag_real_read(int fd,void *buf,unsigned long bytes);
int ag_real_close(int fd);
#endif

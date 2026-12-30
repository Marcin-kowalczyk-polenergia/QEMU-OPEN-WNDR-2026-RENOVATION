/* SPDX-License-Identifier: MIT
 * Five E1000 devices. Apply the level setting before enabling NICs.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

/* Linux on MIPS defines this flag after the guest uClibc headers were released. */
#if defined(__mips__) && !defined(O_CLOEXEC)
#define O_CLOEXEC 02000000
#endif

#if defined(IRQ_FIXTURE) && defined(__mips__)
#error File fixtures are for host tests only
#endif
#if defined(IRQ_FIXTURE)
#define ROOT "."
#elif defined(__mips__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define ROOT ""
#endif

#ifndef ROOT
/* Host builds used for archive tests cannot do I/O. */
int main(void) { return 1; }
#else

enum { ELCR_LOW = 0x4d0, ELCR_HIGH = 0x4d1 };

/* The two 8259 ELCRs have writable masks 0xf8 and 0xde. Keep the
 * Malta serial console and both IDE channels in their original modes. */
enum { LEVEL_CAPABLE = 0xdef8, CONSOLE_AND_IDE = (1u<<4)|(1u<<14)|(1u<<15) };

static int refuse(const char *reason) {
    printf("E1000 board setup failed at %s\n",reason);
    return 1;
}

static int read_attribute(const char *path,char value[128]) {
    FILE *f=fopen(path,"r");
    if (!f) return 0;
    size_t n=fread(value,1,128,f);
    int ok=n>0 && n<128 && !ferror(f);
    fclose(f);
    if (!ok) return 0;
    if (value[n-1]=='\n') --n;
    value[n]='\0';
    return n>0 && strlen(value)==n;
}

static int matches(const char *path,const char *want) {
    char value[128];
    return read_attribute(path,value) && !strcmp(value,want);
}

static int malta(void) {
    char line[512];
    FILE *f=fopen(ROOT "/proc/cpuinfo","r");
    if (!f) return 0;
    int found=0;
    while (fgets(line,sizeof line,f))
        if (strstr(line,"Malta")) found=1;
    fclose(f);
    return found;
}

static unsigned int adapter_irqs(void) {
    unsigned int mask=0;
    char path[128],value[128],mac[32];
    for (int i=0;i<5;i++) {
        /* Follow each interface to its own PCI device. Slots and sharing
         * are properties of the virtual board, not the router port roles. */
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/vendor",i);
        if (!matches(path,"0x8086")) return 0;
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/device",i);
        if (!matches(path,"0x100e")) return 0;
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/address",i);
        snprintf(mac,sizeof mac,"52:54:00:12:34:%02x",0x56u+i);
        if (!matches(path,mac)) return 0;

        /* Never reconfigure an interface after it has come up. */
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/flags",i);
        if (!read_attribute(path,value)) return 0;
        char *end;
        unsigned long flags=strtoul(value,&end,16);
        if (*end || (flags & 1u)) return 0;

        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/irq",i);
        if (!read_attribute(path,value) || value[0]<'1' || value[0]>'9') return 0;
        unsigned long irq=strtoul(value,&end,10);
        if (*end || irq>15) return 0;
        mask |= 1u << irq;
    }
    if (mask & (~(unsigned)LEVEL_CAPABLE | CONSOLE_AND_IDE)) return 0;
    return mask;
}

static int get_byte(int fd,int port,unsigned char *out) {
    return lseek(fd,port,SEEK_SET)==port && read(fd,out,1)==1 && *out!=0xff;
}

int main(void) {
#ifndef IRQ_FIXTURE
    if (getppid()!=1 || geteuid()!=0) return refuse("init");
#endif
    if (!malta()) return refuse("board");
    unsigned int mask=adapter_irqs();
    if (!mask) return refuse("adapters");
    int fd=open(ROOT "/dev/port",O_RDWR|O_CLOEXEC|O_NOFOLLOW);
    if (fd<0) return refuse("open");
    struct stat s;
    if (fstat(fd,&s)) return refuse("stat");
#ifdef IRQ_FIXTURE
    if (!S_ISREG(s.st_mode) || s.st_size!=ELCR_HIGH+1) return refuse("fixture");
#else
    if (!S_ISCHR(s.st_mode) || major(s.st_rdev)!=1 || minor(s.st_rdev)!=4)
        return refuse("device");
#endif
    unsigned char before[2],bits[2]={(unsigned char)mask,(unsigned char)(mask>>8)};
    /* Validate every required register before the first write. */
    for (int i=0;i<2;i++)
        if (bits[i] && !get_byte(fd,ELCR_LOW+i,&before[i])) return refuse("read");

    for (int i=0;i<2;i++) {
        if (!bits[i]) continue;
        int port=ELCR_LOW+i;
        unsigned char expected=before[i]|bits[i],after;
        if (before[i]!=expected &&
            (lseek(fd,port,SEEK_SET)!=port || write(fd,&expected,1)!=1))
            return refuse("write");
        if (!get_byte(fd,port,&after) || after!=expected) return refuse("readback");
    }
    close(fd);
    return 0;
}
#endif

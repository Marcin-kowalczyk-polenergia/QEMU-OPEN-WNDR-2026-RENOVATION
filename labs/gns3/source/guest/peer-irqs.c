/* SPDX-License-Identifier: MIT
 * Derived from router/malta/pci-irqs.c in Open WNDR v1.0.0.
 * For the separate Open WNDR lab guest images only. Check the Ethernet
 * adapters and the interrupt lines assigned by the Malta PCI bridge.
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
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
#elif defined(__mips__) && (defined(__MIPSEL__) || defined(__MIPSEL))
#define ROOT ""
#else
#error The guest interrupt helper requires a little-endian MIPS target
#endif

enum { ELCR_HIGH = 0x4d1 };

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
    char path[128],value[128],mac[128];
    for (int i=0;i<4;i++) {
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d",i);
        if (access(path,F_OK)) {
            /* A peer has one, two or four Ethernet ports. */
            if (i==0 || i==3) return 0;
            break;
        }
        /* Follow each interface to its own PCI device. Slots and sharing
         * are properties of the virtual board, not the router port roles. */
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/vendor",i);
        if (!matches(path,"0x8086")) return 0;
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/device",i);
        if (!matches(path,"0x100e")) return 0;
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/address",i);
        if (!read_attribute(path,mac)) return 0;
        if (strlen(mac)!=17 ||
            (strncmp(mac,"02:46:07:14:",12) && strncmp(mac,"02:46:07:04:",12)) ||
            mac[14]!=':' || mac[15]!='0' || mac[16]!='0'+i) return 0;

        /* Never reconfigure an interface after it has come up. */
        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/flags",i);
        if (!read_attribute(path,value)) return 0;
        char *end;
        unsigned long flags=strtoul(value,&end,16);
        if (*end || (flags & 1u)) return 0;

        snprintf(path,sizeof path,ROOT "/sys/class/net/eth%d/device/irq",i);
        if (!read_attribute(path,value) || value[0]<'1' || value[0]>'9') return 0;
        unsigned long irq=strtoul(value,&end,10);
        if (*end || (irq!=10 && irq!=11)) return 0;
        mask |= 1u << (irq - 8);
    }
    if (access(ROOT "/sys/class/net/eth4", F_OK) == 0) return 0;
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
    /* Adjust only the bits for the PCI lines in use on this board. */
    unsigned char before, after;
    if (!get_byte(fd, ELCR_HIGH, &before)) return refuse("read");
    unsigned char expected = before | mask;
    if (before != expected &&
        (lseek(fd, ELCR_HIGH, SEEK_SET) != ELCR_HIGH ||
         write(fd, &expected, 1) != 1))
        return refuse("write");
    if (!get_byte(fd, ELCR_HIGH, &after) || after != expected)
        return refuse("readback");
    close(fd);
    printf("Lab PCI    mask 0x%02x   ELCR high before 0x%02x   "
           "after 0x%02x   level verified\n", mask, before, after);
    return 0;
}

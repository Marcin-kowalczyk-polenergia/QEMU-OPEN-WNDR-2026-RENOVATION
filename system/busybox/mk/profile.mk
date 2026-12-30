# SPDX-License-Identifier: MIT
# The order is the March 2014 link order. Empty groups still get an archive.
GROUPS := archival archival/libunarchive console-tools coreutils \
    coreutils/libcoreutils debianutils e2fsprogs editors findutils init ipsvd libbb \
    libpwdgrp loginutils miscutils modutils networking networking/libiproute \
    networking/udhcp procps runit selinux shell sysklogd util-linux

archival_members := bbunzip.o gzip.o
archival/libunarchive_members := archive_xread_all_eof.o check_header_gzip.o \
    data_align.o data_extract_all.o data_extract_to_buffer.o data_extract_to_stdout.o \
    data_skip.o decompress_bunzip2.o decompress_uncompress.o decompress_unzip.o \
    filter_accept_all.o filter_accept_list.o filter_accept_reject_list.o \
    find_list_entry.o header_list.o header_skip.o header_verbose_list.o init_handle.o \
    seek_by_jump.o seek_by_read.o
coreutils_members := cat.o chmod.o cp.o date.o df.o echo.o ln.o ls.o mkdir.o mknod.o \
    nice.o pwd.o rm.o rmdir.o sleep.o tail.o test.o tr.o
coreutils/libcoreutils_members := cp_mv_stat.o getopt_mk_fifo_nod.o
editors_members := awk.o sed.o
findutils_members := find.o grep.o
init_members := halt.o
libbb_members := ask_confirmation.o bb_askpass.o bb_basename.o bb_do_delay.o bb_pwd.o \
    bb_strtonum.o change_identity.o chomp.o compare_string_array.o concat_path_file.o \
    concat_subpath_file.o copy_file.o copyfd.o correct_password.o crc32.o \
    create_icmp6_socket.o create_icmp_socket.o crypt_make_salt.o \
    default_error_retval.o device_open.o dump.o error_msg.o error_msg_and_die.o \
    execable.o fclose_nonstdin.o fflush_stdout_and_exit.o fgets_str.o \
    find_mount_point.o find_pid_by_name.o find_root_device.o full_write.o \
    get_console.o get_last_path_component.o get_line_from_file.o getopt32.o \
    herror_msg.o herror_msg_and_die.o human_readable.o inet_common.o info_msg.o \
    inode_hash.o isdirectory.o kernel_version.o last_char_is.o lineedit.o llist.o \
    login.o make_directory.o makedev.o match_fstype.o md5.o messages.o mode_string.o \
    mtab_file.o obscure.o parse_mode.o perror_msg.o perror_msg_and_die.o \
    perror_nomsg.o perror_nomsg_and_die.o pidfile.o process_escape_sequence.o procps.o \
    pw_encrypt.o read.o recursive_action.o remove_file.o restricted_shell.o \
    run_shell.o safe_strncpy.o safe_write.o setup_environment.o sha1.o simplify_path.o \
    skip_whitespace.o speed_table.o str_tolower.o time.o trim.o u_signal_names.o \
    udp_io.o update_passwd.o uuencode.o vdprintf.o verror_msg.o vfork_daemon_rexec.o \
    warn_ignoring_args.o wfopen.o wfopen_input.o xatonum.o xconnect.o xfuncs.o \
    xgetcwd.o xgethostbyname.o xreadlink.o xregcomp.o
libpwdgrp_members := uidgid_get.o
loginutils_members := addgroup.o adduser.o deluser.o passwd.o su.o
modutils_members := insmod.o lsmod.o rmmod.o
networking_members := arp.o hostname.o ifconfig.o interface.o ip.o netstat.o \
    nslookup.o ping.o route.o telnetd.o tftp.o wget.o
networking/libiproute_members := ip_parse_common_args.o ipaddress.o iplink.o iproute.o \
    iprule.o iptunnel.o libnetlink.o ll_addr.o ll_map.o ll_proto.o ll_types.o \
    rt_names.o rtm_map.o utils.o
procps_members := kill.o pidof.o ps.o sysctl.o top.o uptime.o
shell_members := ash.o
util-linux_members := mount.o umount.o

# Keep the original option order. The last -Os wins.
BBFLAGS := -std=gnu99 -Iinclude -Ilibbb -include include/autoconf.h -D_GNU_SOURCE \
    -DNDEBUG -D_LARGEFILE_SOURCE -D_LARGEFILE64_SOURCE -D_FILE_OFFSET_BITS=64 \
    '-DBB_VER=KBUILD_STR(1.7.2)' -DBB_BT=AUTOCONF_TIMESTAMP -D_FORTIFY_SOURCE=2 -Os \
    -O2 -DBCMWPA2 -DRESTART_ALL_PROCESSES -D__CONFIG_USBAP__ -DBCMQOS -DBCMWPS \
    -D__CONFIG_EMF__ -DPHYMON -DSUPPORT_REMOTE_HTTPS -DINCLUDE_5G_AUTO_CHANNEL \
    -DOPENDNS_PARENTAL_CONTROL -DINCLUDE_ACCESSCONTROL -DU12H189 -DWNDR4500REV \
    -DWNDR4500v2 -DMULTIPLE_SSID -DENABLE_ML -DBCM53125 -DCONFIG_RUSSIA_IPTV \
    -DINCLUDE_DETECT_AP_MODE -DINCLUDE_UCP -DHTTP_ACCESS_USB -DSAMBA_ENABLE \
    -DUSB_NEW_SPEC -DINCLUDE_WIFI_BUTTON -DINCLUDE_USB_LED -DINCLUDE_DUAL_BAND \
    -DSINGLE_FIRMWARE -DINCLUDE_GET_ST_CHKSUM -DUNIFIED_STR_TBL -DFIRST_MTD_ROTATION \
    -DWIFI_ON_OFF_SCHE -DAUTO_CONN_24HR -DIGMP_PROXY -DAP_MODE \
    -D__CONFIG_IGMP_SNOOPING__ -DLINUX26 -DINCLUDE_IPV6 -DPRESET_WL_SECURITY \
    -DNEW_BCM_WPS_IPC -DPLC -Wall -Wshadow -Wwrite-strings -Wundef -Wstrict-prototypes \
    -Wold-style-definition -Wmissing-prototypes -Wmissing-declarations -Os \
    -fno-builtin-strlen -finline-limit=0 -fomit-frame-pointer -ffunction-sections \
    -fdata-sections -fno-guess-branch-probability -funsigned-char -static-libgcc \
    -falign-functions=1 -falign-jumps=1 -falign-labels=1 -falign-loops=1 \
    -Wdeclaration-after-statement -Wno-pointer-sign '-DKBUILD_STR(s)=\#s'

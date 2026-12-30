# SPDX-License-Identifier: MIT
# Copyright (c) 2026 WNDR wired rehost contributors
# Link time only. Declare the MIPS O32 guest functions without implementations.
        .text
        .irp name,open,close,setsid,tcgetpgrp,strcmp,getppid,__uClibc_main,sync,signal,reboot,write,getpgrp,dup2,perror,execve,_start
        .globl \name
        .type \name,@function
\name:
        .endr
        .data
        .irp name,_fdata,_ftext,__bss_start,_edata,_end,_fbss
        .globl \name
\name:
        .endr
        .section .note.GNU-stack,"",@progbits

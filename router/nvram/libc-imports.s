# SPDX-License-Identifier: MIT
# Copyright (c) 2026 WNDR software rehost contributors
#
# Link input only. These labels describe the imports of the adapter and the command.
# No function bodies. Discard the temporary object after the two links.
# The guest loader resolves the imports against its actual libc.so.0.

        .text
        .macro function_name name
        .globl \name
        .type \name,@function
\name:
        .endm
        .irp name,open,close,flock,ftruncate,lseek,mmap,munmap,__errno_location,write,read,fsync,rename,unlink,getenv,memcpy
        function_name \name
        .endr

# These segment boundaries also appear in the reference library.
# Referencing them during the link retains the adapter's own boundary symbols.
        .data
        .irp name,_fdata,_ftext,__bss_start,_edata,_end,_fbss
        .globl \name
\name:
        .endr

# Additional symbols used by the command.
        .text
        .irp name,strlen,exit,strsep,strcmp,__uClibc_main,ferror,fprintf,fflush,puts,perror,execve,printf,strcpy
        function_name \name
        .endr
        .data
        .irp name,stderr,stdout
        .globl \name
        .type \name,@object
\name:
        .space 4
        .size \name,4
        .endr

# Keep the stream pointers after the function names in the command's
# dynamic string table. The O32 linker orders a GOT reference before a
# data-only reference here. Both relocations live only in this link input.
stdio_references:
        .word stdout
        .word 0
        .reloc stdio_references+4,R_MIPS_GOT16,stderr

        .section .note.GNU-stack,"",@progbits

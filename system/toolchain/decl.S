/* SPDX-License-Identifier: MIT */
/* Link-time sizes only. No implementation. Never install this object. */
.text
.globl __register_frame_info
.type __register_frame_info,@function
__register_frame_info:
.space 28
.size __register_frame_info,28
.globl __deregister_frame_info
.type __deregister_frame_info,@function
__deregister_frame_info:
.space 28
.size __deregister_frame_info,28

/* SPDX-License-Identifier: MIT */
#ifndef WNDR_DHCP_PATHS_H
#define WNDR_DHCP_PATHS_H
#if defined(WNDR_MANAGED) && defined(WNDR_SOURCE_DHCP)
#define DHCP_DIR "/router/dhcp/"
#else
#define DHCP_DIR "/usr/sbin/"
#endif
#endif

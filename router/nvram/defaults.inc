/* SPDX-License-Identifier: MIT
 * Wired WNDR4500v2 profile. Only implemented keys. Missing and empty
 * must remain distinct. The R20 boot environment supplies interface names
 * and runtime reset clears DHCP addresses. No vendor library input. */
static const struct factory {const char *key,*val; unsigned missing;} factory[]={
    {"usb_wan_http_enable","0",0},{"usb_wan_http_port","443",0},
    {"http_rmenable","0",0},{"http_rmport","8443",0},
    {"log_filter","65535",0},{"schedule_config","127:0:0:23:59",0},
    {"wan_proto","dhcp",0},{"lan_proto","dhcp",0},{"lan_lease","86400",0},
    {"lan_ipaddr","192.168.1.1",0},{"lan_netmask","255.255.255.0",0},
    {"dhcp_start","192.168.1.2",0},{"dhcp_end","192.168.1.254",0},
    {"wan_dns_sel","0",0},{"wan_hwaddr_sel","0",0},
    {"wan_dns1_pri","",1},{"wan_dns1_sec","",1},{"dhcp_dns","",1},
    {"wan_dns","",0},{"wan_dns1","",0},
    {"friendly_name","WNDR4500v2",0},{"wps_device_name","WNDR4500v2",0},
    {"wsc_friendlyname","",1},{"wan_hostname","",0},{"wan_domain","",0},
    {"wan_hwaddr2","",0},{"wan_ipaddr","0.0.0.0",0},
    {"wan_netmask","0.0.0.0",0},{"wan_gateway","0.0.0.0",0},
    {"blank_state","0",0},{"wan_ifname","eth1",0},{"wan_ifnames","eth1",0},
    {"lan_ifname","br0",0},{"lan_ifnames","eth0 eth2 eth3 eth4",0},
    {"wan_hwaddr","",0},{"lan_hwaddr","",0},
    {"wla_wlanstate","Disable",0},{"wlg_wlanstate","Disable",0},
    {"dhcp_serv_ip","",0},{"wan_lease","0",0},
    {"dhcp_devname","",1},{"dhcp_resrv_ip","",0},{"dhcp_resrv_mac","",0},
    {"gui_Internet_state","0",0},{"gui_AttachedDevices_num","0",0},
    {"os_version","",0}
};

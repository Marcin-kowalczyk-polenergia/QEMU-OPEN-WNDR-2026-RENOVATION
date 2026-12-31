/* SPDX-License-Identifier: MIT */
static struct page {
    const char *path, *type;
    const void *data;
    size_t length;
} pages[] = {
    { .path = "/ADV_home2.htm", .type = "text/html; charset=utf-8" },
    { .path = "/BAS_basictop1.htm", .type = "text/html; charset=utf-8" },
    { .path = "/BAS_ether.htm", .type = "text/html; charset=utf-8" },
    { .path = "/BAS_wtest_d.htm", .type = "text/html; charset=utf-8" },
    { .path = "/BAS_wtest_l.htm", .type = "text/html; charset=utf-8" },
    { .path = "/DEV_device2.htm", .type = "text/html; charset=utf-8" },
    { .path = "/DIG_reboot.htm", .type = "text/html; charset=utf-8" },
    { .path = "/DashBoard.htm", .type = "text/html; charset=utf-8" },
    { .path = "/FW_log.htm", .type = "text/html; charset=utf-8" },
    { .path = "/LAN_lan.htm", .type = "text/html; charset=utf-8" },
    { .path = "/LAN_reserv_add.htm", .type = "text/html; charset=utf-8" },
    { .path = "/LAN_reserv_edit.htm", .type = "text/html; charset=utf-8" },
    { .path = "/PWD_password.htm", .type = "text/html; charset=utf-8" },
    { .path = "/RST_interval.htm", .type = "text/html; charset=utf-8" },
    { .path = "/RST_st_dhcp.htm", .type = "text/html; charset=utf-8" },
    { .path = "/RST_statistics.htm", .type = "text/html; charset=utf-8" },
    { .path = "/RST_stattbl.htm", .type = "text/html; charset=utf-8" },
    { .path = "/STR_routes.htm", .type = "text/html; charset=utf-8" },
    { .path = "/TDN.html", .type = "text/html; charset=utf-8" },
    { .path = "/TUP.html", .type = "text/html; charset=utf-8" },
    { .path = "/auth.js", .type = "application/javascript" },
    { .path = "/css/mainpage.css", .type = "text/css; charset=utf-8" },
    { .path = "/css/table_noh.css", .type = "text/css; charset=utf-8" },
    { .path = "/css/worktree.css", .type = "text/css; charset=utf-8" },
    { .path = "/img/HackThePlanet.png", .type = "image/png" },
    { .path = "/live.js", .type = "application/javascript" },
    { .path = "/login.htm", .type = "text/html; charset=utf-8" },
    { .path = "/start.htm", .type = "text/html; charset=utf-8" },
    { .path = "/static-routes.js", .type = "application/javascript" },
    { .path = "/worktree.js", .type = "application/javascript" },
    { .path = "/FW_forward.htm", .type = "text/html; charset=utf-8" },
    { .path = "/forward.js", .type = "application/javascript" },
    { .path = "/BAK_backup.htm", .type = "text/html; charset=utf-8" },
    { .path = "/backup.js", .type = "application/javascript" },
    { .path = "/img/internet.png", .type = "image/png" },
    { .path = "/img/radio.svg", .type = "image/svg+xml" },
    { .path = "/img/clients.png", .type = "image/png" },
    { .path = "/img/relay.svg", .type = "image/svg+xml" },
    { .path = "/img/accept.svg", .type = "image/svg+xml" },
    { .path = "/img/cancel.svg", .type = "image/svg+xml" },
    { .path = "/img/alert.svg", .type = "image/svg+xml" },
    { .path = "/css/fields.css", .type = "text/css; charset=utf-8" },
};

static const char *const paths[] = {
    "/cgi-bin/state.cgi",
    "/cgi-bin/services.cgi",
    "/cgi-bin/logs.cgi",
    "/cgi-bin/wan-status.cgi",
    "/cgi-bin/dhcp.cgi",
    "/cgi-bin/config.cgi",
    "/cgi-bin/static-routes.cgi",
    "/cgi-bin/forwards.cgi",
};

static const char *const actions[] = {
    "/action/tor-enable",
    "/action/tor-disable",
    "/action/clear-log",
    "/action/reboot",
    "/action/renew",
};

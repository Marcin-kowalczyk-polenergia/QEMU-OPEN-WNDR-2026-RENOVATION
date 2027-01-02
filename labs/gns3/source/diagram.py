"""Artwork shared by the GNS3 canvas and the offline diagrams."""

from html import escape

INK = "#17364A"
SEA = "#007968"
BLUE = "#236594"
AMBER = "#A55909"
PLUM = "#6142A3"
PAPER = "#F8FAFC"
WIDTH, HEIGHT = 1120, 510
SIZES = {
    "router": (60, 60),
    "ethernet_switch": (72, 32),
    "computer": (65, 59),
    "server": (60, 60),
}


def geometry(extended):
    # The physical Ethernet triangle on the left includes a timed spare NIC.
    return {
        "OpenWNDR": (111, 194),
        "Bench": (354, 194),
        "TestPC": (111, 371),
        "DevPC": (354, 371),
        **(
            {"R2": (583, 194), "R3": (797, 194), "Origin": (1012, 194)}
            if extended
            else {"Campus": (616, 194)}
        ),
    }


def artwork(extended, nodes=None, links=None):
    points = geometry(extended)
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{WIDTH}" height="{HEIGHT}" viewBox="0 0 {WIDTH} {HEIGHT}">'
    ]

    def box(x, y, w, h, fill, r=10, stroke="none"):
        parts.append(
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{stroke}"/>'
        )

    def word(x, y, s, sz=15, fg=INK, b=False, mid=False):
        anchor = "middle" if mid else "start"
        weight = "bold" if b else "normal"
        parts.append(
            f'<text x="{x}" y="{y}" font-family="DejaVu Sans, sans-serif" font-weight="{weight}" font-size="{sz}" text-anchor="{anchor}" fill="{fg}">{escape(s)}</text>'
        )

    box(1, 1, WIDTH - 2, HEIGHT - 2, PAPER, 19, "#D6E3EB")
    box(22, 21, 51, 51, SEA, 11)
    word(48, 55, "02" if extended else "01", 23, "#FFFFFF", True, True)
    word(
        93,
        39,
        "OPEN WNDR    /    ROUTING LAB" if extended else "OPEN WNDR    /    THESIS LAB",
        13,
        SEA,
        True,
    )
    word(
        93,
        68,
        "Three routers, two static routes"
        if extended
        else "Figure 7   /   The dual-interface test bench",
        24,
        INK,
        True,
    )
    box(868, 33, 224, 33, "#E1EEED", 15)
    word(980, 55, "ISOLATED    /    TOR OFF AT BOOT", 11, SEA, True, True)
    box(22, 91, 1070, 1, "#D6E3EB", 0)
    word(
        111,
        122,
        "R1   /   NAT" if extended else "ROUTER   /   NAT",
        13,
        SEA,
        True,
        True,
    )
    word(354, 122, "L2 SWITCH", 13, BLUE, True, True)
    word(233, 175, "WAN", 12, BLUE, True, True)
    word(233, 221, "172.20.8.15", 13, BLUE, True, True)
    word(59, 273, "LAN1", 13, SEA, True, True)
    word(59, 295, "192.168.1.1", 13, SEA, False, True)
    word(371, 282, "DevPC", 13, BLUE, True)
    word(111, 453, "NIC 1   /   DHCP", 13, SEA, True, True)
    word(354, 453, "172.20.8.20", 14, BLUE, True, True)
    word(236, 486, "Dashed link   /   NIC 0 returns on a timer", 14, AMBER, True, True)
    if extended:
        word(583, 122, "FORWARD ROUTE", 13, BLUE, True, True)
        word(797, 122, "RETURN ROUTE", 13, PLUM, True, True)
        word(1012, 122, "HTTP SERVER", 13, PLUM, True, True)
        word(468, 172, "172.20.8.0/24", 13, BLUE, True, True)
        word(690, 172, "10.23.0.0/30", 13, PLUM, True, True)
        word(904, 172, "10.30.0.0/24", 13, PLUM, True, True)
        word(583, 249, "172.20.8.1  /  10.23.0.1", 13, BLUE, True, True)
        word(797, 249, "10.23.0.2  /  10.30.0.1", 13, PLUM, True, True)
        word(1012, 249, "10.30.0.10", 14, PLUM, True, True)
    else:
        word(616, 122, "DHCP SERVER", 13, BLUE, True, True)
        word(485, 173, "172.20.8.0/24", 13, BLUE, True, True)
        word(616, 250, "172.20.8.1", 14, BLUE, True, True)
        word(747, 147, "THE 2014 BENCH", 14, SEA, True)
        word(747, 180, "DevPC reports the source IP it sees.", 16)
        word(747, 209, "Via the router     172.20.8.15", 15, BLUE, True)
        word(747, 236, "Via recovery       172.20.8.30", 15, AMBER, True)
    box(482, 289, 610, 195, "#18394C", 14)
    word(507, 321, "CONSOLE EXERCISE", 13, "#85DDCC", True)
    steps = (
        [
            ("TestPC", "lab", "Look for TTL 63 and 61."),
            ("R2", "transit down", "Remove the forward route."),
            ("TestPC", "lab", "Only the far test should fail."),
            ("R2", "transit up", "Rerun lab. Repeat with R3."),
        ]
        if extended
        else [
            ("TestPC", "lab", "Check DHCP, HTTP and NAT."),
            ("TestPC", "lab arm 30", "Stop OpenWNDR. Wait 30 s."),
            ("TestPC", "lab rescue", "DevPC should see .30."),
            ("TestPC", "lab arm 600", "Restart router first. Retry lab."),
        ]
    )
    for i, (who, cmd, hint) in enumerate(steps):
        y = 356 + i * 34
        word(507, y, who, 15, "#C9DEEB", True)
        word(614, y, cmd, 16, "#FFFFFF", True)
        word(775, y, hint, 15, "#E2EDF3")
    if nodes:
        names = {n["node_id"]: n["name"] for n in nodes}
        for e in links:
            (x, y), (a, b) = [points[names[v["node_id"]]] for v in e["nodes"]]
            style = e["link_style"]
            dash = 'stroke-dasharray="8 7"' if style["type"] == 2 else ""
            color = style["color"]
            parts.append(
                f'<line x1="{x}" y1="{y}" x2="{a}" y2="{b}" stroke-width="3.5" stroke="{color}" {dash}/>'
            )
        for name, (x, y) in points.items():
            color = (
                SEA
                if name in ("OpenWNDR", "TestPC")
                else PLUM
                if name in ("R3", "Origin")
                else BLUE
            )
            box(x - 56, y - 24, 112, 48, color, 12)
            word(x, y + 5, name, 14, "#FFFFFF", True, True)
    return "".join(parts) + "</svg>"

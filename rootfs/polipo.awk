# SPDX-License-Identifier: MIT
# Apply the period settings to Polipo 1.0.4.1's sample. Keep the upstream
# notice in LICENSES/polipo/COPYING with the sample and derived file.
function block(first, from, size,   i) {
    for (i=0; i<size; i++) out[first+i]=sample[from+i]
}
{ sample[NR]=$0 }
END {
    block(1,11,9)
    out[10]="#proxyAddress \"127.0.0.1\""
    out[11]="#proxyPort = 8118"
    out[12]="proxyPort = 9049"
    out[13]=""
    block(14,20,21)
    out[35]="socksParentProxy = \"192.168.1.1:9048\""
    block(36,42,20)
    out[56]="logFile = \"\""
    out[57]="logSyslog = false"
    block(58,63,20)
    out[78]="#disableLocalInterface = true"
    out[79]="disableConfiguration = true"
    block(80,83,70)

    n=split("7 27 36 45 46 60 69 98 113 114",enabled," ")
    for (i=1; i<=n; i++)
        if (!sub(/^# /,"",out[enabled[i]])) exit 1
    if (!sub(/^# /,"#",out[8]) || !sub(/^# /,"#",out[92])) exit 1

    # Number of spaces on each output line, including blank lines.
    spaces="03344300303523323323322232323232323322332332442323"
    spaces=spaces "32233323232332323232333233233233233222332323332322"
    spaces=spaces "3212221212213312212212221121221221112212121212212"
    for (i=1; i<=149; i++) {
        if (!(i in out)) exit 1
        printf "%*s%s\n", substr(spaces,i,1)+0,"",out[i]
    }
}

#!/bin/sh
# SPDX-License-Identifier: MIT
# Generate the controller's recovery copy of the exact scripts shipped in /rehost.
set -eu
export LC_ALL=C
printf 'static const struct callback callbacks[]={\n'
for name in lan-dhcp-service wan-dhcp-event; do
    file=rootfs/overlay/rehost/$name
    [ -f "$file" ] && [ ! -L "$file" ]
    [ "$(wc -c < "$file")" -lt 24576 ]
    [ "$(head -n 1 "$file")" = '#!/bin/sh' ]
    [ "$(tail -c 1 "$file" | wc -l)" -eq 1 ]
    [ "$(tr -d '\011\012\040-\176' < "$file" | wc -c)" -eq 0 ]
    printf '    {"/rehost/%s","' "$name"
    # Copy tabs and newlines explicitly. Reject possible C trigraphs.
    awk 'index($0,"??") {exit 1}
         {for (i=1; i<=length($0); i++) {
             c=substr($0,i,1)
             if (c=="\"" || c=="\\") printf "\\"
             if (c=="\t") printf "\\t"
             else printf "%s",c
          }
          printf "\\n"}' "$file"
    printf '"},\n'
done
printf '};\n'

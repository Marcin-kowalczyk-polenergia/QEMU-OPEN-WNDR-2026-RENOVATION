# SPDX-License-Identifier: MIT
BEGIN {print "static const char packed_usage[] ALIGN1 = "}
{
    printf "\""
    for (i=1; i<=NF; i++) printf "\\x%s",$i
    print "\""
}
END {print "\"\"\n;\n#define SIZEOF_usage_messages " bytes}

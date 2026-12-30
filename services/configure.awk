# SPDX-License-Identifier: MIT
# Apply only observed target definitions to the upstream configuration template.
NR==FNR {
    if ($1 !~ /^[A-Za-z_][A-Za-z0-9_]*$/ || $1 in settings) exit 2
    settings[$1]=$0
    next
}
FNR==1 {print "/* " output ".  Generated from " template " by configure.  */"}
/^#[ \t]*undef[ \t]/ {
    if ($NF in settings) {
        print "#define " settings[$NF]
        delete settings[$NF]
    } else print "/* " $0 " */"
    next
}
{print}
END {for (k in settings) {print "Unapplied option " k > "/dev/stderr"; exit 1}}

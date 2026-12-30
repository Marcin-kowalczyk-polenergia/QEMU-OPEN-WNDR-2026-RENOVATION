# SPDX-License-Identifier: MIT
# Expand the saved BusyBox applet selections into its C preprocessor switches.
BEGIN {
    print "/*\n * Automatically generated C config: don't edit\n * Busybox version: 1.7.2\n */"
    print "#define AUTOCONF_TIMESTAMP \"2014-03-18 16:20:24 CET\"\n"
}
NR <= 5 || /^#?$/ { next }
/^# CONFIG_[[:alnum:]_]+ is not set$/ {
    key = substr($2,8)
    print "#undef CONFIG_" key
    print "#define ENABLE_" key " 0"
    print "#define USE_" key "(...)"
    print "#define SKIP_" key "(...) __VA_ARGS__"
    next
}
/^# / { print "\n/*\n * " substr($0,3) "\n */"; next }
/^CONFIG_[[:alnum:]_]+=/ {
    eq = index($0,"=")
    key = substr($0,8,eq-8)
    val = substr($0,eq+1)
    print "#define CONFIG_" key " " (val=="y" ? "1" : val)
    print "#define ENABLE_" key " 1"
    print "#define USE_" key "(...) __VA_ARGS__"
    print "#define SKIP_" key "(...)"
    next
}
{ print "Unrecognized configuration line " NR > "/dev/stderr"; exit 1 }

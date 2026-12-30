#!/bin/sh
candidate_root=/router
. $candidate_root/guard.sh
exec $candidate_root/bin/router-control dhcp 2>/dev/console

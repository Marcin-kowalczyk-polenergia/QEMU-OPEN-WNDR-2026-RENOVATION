#!/bin/sh
candidate_root=/router
. $candidate_root/guard.sh
exec $candidate_root/bin/router-control config 2>/dev/console

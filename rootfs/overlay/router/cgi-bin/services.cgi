#!/bin/sh
candidate_root=/router
. $candidate_root/guard.sh
echo 'Content-Type: application/json'
echo 'Cache-Control: no-store'
echo 'X-Content-Type-Options: nosniff'
echo
exec $candidate_root/bin/router-state services

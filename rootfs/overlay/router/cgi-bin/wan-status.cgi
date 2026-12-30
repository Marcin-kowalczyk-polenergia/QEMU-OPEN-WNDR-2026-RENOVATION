#!/bin/sh
candidate_root=/router
# Install only in the authenticated loopback candidate. Root-owned fixed path.
# Restored UID 0 CGI only reads samples; the monitor performs the probes.
. $candidate_root/guard.sh
echo 'Content-Type: application/json'
echo 'Cache-Control: no-store'
echo 'X-Content-Type-Options: nosniff'
echo
exec $candidate_root/bin/router-wan-probe --status

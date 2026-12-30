#!/bin/sh
candidate_root=/router
# Fixed POST body: session secret (64 hex bytes) + one action byte + typed data, if any.
# The direct root CGI worker validates the token and operation independently.
if [ "${REMOTE_ADDR:-}" != 127.0.0.1 ] ||
   [ "${REQUEST_METHOD:-}" != POST ] ||
   { [ "${CONTENT_LENGTH:-}" != 65 ] && [ "${CONTENT_LENGTH:-}" != 66 ] && [ "${CONTENT_LENGTH:-}" != 68 ] && [ "${CONTENT_LENGTH:-}" != 126 ] && [ "${CONTENT_LENGTH:-}" != 74 ] && [ "${CONTENT_LENGTH:-}" != 257 ] && [ "$CONTENT_LENGTH" != 97 ] && [ "$CONTENT_LENGTH" != 215 ] && [ "$CONTENT_LENGTH" != 156 ] && [ "$CONTENT_LENGTH" != 70 ] && [ "$CONTENT_LENGTH" != 5099 ] && [ "$CONTENT_LENGTH" != 5131 ]; } ||
   [ "${CONTENT_TYPE:-}" != application/octet-stream ] ||
   [ -n "${QUERY_STRING:-}" ] || [ -n "${PATH_INFO:-}" ] || [ "$#" -ne 0 ]; then
    printf 'Status: 403 Forbidden\nContent-Type: text/plain\n\nInvalid action request\n'
    exit 0
fi
exec $candidate_root/bin/router-control action "$candidate_root/action.lock" 2>/dev/console

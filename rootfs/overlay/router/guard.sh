# CGI guard: sourced only from the root-owned guest CGI; no request input
# is used as a path or command. Boa listens ONLY on guest loopback.
if [ "${REMOTE_ADDR:-}" != 127.0.0.1 ]; then
    echo 'Status: 403 Forbidden'
    echo 'Content-Type: text/plain'
    echo
    echo 'Loopback only'
    exit 0
fi
if [ "${REQUEST_METHOD:-}" != GET ]; then
    echo 'Status: 405 Method Not Allowed'
    echo 'Allow: GET'
    echo 'Content-Type: text/plain'
    echo
    echo 'Read-only endpoint'
    exit 0
fi
if [ -n "${QUERY_STRING:-}" ] || [ -n "${PATH_INFO:-}" ] || [ "$#" -ne 0 ]; then
    echo 'Status: 400 Bad Request'
    echo 'Content-Type: text/plain'
    echo
    echo 'No parameters accepted'
    exit 0
fi

/* SPDX-License-Identifier: MIT
 * Modified 2026-12-21 to validate subnet and dynamic range.
 * WNDR wired rehost, 2026-12-20. Reuse udhcpd's two original lookups.
 * Lease, requested-address and ciaddr values are in network order.
 * Only find_reserved_ip() returns its result in host order.
 */
#ifndef WNDR_RESERVATION_POLICY_H
#define WNDR_RESERVATION_POLICY_H
static inline int wndr_permitted(u_int32_t address, u_int8_t *mac)
{
    u_int32_t reserved = find_reserved_ip(mac);
    if (!dhcp_usable_host(address)) return 0;
    if (!reserved && (ntohl(address) < ntohl(server_config.start) ||
                      ntohl(address) > ntohl(server_config.end))) return 0;
    if (reserved && htonl(reserved) != address)
        return 0;
    return check_reserved_ip(address, mac);
}

/* Never evict another client's unexpired lease to make a new offer.
 * The former client can release it, move to a new address or expire.
 * Do not change any other lease or overwrite the lease file here. */
static inline int wndr_occupied(u_int32_t address, const u_int8_t *mac)
{
    struct dhcpOfferedAddr *owner = find_lease_by_yiaddr(address);
    return owner && !lease_expired(owner) && memcmp(owner->chaddr,mac,6) != 0;
}
#endif

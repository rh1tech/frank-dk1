/* frank-dk1 — byte order (the board is little-endian, as the network's is not) */
#ifndef FRANK_DK1_ARPA_INET_H
#define FRANK_DK1_ARPA_INET_H
#include <stdint.h>
static inline uint32_t htonl(uint32_t v) { return __builtin_bswap32(v); }
static inline uint32_t ntohl(uint32_t v) { return __builtin_bswap32(v); }
static inline uint16_t htons(uint16_t v) { return __builtin_bswap16(v); }
static inline uint16_t ntohs(uint16_t v) { return __builtin_bswap16(v); }
#endif

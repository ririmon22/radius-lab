#ifndef RLAB_TEAP_TLS13_H
#define RLAB_TEAP_TLS13_H
#include <openssl/ssl.h>
#include <stdint.h>

enum { TEAP_SEED = 40, TEAP_CMK = 20, TEAP_KEY = 64, TEAP_ID = 65, TEAP_BINDING = 80 };

int teap13_seed(SSL *tls, uint8_t out[TEAP_SEED]);
int teap13_id(SSL *tls, uint8_t out[TEAP_ID]);
/* Call separately for MSK and EMSK branches using their corresponding seeds.
 * The input and output seed may alias. An absent inner key is (NULL, 0). */
int teap13_chain(SSL *tls, const uint8_t prior[TEAP_SEED], const uint8_t *inner,
                 size_t inner_len, uint8_t next[TEAP_SEED], uint8_t cmk[TEAP_CMK]);
int teap13_keys(SSL *tls, const uint8_t seed[TEAP_SEED], uint8_t msk[TEAP_KEY],
                uint8_t emsk[TEAP_KEY]);
/* Callers validate TLV header, flags, nonce and state before MAC processing.
 * Outer TLV spans include all fragments of the initial message in wire order. */
int teap13_mac(SSL *tls, const uint8_t cmk[TEAP_CMK], const uint8_t binding[TEAP_BINDING],
               const uint8_t *server_outer, size_t server_len,
               const uint8_t *peer_outer, size_t peer_len, uint8_t out[TEAP_CMK]);
int teap13_verify(SSL *tls, const uint8_t cmk[TEAP_CMK], const uint8_t binding[TEAP_BINDING],
                  const uint8_t *server_outer, size_t server_len,
                  const uint8_t *peer_outer, size_t peer_len, const uint8_t expected[TEAP_CMK]);
#endif

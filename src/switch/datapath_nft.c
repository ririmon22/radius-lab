#include "datapath.h"
#include "app.h"
#include <arpa/inet.h>
#include <libnftnl/chain.h>
#include <libnftnl/expr.h>
#include <libnftnl/rule.h>
#include <libnftnl/set.h>
#include <libnftnl/table.h>
#include <linux/if_ether.h>
#include <linux/netfilter.h>
#include <linux/netfilter_bridge.h>
#include <linux/netfilter/nf_tables.h>
#include <linux/netfilter/nfnetlink.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>

#define TABLE "rlab10"
#define SET "permission"
enum { KEY_MKA_OR_PLAIN = 1, KEY_MACSEC = 2 };

typedef struct {
    struct mnl_nlmsg_batch *batch;
    Datapath *dp;
    unsigned requests;
} Transaction;

static struct nlmsghdr *message(Transaction *tx, uint16_t type, uint16_t flags)
{
    ++tx->requests;
    return nftnl_nlmsg_build_hdr(mnl_nlmsg_batch_current(tx->batch), type,
                                NFPROTO_BRIDGE, flags | NLM_F_ACK, ++tx->dp->seq);
}

static int receive(Datapath *dp, char *buffer, size_t size, int64_t deadline)
{
    int64_t left = deadline - mono_ms();
    if (left <= 0) return -1;
    struct pollfd ready = {mnl_socket_get_fd(dp->socket), POLLIN, 0};
    if (poll(&ready, 1, (int)left) != 1) return -1;
    ssize_t n = mnl_socket_recvfrom(dp->socket, buffer, size);
    return n > 0 && n < (ssize_t)size ? (int)n : -1;
}

static int commit(Transaction *tx)
{
    Datapath *dp = tx->dp;
    uint32_t first = dp->seq - tx->requests + 1, last = dp->seq;
    if (!mnl_nlmsg_batch_next(tx->batch)) return -1;
    nftnl_batch_end(mnl_nlmsg_batch_current(tx->batch), ++dp->seq);
    if (!mnl_nlmsg_batch_next(tx->batch) ||
        mnl_socket_sendto(dp->socket, mnl_nlmsg_batch_head(tx->batch),
                          mnl_nlmsg_batch_size(tx->batch)) < 0) return -1;
    unsigned seen = 0;
    char buffer[8192];
    int64_t deadline = mono_ms() + 100;
    while (seen != (1U << tx->requests) - 1) {
        int length = receive(dp, buffer, sizeof(buffer), deadline);
        if (length < 0) return -1;
        for (struct nlmsghdr *h = (void *)buffer; mnl_nlmsg_ok(h, length);
             h = mnl_nlmsg_next(h, &length)) {
            if (h->nlmsg_pid != mnl_socket_get_portid(dp->socket) || h->nlmsg_type != NLMSG_ERROR ||
                mnl_nlmsg_get_payload_len(h) < sizeof(struct nlmsgerr)) return -1;
            const struct nlmsgerr *error = mnl_nlmsg_get_payload(h);
            if (error->error || h->nlmsg_seq < first || h->nlmsg_seq > last) return -1;
            seen |= 1U << (h->nlmsg_seq - first);
        }
        if (length) return -1;
    }
    return 0;
}

static bool next(Transaction *tx)
{
    return mnl_nlmsg_batch_next(tx->batch);
}

static struct nftnl_set *make_set(void)
{
    struct nftnl_set *s = nftnl_set_alloc();
    if (!s) return NULL;
    if (nftnl_set_set_str(s, NFTNL_SET_TABLE, TABLE) || nftnl_set_set_str(s, NFTNL_SET_NAME, SET)) {
        nftnl_set_free(s);
        return NULL;
    }
    nftnl_set_set_u32(s, NFTNL_SET_FAMILY, NFPROTO_BRIDGE);
    return s;
}

static int chain(Transaction *tx, const char *name, unsigned hook)
{
    struct nftnl_chain *c = nftnl_chain_alloc();
    if (!c) return -1;
    int result = -1;
    if (nftnl_chain_set_str(c, NFTNL_CHAIN_TABLE, TABLE) ||
        nftnl_chain_set_str(c, NFTNL_CHAIN_NAME, name) ||
        nftnl_chain_set_str(c, NFTNL_CHAIN_TYPE, "filter")) goto done;
    nftnl_chain_set_u32(c, NFTNL_CHAIN_HOOKNUM, hook);
    bool ingress = hook == NF_BR_PRE_ROUTING;
    nftnl_chain_set_s32(c, NFTNL_CHAIN_PRIO, ingress ? -300 : -200);
    nftnl_chain_set_u32(c, NFTNL_CHAIN_POLICY, ingress ? NF_ACCEPT : NF_DROP);
    nftnl_chain_nlmsg_build_payload(message(tx, NFT_MSG_NEWCHAIN, NLM_F_CREATE | NLM_F_EXCL), c);
    result = 0;
done:
    nftnl_chain_free(c);
    return result;
}

static struct nftnl_expr *expression(struct nftnl_rule *r, const char *name)
{
    struct nftnl_expr *e = nftnl_expr_alloc(name);
    if (e) nftnl_rule_add_expr(r, e);
    return e;
}

static int compare(struct nftnl_rule *r, const void *value, unsigned length, unsigned op)
{
    struct nftnl_expr *e = expression(r, "cmp");
    if (!e) return -1;
    nftnl_expr_set_u32(e, NFTNL_EXPR_CMP_SREG, NFT_REG_1);
    nftnl_expr_set_u32(e, NFTNL_EXPR_CMP_OP, op);
    return nftnl_expr_set(e, NFTNL_EXPR_CMP_DATA, value, length);
}

static int meta(struct nftnl_rule *r, uint32_t kind, uint32_t value)
{
    struct nftnl_expr *e = expression(r, "meta");
    if (!e) return -1;
    nftnl_expr_set_u32(e, NFTNL_EXPR_META_KEY, kind);
    nftnl_expr_set_u32(e, NFTNL_EXPR_META_DREG, NFT_REG_1);
    return compare(r, &value, sizeof(value), NFT_CMP_EQ);
}

static int payload_compare(struct nftnl_rule *r, unsigned offset, const void *value, unsigned length, unsigned op)
{
    struct nftnl_expr *e = expression(r, "payload");
    if (!e) return -1;
    nftnl_expr_set_u32(e, NFTNL_EXPR_PAYLOAD_BASE, NFT_PAYLOAD_LL_HEADER);
    nftnl_expr_set_u32(e, NFTNL_EXPR_PAYLOAD_DREG, NFT_REG_1);
    nftnl_expr_set_u32(e, NFTNL_EXPR_PAYLOAD_OFFSET, offset);
    nftnl_expr_set_u32(e, NFTNL_EXPR_PAYLOAD_LEN, length);
    return compare(r, value, length, op);
}

static int payload(struct nftnl_rule *r, unsigned offset, const void *value, unsigned length)
{
    return payload_compare(r, offset, value, length, NFT_CMP_EQ);
}

/* broute returns authentication EAPOL to its original access port. */
static int eapol_ingress(Transaction *tx, const Port *port)
{
    struct nftnl_rule *r = nftnl_rule_alloc();
    if (!r) return -1;
    int result = -1;
    const uint16_t eapol = htons(ETH_P_PAE);
    const uint8_t mka = 5, enabled = 1;
    if (nftnl_rule_set_str(r, NFTNL_RULE_TABLE, TABLE) ||
        nftnl_rule_set_str(r, NFTNL_RULE_CHAIN, "eapol_ingress") ||
        meta(r, NFT_META_IIF, port->ifindex) ||
        payload(r, 2 * ETH_ALEN, &eapol, sizeof(eapol)) ||
        payload_compare(r, ETH_HLEN + 1, &mka, sizeof(mka), NFT_CMP_NEQ) ||
        !expression(r, "counter")) goto done;
    struct nftnl_expr *e = expression(r, "immediate");
    if (!e) goto done;
    nftnl_expr_set_u32(e, NFTNL_EXPR_IMM_DREG, NFT_REG_1);
    if (nftnl_expr_set(e, NFTNL_EXPR_IMM_DATA, &enabled, sizeof(enabled))) goto done;
    e = expression(r, "meta");
    if (!e) goto done;
    nftnl_expr_set_u32(e, NFTNL_EXPR_META_KEY, NFT_META_BRI_BROUTE);
    nftnl_expr_set_u32(e, NFTNL_EXPR_META_SREG, NFT_REG_1);
    nftnl_rule_nlmsg_build_payload(message(tx, NFT_MSG_NEWRULE, NLM_F_CREATE | NLM_F_APPEND), r);
    result = 0;
done:
    nftnl_rule_free(r);
    return result;
}

static int verdict(struct nftnl_rule *r, uint32_t key)
{
    if (key) {
        struct nftnl_expr *e = expression(r, "immediate");
        if (!e) return -1;
        nftnl_expr_set_u32(e, NFTNL_EXPR_IMM_DREG, NFT_REG_1);
        if (nftnl_expr_set(e, NFTNL_EXPR_IMM_DATA, &key, sizeof(key))) return -1;
        e = expression(r, "lookup");
        if (!e) return -1;
        nftnl_expr_set_u32(e, NFTNL_EXPR_LOOKUP_SREG, NFT_REG_1);
        nftnl_expr_set_u32(e, NFTNL_EXPR_LOOKUP_SET_ID, 1);
        if (nftnl_expr_set_str(e, NFTNL_EXPR_LOOKUP_SET, SET)) return -1;
    }
    if (!expression(r, "counter")) return -1;
    struct nftnl_expr *e = expression(r, "immediate");
    if (!e) return -1;
    nftnl_expr_set_u32(e, NFTNL_EXPR_IMM_DREG, NFT_REG_VERDICT);
    nftnl_expr_set_u32(e, NFTNL_EXPR_IMM_VERDICT, NF_ACCEPT);
    return 0;
}

static int rule(Transaction *tx, const Port *from, const Port *to, uint16_t proto)
{
    struct nftnl_rule *r = nftnl_rule_alloc();
    if (!r) return -1;
    int result = -1;
    uint16_t eth = htons(proto);
    const uint8_t pae_group[ETH_ALEN] = {0x01, 0x80, 0xc2, 0x00, 0x00, 0x03};
    const uint8_t mka_type = 5;
    bool mka = to && proto == ETH_P_PAE;
    if (nftnl_rule_set_str(r, NFTNL_RULE_TABLE, TABLE) ||
        nftnl_rule_set_str(r, NFTNL_RULE_CHAIN, to ? "forward" : "input") ||
        meta(r, NFT_META_IIF, from->ifindex) ||
        (to && meta(r, NFT_META_OIF, to->ifindex)) ||
        payload(r, ETH_ALEN, from->mac, ETH_ALEN) ||
        payload(r, 2 * ETH_ALEN, &eth, sizeof(eth)) ||
        (mka && (payload(r, 0, pae_group, sizeof(pae_group)) ||
                 payload(r, ETH_HLEN + 1, &mka_type, sizeof(mka_type)))) ||
        verdict(r, !to ? 0 : proto == ETH_P_MACSEC ? KEY_MACSEC : KEY_MKA_OR_PLAIN)) goto done;
    nftnl_rule_nlmsg_build_payload(message(tx, NFT_MSG_NEWRULE, NLM_F_CREATE | NLM_F_APPEND), r);
    result = 0;
done:
    nftnl_rule_free(r);
    return result;
}

static int provision(Transaction *tx, const Port ports[2])
{
    struct nftnl_table *t = nftnl_table_alloc();
    if (!t) return -1;
    if (nftnl_table_set_str(t, NFTNL_TABLE_NAME, TABLE)) { nftnl_table_free(t); return -1; }
    nftnl_table_nlmsg_build_payload(message(tx, NFT_MSG_NEWTABLE, NLM_F_CREATE | NLM_F_EXCL), t);
    nftnl_table_free(t);
    if (!next(tx) || chain(tx, "input", NF_BR_LOCAL_IN) ||
        !next(tx) || chain(tx, "output", NF_BR_LOCAL_OUT) ||
        !next(tx) || chain(tx, "forward", NF_BR_FORWARD) || !next(tx)) return -1;
    if (tx->dp->protected_mode &&
        (chain(tx, "eapol_ingress", NF_BR_PRE_ROUTING) || !next(tx) ||
         eapol_ingress(tx, &ports[0]) || !next(tx) ||
         eapol_ingress(tx, &ports[1]) || !next(tx))) return -1;
    struct nftnl_set *s = make_set();
    if (!s) return -1;
    nftnl_set_set_u32(s, NFTNL_SET_ID, 1);
    nftnl_set_set_u32(s, NFTNL_SET_FLAGS, NFT_SET_TIMEOUT);
    nftnl_set_set_u32(s, NFTNL_SET_KEY_TYPE, NFT_DATA_VALUE);
    nftnl_set_set_u32(s, NFTNL_SET_KEY_LEN, sizeof(uint32_t));
    nftnl_set_set_u64(s, NFTNL_SET_TIMEOUT, LEASE_MS);
    nftnl_set_nlmsg_build_payload(message(tx, NFT_MSG_NEWSET, NLM_F_CREATE | NLM_F_EXCL), s);
    nftnl_set_free(s);
    const uint16_t plain[] = {ETH_P_IP, ETH_P_IPV6, ETH_P_ARP};
    const uint16_t protected[] = {ETH_P_PAE, ETH_P_MACSEC};
    const uint16_t *allowed = tx->dp->protected_mode ? protected : plain;
    unsigned count = tx->dp->protected_mode ? 2 : 3;
    for (unsigned i = 0; i < 2; ++i) {
        if (!next(tx) || rule(tx, &ports[i], NULL, ETH_P_PAE)) return -1;
        for (unsigned j = 0; j < count; ++j)
            if (!next(tx) || rule(tx, &ports[i], &ports[1 - i], allowed[j])) return -1;
    }
    return 0;
}

static void begin(Transaction *tx, Datapath *dp, char *buffer, size_t size)
{
    tx->dp = dp;
    tx->requests = 0;
    tx->batch = mnl_nlmsg_batch_start(buffer, size);
    nftnl_batch_begin(mnl_nlmsg_batch_current(tx->batch), ++dp->seq);
}

int dp_open(Datapath *dp, const Port ports[2], bool protected_mode)
{
    dp->protected_mode = protected_mode;
    dp->socket = mnl_socket_open2(NETLINK_NETFILTER, SOCK_CLOEXEC);
    if (!dp->socket || mnl_socket_bind(dp->socket, 0, MNL_SOCKET_AUTOPID)) goto fail;
    char buffer[16384];
    Transaction tx;
    begin(&tx, dp, buffer, sizeof(buffer) / 2);
    int result = !next(&tx) || provision(&tx, ports) || commit(&tx);
    mnl_nlmsg_batch_stop(tx.batch);
    if (!result) return 0;
fail:
    dp_close(dp);
    return -1;
}

int dp_apply_staged(Datapath *dp, unsigned control, unsigned macsec)
{
    if (control > LEASE_MS || macsec > control || (macsec && !dp->protected_mode))
        return -1;
    struct nftnl_set *s = make_set();
    if (!s) return -1;
    char buffer[8192];
    Transaction tx;
    begin(&tx, dp, buffer, sizeof(buffer) / 2);
    int result = -1;
    if (!next(&tx)) goto done;
    nftnl_set_elems_nlmsg_build_payload(message(&tx, NFT_MSG_DELSETELEM, 0), s);
    const unsigned durations[] = {control, macsec};
    for (uint32_t key = KEY_MKA_OR_PLAIN; key <= KEY_MACSEC; key++) {
        unsigned lease = durations[key - KEY_MKA_OR_PLAIN];
        if (!lease) continue;
        struct nftnl_set_elem *element = nftnl_set_elem_alloc();
        if (!element) goto done;
        nftnl_set_elem_add(s, element);
        if (nftnl_set_elem_set(element, NFTNL_SET_ELEM_KEY, &key, sizeof(key))) goto done;
        nftnl_set_elem_set_u64(element, NFTNL_SET_ELEM_TIMEOUT, lease);
    }
    if (control) {
        if (!next(&tx)) goto done;
        nftnl_set_elems_nlmsg_build_payload(message(&tx, NFT_MSG_NEWSETELEM, NLM_F_CREATE), s);
    }
    result = commit(&tx);
done:
    mnl_nlmsg_batch_stop(tx.batch);
    nftnl_set_free(s);
    return result;
}

int dp_apply(Datapath *dp, unsigned lease)
{
    return dp_apply_staged(dp, lease, dp->protected_mode ? lease : 0);
}

static int element_cb(struct nftnl_set_elem *element, void *data)
{
    uint32_t length;
    const void *value = nftnl_set_elem_get(element, NFTNL_SET_ELEM_KEY, &length);
    uint64_t *remaining = data;
    uint32_t key;
    if (!value || length != sizeof(key) ||
        !nftnl_set_elem_is_set(element, NFTNL_SET_ELEM_EXPIRATION)) return -1;
    memcpy(&key, value, sizeof(key));
    if (key < KEY_MKA_OR_PLAIN || key > KEY_MACSEC || remaining[key - 1]) return -1;
    remaining[key - 1] = nftnl_set_elem_get_u64(element, NFTNL_SET_ELEM_EXPIRATION);
    return remaining[key - 1] && remaining[key - 1] <= LEASE_MS ? 0 : -1;
}

int dp_read_staged(Datapath *dp, uint64_t remaining[2])
{
    struct nftnl_set *s = make_set();
    if (!s) return -1;
    char buffer[8192];
    uint32_t seq = ++dp->seq;
    struct nlmsghdr *h = nftnl_nlmsg_build_hdr(buffer, NFT_MSG_GETSETELEM, NFPROTO_BRIDGE,
                                             NLM_F_DUMP, seq);
    nftnl_set_elems_nlmsg_build_payload(h, s);
    nftnl_set_free(s);
    if (mnl_socket_sendto(dp->socket, h, h->nlmsg_len) < 0) return -1;
    int64_t deadline = mono_ms() + 100;
    remaining[0] = remaining[1] = 0;
    for (;;) {
        int len = receive(dp, buffer, sizeof(buffer), deadline);
        if (len < 0) return -1;
        for (h = (void *)buffer; mnl_nlmsg_ok(h, len); h = mnl_nlmsg_next(h, &len)) {
            if (h->nlmsg_seq != seq || h->nlmsg_pid != mnl_socket_get_portid(dp->socket) ||
                h->nlmsg_flags & NLM_F_DUMP_INTR) return -1;
            if (h->nlmsg_type == NLMSG_DONE) {
                int result;
                if (mnl_nlmsg_get_payload_len(h) < sizeof(result)) return -1;
                memcpy(&result, mnl_nlmsg_get_payload(h), sizeof(result));
                return result ? -1 : 0;
            }
            if (h->nlmsg_type != ((NFNL_SUBSYS_NFTABLES << 8) | NFT_MSG_NEWSETELEM)) return -1;
            s = nftnl_set_alloc();
            if (!s) return -1;
            int result = nftnl_set_elems_nlmsg_parse(h, s) || nftnl_set_elem_foreach(s, element_cb, remaining);
            nftnl_set_free(s);
            if (result) return -1;
        }
        if (len) return -1;
    }
}

int dp_read(Datapath *dp, uint64_t *remaining)
{
    uint64_t stages[2];
    if (dp_read_staged(dp, stages) || (!dp->protected_mode && stages[1]))
        return -1;
    *remaining = stages[0] > stages[1] ? stages[0] : stages[1];
    return 0;
}

typedef struct {
    const Port *ports;
    DatapathStats *stats;
    unsigned hooks, ingress[2], forward[2], eapol[2];
    bool protected_mode;
} Inventory;

static int inventory_chain(const struct nlmsghdr *h, Inventory *inventory)
{
    struct nftnl_chain *chain = nftnl_chain_alloc();
    if (!chain) return -1;
    int result = -1;
    if (nftnl_chain_nlmsg_parse(h, chain)) goto done;
    const char *table = nftnl_chain_get_str(chain, NFTNL_CHAIN_TABLE);
    if (!table || strcmp(table, TABLE)) { result = 0; goto done; }
    const char *name = nftnl_chain_get_str(chain, NFTNL_CHAIN_NAME);
    const char *type = nftnl_chain_get_str(chain, NFTNL_CHAIN_TYPE);
    unsigned hook = nftnl_chain_get_u32(chain, NFTNL_CHAIN_HOOKNUM);
    bool eapol = hook == NF_BR_PRE_ROUTING;
    if (!name || !type || strcmp(type, "filter") ||
        !nftnl_chain_is_set(chain, NFTNL_CHAIN_POLICY) ||
        nftnl_chain_get_u32(chain, NFTNL_CHAIN_POLICY) != (eapol ? NF_ACCEPT : NF_DROP) ||
        nftnl_chain_get_s32(chain, NFTNL_CHAIN_PRIO) != (eapol ? -300 : -200)) goto done;
    if (!(inventory->protected_mode && eapol && !strcmp(name, "eapol_ingress")) &&
        (hook != NF_BR_LOCAL_IN || strcmp(name, "input")) &&
        (hook != NF_BR_LOCAL_OUT || strcmp(name, "output")) &&
        (hook != NF_BR_FORWARD || strcmp(name, "forward"))) goto done;
    if (inventory->hooks & (1U << hook)) goto done;
    inventory->hooks |= 1U << hook;
    ++inventory->stats->chains;
    result = 0;
done:
    nftnl_chain_free(chain);
    return result;
}

static int inventory_rule(const struct nlmsghdr *h, Inventory *inv)
{
    struct nftnl_rule *rule = nftnl_rule_alloc();
    if (!rule) return -1;
    int result = -1;
    struct nftnl_expr_iter *iter = NULL;
    if (nftnl_rule_nlmsg_parse(h, rule)) goto done;
    const char *table = nftnl_rule_get_str(rule, NFTNL_RULE_TABLE);
    if (!table || strcmp(table, TABLE)) { result = 0; goto done; }
    const char *name = nftnl_rule_get_str(rule, NFTNL_RULE_CHAIN);
    if (!name) goto done;
    bool eapol = !strcmp(name, "eapol_ingress");
    if ((eapol && !inv->protected_mode) ||
        (!eapol && strcmp(name, "forward") && strcmp(name, "input"))) goto done;
    iter = nftnl_expr_iter_create(rule);
    if (!iter) goto done;
    struct nftnl_expr *m = nftnl_expr_iter_next(iter);
    struct nftnl_expr *c = nftnl_expr_iter_next(iter);
    uint32_t length, index;
    if (!m || !c || strcmp(nftnl_expr_get_str(m, NFTNL_EXPR_NAME), "meta") ||
        nftnl_expr_get_u32(m, NFTNL_EXPR_META_KEY) != NFT_META_IIF ||
        strcmp(nftnl_expr_get_str(c, NFTNL_EXPR_NAME), "cmp")) goto done;
    const void *value = nftnl_expr_get(c, NFTNL_EXPR_CMP_DATA, &length);
    if (!value || length != sizeof(index)) goto done;
    memcpy(&index, value, sizeof(index));
    unsigned side = index == inv->ports[0].ifindex ? 0 : 1;
    if (index != inv->ports[side].ifindex) goto done;
    bool count = false, lookup = false, broute = false;
    uint64_t packets = 0, bytes = 0;
    for (struct nftnl_expr *e; (e = nftnl_expr_iter_next(iter)); ) {
        const char *kind = nftnl_expr_get_str(e, NFTNL_EXPR_NAME);
        if (!strcmp(kind, "counter")) {
            if (count) goto done;
            count = true;
            packets = nftnl_expr_get_u64(e, NFTNL_EXPR_CTR_PACKETS);
            bytes = nftnl_expr_get_u64(e, NFTNL_EXPR_CTR_BYTES);
        } else if (!strcmp(kind, "meta") &&
                   nftnl_expr_get_u32(e, NFTNL_EXPR_META_KEY) == NFT_META_BRI_BROUTE) {
            if (broute || !nftnl_expr_is_set(e, NFTNL_EXPR_META_SREG) ||
                nftnl_expr_get_u32(e, NFTNL_EXPR_META_SREG) != NFT_REG_1) goto done;
            broute = true;
        } else if (!strcmp(kind, "lookup")) {
            const char *set = nftnl_expr_get_str(e, NFTNL_EXPR_LOOKUP_SET);
            if (lookup || !set || strcmp(set, SET)) goto done;
            lookup = true;
        }
    }
    bool forward = !strcmp(name, "forward");
    if (!count || forward != lookup || eapol != broute) goto done;
    if (forward) {
        ++inv->forward[side];
        inv->stats->packets[side] += packets;
        inv->stats->bytes[side] += bytes;
    } else if (eapol) ++inv->eapol[side];
    else ++inv->ingress[side];
    ++inv->stats->rules;
    result = 0;
done:
    if (iter) nftnl_expr_iter_destroy(iter);
    nftnl_rule_free(rule);
    return result;
}

static int inventory_dump(Datapath *dp, uint16_t request, uint16_t response,
                          int (*inspect)(const struct nlmsghdr *, Inventory *),
                          Inventory *inventory)
{
    char data[8192];
    uint32_t seq = ++dp->seq;
    struct nlmsghdr *h = nftnl_nlmsg_build_hdr(data, request, NFPROTO_BRIDGE, NLM_F_DUMP, seq);
    if (mnl_socket_sendto(dp->socket, h, h->nlmsg_len) < 0) return -1;
    int64_t deadline = mono_ms() + 100;
    for (;;) {
        int len = receive(dp, data, sizeof(data), deadline);
        if (len < 0) return -1;
        for (h = (void *)data; mnl_nlmsg_ok(h, len); h = mnl_nlmsg_next(h, &len)) {
            if (h->nlmsg_seq != seq || h->nlmsg_pid != mnl_socket_get_portid(dp->socket) ||
                h->nlmsg_flags & NLM_F_DUMP_INTR) return -1;
            if (h->nlmsg_type == NLMSG_DONE) {
                int result;
                if (mnl_nlmsg_get_payload_len(h) < sizeof(result)) return -1;
                memcpy(&result, mnl_nlmsg_get_payload(h), sizeof(result));
                return result ? -1 : 0;
            }
            if (h->nlmsg_type != ((NFNL_SUBSYS_NFTABLES << 8) | response) || inspect(h, inventory))
                return -1;
        }
        if (len) return -1;
    }
}

int dp_stats(Datapath *dp, const Port ports[2], DatapathStats *stats)
{
    *stats = (DatapathStats){0};
    Inventory inv = {.ports = ports, .stats = stats, .protected_mode = dp->protected_mode};
    unsigned count = dp->protected_mode ? 2 : 3;
    return inventory_dump(dp, NFT_MSG_GETCHAIN, NFT_MSG_NEWCHAIN, inventory_chain, &inv) ||
           inventory_dump(dp, NFT_MSG_GETRULE, NFT_MSG_NEWRULE, inventory_rule, &inv) ||
           stats->chains != (dp->protected_mode ? 4U : 3U) ||
           inv.eapol[0] != dp->protected_mode || inv.eapol[1] != dp->protected_mode ||
           inv.ingress[0] != 1 || inv.ingress[1] != 1 ||
           inv.forward[0] != count || inv.forward[1] != count ? -1 : 0;
}

void dp_close(Datapath *dp)
{
    if (dp->socket) mnl_socket_close(dp->socket);
    dp->socket = NULL;
}

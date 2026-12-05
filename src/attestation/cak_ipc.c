#define _GNU_SOURCE
#include "cak_ipc.h"

#include <stddef.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

enum { PAIR_OFFSET = 2, SESSION_OFFSET = PAIR_OFFSET + EVIDENCE_ID,
       GENERATION_OFFSET = SESSION_OFFSET + EVIDENCE_SESSION,
       EXPIRY_OFFSET = GENERATION_OFFSET + 8, CAK_OFFSET = EXPIRY_OFFSET + 8,
       CKN_OFFSET = CAK_OFFSET + CAK_AES128_LEN, MESSAGE_LENGTH = CKN_OFFSET + CKN_LEN };

static bool peer_uid(int fd, uid_t expected)
{
    struct ucred credentials;
    socklen_t size = sizeof(credentials);
    return !getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &credentials, &size) &&
           size == sizeof(credentials) && credentials.pid > 0 && credentials.uid == expected;
}

static void encode(uint8_t wire[8], uint64_t value)
{
    for (unsigned n = 8; n; value >>= 8)
        wire[--n] = (uint8_t)value;
}

static uint64_t decode(const uint8_t wire[8])
{
    uint64_t value = 0;
    for (unsigned n = 0; n < 8; ++n)
        value = (value << 8) | wire[n];
    return value;
}

int cak_ipc_listen(const char *path)
{
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    size_t length = strlen(path);
    if (!length || path[0] != '/' || length >= sizeof(address.sun_path))
        return -1;
    memcpy(address.sun_path, path, length + 1);

    char directory[sizeof(address.sun_path)];
    memcpy(directory, path, length + 1);
    *strrchr(directory, '/') = '\0';
    struct stat st;
    int parent = open(directory, O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
    if (parent < 0)
        return -1;
    int valid = !fstat(parent, &st) && st.st_uid == geteuid() && !(st.st_mode & 077);
    close(parent);
    if (!valid)
        return -1;

    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *)&address, offsetof(struct sockaddr_un, sun_path) + length + 1)) {
        close(fd);
        return -1;
    }
    if (chmod(path, 0600) || listen(fd, 1)) {
        close(fd);
        unlink(path);
        return -1;
    }
    return fd;
}

int cak_ipc_accept(int listener)
{
    return accept4(listener, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
}

int cak_ipc_connect(const char *path, uid_t receiver_uid)
{
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    size_t length = strlen(path);
    if (!length || path[0] != '/' || length >= sizeof(address.sun_path))
        return -1;
    memcpy(address.sun_path, path, length + 1);

    int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0)
        return -1;
    if (connect(fd, (struct sockaddr *)&address,
                offsetof(struct sockaddr_un, sun_path) + length + 1) ||
        !peer_uid(fd, receiver_uid)) {
        close(fd);
        return -1;
    }
    return fd;
}

int cak_ipc_publish(int fd, uid_t receiver_uid, const CakPeerPending *pending,
                    const uint8_t pair[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                    uint64_t now)
{
    if (!pending->generation || pending->expires <= now || !peer_uid(fd, receiver_uid) ||
        pending->ack[0] != 1 || pending->ack[1] != 2 ||
        memcmp(pending->ack + PAIR_OFFSET, pair, EVIDENCE_ID) ||
        memcmp(pending->ack + SESSION_OFFSET, session, EVIDENCE_SESSION) ||
        decode(pending->ack + GENERATION_OFFSET) != pending->generation || session[0] != 55)
        return -1;

    uint8_t wire[MESSAGE_LENGTH] = {1, 1};
    memcpy(wire + PAIR_OFFSET, pair, EVIDENCE_ID);
    memcpy(wire + SESSION_OFFSET, session, EVIDENCE_SESSION);
    encode(wire + GENERATION_OFFSET, pending->generation);
    encode(wire + EXPIRY_OFFSET, pending->expires);
    memcpy(wire + CAK_OFFSET, pending->material.cak, CAK_AES128_LEN);
    memcpy(wire + CKN_OFFSET, pending->material.ckn, CKN_LEN);
    ssize_t written = send(fd, wire, sizeof(wire), MSG_NOSIGNAL | MSG_DONTWAIT);
    OPENSSL_cleanse(wire, sizeof(wire));
    return written == sizeof(wire) ? 0 : -1;
}

void cak_ipc_clear(CakIpcLease *lease)
{
    OPENSSL_cleanse(lease, sizeof(*lease));
}

int cak_ipc_receive(int fd, uid_t sender_uid, const uint8_t pair[EVIDENCE_ID],
                    const uint8_t session[EVIDENCE_SESSION], uint64_t floor, uint64_t now,
                    uint64_t maximum_lifetime, CakIpcLease *lease)
{
    if (!peer_uid(fd, sender_uid))
        return -1;

    uint8_t wire[MESSAGE_LENGTH];
    ssize_t length = recv(fd, wire, sizeof(wire), MSG_DONTWAIT | MSG_TRUNC);
    int result = -1;
    if (length != sizeof(wire) || wire[0] != 1 || wire[1] != 1 ||
        memcmp(wire + PAIR_OFFSET, pair, EVIDENCE_ID) ||
        wire[SESSION_OFFSET] != 55 ||
        (session && memcmp(wire + SESSION_OFFSET, session, EVIDENCE_SESSION)))
        goto done;

    uint64_t generation = decode(wire + GENERATION_OFFSET);
    uint64_t expires = decode(wire + EXPIRY_OFFSET);
    if (generation <= floor || expires <= now || expires - now > maximum_lifetime)
        goto done;
    cak_ipc_clear(lease);
    lease->generation = generation;
    lease->expires = expires;
    memcpy(lease->session, wire + SESSION_OFFSET, EVIDENCE_SESSION);
    memcpy(lease->material.cak, wire + CAK_OFFSET, CAK_AES128_LEN);
    memcpy(lease->material.ckn, wire + CKN_OFFSET, CKN_LEN);
    result = 0;
done:
    OPENSSL_cleanse(wire, sizeof(wire));
    return result;
}

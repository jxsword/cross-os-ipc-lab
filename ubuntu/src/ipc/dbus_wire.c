#include "ipc_lab/dbus_wire.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define IPC_DBUS_GUID "0123456789abcdef0123456789abcdef"

static size_t ipc_align8(size_t n) { return (n + 7u) & ~(size_t)7u; }
static size_t ipc_align4(size_t n) { return (n + 3u) & ~(size_t)3u; }

static void ipc_put_u32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff);
    p[3] = (unsigned char)((v >> 24) & 0xff);
}

static uint32_t ipc_get_u32(const unsigned char *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int ipc_dbus_read_line(int fd, char *buf, size_t cap, int timeout_ms)
{
    if (cap == 0) {
        errno = EINVAL;
        return -1;
    }
    size_t n = 0;
    long long deadline = (long long)timeout_ms;
    (void)deadline;
    while (n + 1 < cap) {
        struct pollfd pfd = { .fd = fd, .events = POLLIN };
        int r = poll(&pfd, 1, timeout_ms);
        if (r <= 0) {
            errno = r == 0 ? ETIMEDOUT : errno;
            return -1;
        }
        char c = 0;
        ssize_t got = read(fd, &c, 1);
        if (got < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (got == 0) {
            errno = ECONNRESET;
            return -1;
        }
        buf[n++] = c;
        if (c == '\n') {
            buf[n] = '\0';
            return (int)n;
        }
    }
    errno = ENOBUFS;
    return -1;
}

int ipc_dbus_sasl_client(int fd, char *guid_out, size_t guid_cap)
{
    char line[256];
    char auth[320];
    int off = snprintf(auth, sizeof(auth), "AUTH EXTERNAL ");
    const char *digits = "0123456789abcdef";
    unsigned long uid = (unsigned long)getuid();
    char hexbuf[32];
    int h = 0;
    do {
        hexbuf[h++] = digits[uid & 0xf];
        uid >>= 4;
    } while (uid != 0 && h < 30);
    /* D-Bus EXTERNAL expects hex uid; reverse nibble order to normal hex. */
    for (int i = 0; i < h; ++i) {
        auth[off + (size_t)i] = hexbuf[h - 1 - i];
    }
    off += h;
    memcpy(auth + off, "\r\n", 3);

    if (write(fd, auth, strlen(auth)) < 0) return -1;
    if (ipc_dbus_read_line(fd, line, sizeof(line), 3000) < 0) return -1;
    if (strncmp(line, "OK ", 3) != 0) {
        errno = EACCES;
        return -1;
    }
    char *end = line + 3;
    while (*end == ' ' || *end == '\r' || *end == '\n') end++;
    size_t glen = strcspn(end, "\r\n");
    if (guid_out != NULL && guid_cap > glen) {
        memcpy(guid_out, end, glen);
        guid_out[glen] = '\0';
    }
    if (write(fd, "BEGIN\r\n", 7) != 7) return -1;
    return 0;
}

int ipc_dbus_sasl_server(int fd, const char *guid)
{
    char line[256];
    if (ipc_dbus_read_line(fd, line, sizeof(line), 3000) < 0) return -1;
    if (strncmp(line, "AUTH EXTERNAL ", 14) != 0) {
        if (write(fd, "REJECTED EXTERNAL\r\n", 19) < 0) return -1;
        errno = EACCES;
        return -1;
    }
    char *p = line + 14;
    char *e = p;
    while (*e && *e != '\r' && *e != '\n' && *e != ' ') e++;
    *e = '\0';
    if (*p == '\0') {
        errno = EACCES;
        return -1;
    }
    unsigned long claimed = 0;
    for (char *q = p; *q; ++q) {
        unsigned int d;
        if (*q >= '0' && *q <= '9') d = (unsigned)(*q - '0');
        else if (*q >= 'a' && *q <= 'f') d = (unsigned)(*q - 'a' + 10);
        else if (*q >= 'A' && *q <= 'F') d = (unsigned)(*q - 'A' + 10);
        else { errno = EINVAL; return -1; }
        claimed = (claimed << 4) | d;
    }
    if (claimed != (unsigned long)getuid()) {
        if (write(fd, "REJECTED EXTERNAL\r\n", 19) < 0) return -1;
        errno = EACCES;
        return -1;
    }
    char ok[128];
    int n = snprintf(ok, sizeof(ok), "OK %s\r\n",
                     guid != NULL ? guid : IPC_DBUS_GUID);
    if (write(fd, ok, (size_t)n) != n) return -1;
    if (ipc_dbus_read_line(fd, line, sizeof(line), 3000) < 0) return -1;
    if (strncmp(line, "BEGIN", 5) != 0) {
        errno = EPROTO;
        return -1;
    }
    return 0;
}

static size_t ipc_put_string_field(unsigned char *out, size_t cap, size_t pos,
                                   uint8_t code, char sig, const char *value)
{
    pos = ipc_align8(pos);
    if (pos + 8 > cap) return (size_t)-1;
    out[pos++] = code;
    out[pos++] = 1;       /* variant signature length */
    out[pos++] = (unsigned char)sig;
    pos = ipc_align4(pos);
    size_t len = strlen(value);
    if (pos + 4 + len + 1 > cap) return (size_t)-1;
    ipc_put_u32(out + pos, (uint32_t)len);
    pos += 4;
    memcpy(out + pos, value, len + 1);
    pos += len + 1;
    return pos;
}

static size_t ipc_put_u32_field(unsigned char *out, size_t cap, size_t pos,
                                uint8_t code, uint32_t value)
{
    pos = ipc_align8(pos);
    if (pos + 8 > cap) return (size_t)-1;
    out[pos++] = code;
    out[pos++] = 1;
    out[pos++] = 'u';
    pos = ipc_align4(pos);
    if (pos + 4 > cap) return (size_t)-1;
    ipc_put_u32(out + pos, value);
    pos += 4;
    return pos;
}

ssize_t ipc_dbus_message_encode(const ipc_dbus_msg *msg,
                                unsigned char *out, size_t cap)
{
    if (msg == NULL || out == NULL || cap < 16) {
        errno = EINVAL;
        return -1;
    }
    unsigned char fields[512];
    size_t flen = 0;
    memset(fields, 0, sizeof(fields));

    if (msg->path[0]) {
        flen = ipc_put_string_field(fields, sizeof(fields), flen,
                                    IPC_DBUS_HDR_PATH, 'o', msg->path);
        if (flen == (size_t)-1) { errno = ENOSPC; return -1; }
    }
    if (msg->interface[0]) {
        flen = ipc_put_string_field(fields, sizeof(fields), flen,
                                    IPC_DBUS_HDR_INTERFACE, 's', msg->interface);
        if (flen == (size_t)-1) { errno = ENOSPC; return -1; }
    }
    if (msg->member[0]) {
        flen = ipc_put_string_field(fields, sizeof(fields), flen,
                                    IPC_DBUS_HDR_MEMBER, 's', msg->member);
        if (flen == (size_t)-1) { errno = ENOSPC; return -1; }
    }
    if (msg->reply_serial != 0) {
        flen = ipc_put_u32_field(fields, sizeof(fields), flen,
                                 IPC_DBUS_HDR_REPLY_SERIAL, msg->reply_serial);
        if (flen == (size_t)-1) { errno = ENOSPC; return -1; }
    }

    unsigned char body[600];
    size_t blen = 0;
    if (msg->body_len > 0) {
        size_t p = ipc_align4(0);
        if (p + 4 + msg->body_len + 1 > sizeof(body)) { errno = ENOSPC; return -1; }
        ipc_put_u32(body + p, (uint32_t)msg->body_len);
        memcpy(body + p + 4, msg->body, msg->body_len);
        body[p + 4 + msg->body_len] = '\0';
        blen = p + 4 + msg->body_len + 1;
        blen = ipc_align8(blen);
    }

    size_t total = ipc_align8(16 + flen) + blen;
    if (total > cap) { errno = ENOSPC; return -1; }
    memset(out, 0, total);
    out[0] = 'l';
    out[1] = msg->type;
    out[2] = msg->flags;
    out[3] = 1;                       /* D-Bus protocol version */
    ipc_put_u32(out + 4, (uint32_t)msg->body_len);
    ipc_put_u32(out + 8, msg->serial);
    ipc_put_u32(out + 12, (uint32_t)flen);
    memcpy(out + 16, fields, flen);
    if (blen > 0) {
        memcpy(out + ipc_align8(16 + flen), body, blen);
    }
    return (ssize_t)total;
}

static int ipc_parse_string(const unsigned char *buf, size_t len, size_t *pos,
                            char *out, size_t out_cap)
{
    size_t p = ipc_align4(*pos);
    if (p + 4 > len) return -1;
    uint32_t slen = ipc_get_u32(buf + p);
    p += 4;
    if (p + (size_t)slen + 1 > len || (size_t)slen >= out_cap) return -1;
    memcpy(out, buf + p, slen);
    out[slen] = '\0';
    p += (size_t)slen + 1;
    *pos = p;
    return 0;
}

int ipc_dbus_message_decode(const unsigned char *buf, size_t len,
                            ipc_dbus_msg *out)
{
    if (buf == NULL || out == NULL || len < 16 || buf[0] != 'l' || buf[3] != 1) {
        errno = EINVAL;
        return -1;
    }
    memset(out, 0, sizeof(*out));
    out->type = buf[1];
    out->flags = buf[2];
    uint32_t body_len = ipc_get_u32(buf + 4);
    out->serial = ipc_get_u32(buf + 8);
    uint32_t flen = ipc_get_u32(buf + 12);
    if (16 + (size_t)flen > len) { errno = EBADMSG; return -1; }

    size_t pos = 16;
    size_t fend = 16 + flen;
    while (pos < fend) {
        pos = ipc_align8(pos);
        if (pos + 3 > fend) { errno = EBADMSG; return -1; }
        uint8_t code = buf[pos++];
        uint8_t siglen = buf[pos++];
        char sig = (char)buf[pos++];
        if (siglen != 1) { errno = EBADMSG; return -1; }
        if (sig == 's' || sig == 'o' || sig == 'g') {
            char tmp[128];
            if (ipc_parse_string(buf, fend, &pos, tmp, sizeof(tmp)) != 0) {
                errno = EBADMSG; return -1;
            }
            if (code == IPC_DBUS_HDR_PATH) snprintf(out->path, sizeof(out->path), "%s", tmp);
            else if (code == IPC_DBUS_HDR_INTERFACE) snprintf(out->interface, sizeof(out->interface), "%s", tmp);
            else if (code == IPC_DBUS_HDR_MEMBER) snprintf(out->member, sizeof(out->member), "%s", tmp);
        } else if (sig == 'u' || sig == 'i') {
            pos = ipc_align4(pos);
            if (pos + 4 > fend) { errno = EBADMSG; return -1; }
            uint32_t v = ipc_get_u32(buf + pos);
            pos += 4;
            if (code == IPC_DBUS_HDR_REPLY_SERIAL) out->reply_serial = v;
        } else {
            errno = EBADMSG;
            return -1;
        }
    }

    size_t body_off = ipc_align8(16 + flen);
    if (body_len > 0) {
        if (body_off + 4 > len) { errno = EBADMSG; return -1; }
        uint32_t slen = ipc_get_u32(buf + body_off);
        if (slen != body_len || body_off + 4 + (size_t)slen + 1 > len) {
            errno = EBADMSG; return -1;
        }
        if (slen >= sizeof(out->body)) { errno = EMSGSIZE; return -1; }
        memcpy(out->body, buf + body_off + 4, slen);
        out->body[slen] = '\0';
        out->body_len = slen;
    }
    return 0;
}

int ipc_dbus_binder_probe(void)
{
    struct stat st;
    return stat("/dev/binder", &st);
}

// WinHTTP starts a process-wide WebIO timer even for an idle upgraded connection.
// Use Schannel for TLS and the Windows WebSocket protocol component for framing.
// One receiver owns the connection. Other threads may send or interrupt under tx.
#pragma once
#define SECURITY_WIN32
#include <security.h>
#include <schannel.h>
#include <websocket.h>
#include <mstcpip.h>

typedef struct {
    SOCKET fd;
    CredHandle cred;
    CtxtHandle ctx;
    SecPkgContext_StreamSizes sizes;
    WEB_SOCKET_HANDLE web;
    BYTE wire[65536], plain[18432];
    DWORD used, pos, end;
} TvSocket;

static void tv_close(TvSocket *s) {
    if (!s) return;
    if (s->fd != INVALID_SOCKET) closesocket(s->fd);
    if (s->web) { WebSocketAbortHandle(s->web); WebSocketDeleteHandle(s->web); }
    if (SecIsValidHandle(&s->ctx)) DeleteSecurityContext(&s->ctx);
    if (SecIsValidHandle(&s->cred)) FreeCredentialsHandle(&s->cred);
    SecureZeroMemory(s, sizeof *s);
    free(s);
}

static int tv_connect(SOCKET fd, const wchar_t *ip, USHORT port) {
    SOCKADDR_IN a = { .sin_family = AF_INET, .sin_port = htons(port) };
    u_long async = 1;
    if (InetPtonW(AF_INET, ip, &a.sin_addr) != 1 || ioctlsocket(fd, FIONBIO, &async)) return 0;
    if (connect(fd, (SOCKADDR *)&a, sizeof a)) {
        WSAPOLLFD p = { fd, POLLWRNORM, 0 };
        int err = 0, len = sizeof err;
        if (WSAGetLastError() != WSAEWOULDBLOCK || WSAPoll(&p, 1, 3000) != 1 ||
            !(p.revents & POLLWRNORM) || getsockopt(fd, SOL_SOCKET, SO_ERROR, (char *)&err, &len) || err) return 0;
    }
    async = 0;
    DWORD r = 8000, w = 5000, bytes;
    // Detect lost peers in the TCP stack without waking a user-mode worker.
    struct tcp_keepalive ka = { 1, 60000, 5000 };
    WSAIoctl(fd, SIO_KEEPALIVE_VALS, &ka, sizeof ka, NULL, 0, &bytes, NULL, NULL);
    return !ioctlsocket(fd, FIONBIO, &async) &&
        !setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (char *)&r, sizeof r) &&
        !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (char *)&w, sizeof w);
}

static int tv_write_all(SOCKET fd, const BYTE *p, DWORD len) {
    while (len) {
        int n = send(fd, (const char *)p, (int)len, 0);
        if (n <= 0) return 0;
        p += n; len -= n;
    }
    return 1;
}

static int tv_more(TvSocket *s) {
    int n = recv(s->fd, (char *)s->wire + s->used, (int)(sizeof s->wire - s->used), 0);
    if (n <= 0) return 0;
    s->used += n; return 1;
}

static void tv_retain(TvSocket *s, DWORD extra) {
    if (extra) memmove(s->wire, s->wire + s->used - extra, extra);
    s->used = extra;
}

// The caller must match this certificate against the pairing pin before sending any HTTP data.
static TvSocket *tv_tls(const wchar_t *ip, USHORT port, wchar_t fingerprint[65]) {
    TvSocket *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    SecInvalidateHandle(&s->cred); SecInvalidateHandle(&s->ctx);
    s->fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    SCHANNEL_CRED sc = { .dwVersion = SCHANNEL_CRED_VERSION,
        .dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO };
    TimeStamp expiry;
    if (s->fd == INVALID_SOCKET || !tv_connect(s->fd, ip, port) ||
        AcquireCredentialsHandleW(NULL, UNISP_NAME_W, SECPKG_CRED_OUTBOUND, NULL, &sc, NULL, NULL,
                                  &s->cred, &expiry) != SEC_E_OK) goto fail;
    DWORD flags = ISC_REQ_CONFIDENTIALITY | ISC_REQ_STREAM | ISC_REQ_ALLOCATE_MEMORY |
                  ISC_REQ_REPLAY_DETECT | ISC_REQ_SEQUENCE_DETECT, attrs;
    for (int first = 1;; first = 0) {
        SecBuffer input[] = { { s->used, SECBUFFER_TOKEN, s->wire }, {0} }, output = { 0, SECBUFFER_TOKEN, NULL };
        SecBufferDesc in = { SECBUFFER_VERSION, 2, input }, out = { SECBUFFER_VERSION, 1, &output };
        SECURITY_STATUS status = InitializeSecurityContextW(&s->cred, first ? NULL : &s->ctx, (wchar_t *)ip,
            flags, 0, SECURITY_NATIVE_DREP, first ? NULL : &in, 0, &s->ctx, &out, &attrs, &expiry);
        int sent = !output.cbBuffer || tv_write_all(s->fd, output.pvBuffer, output.cbBuffer);
        if (output.pvBuffer) FreeContextBuffer(output.pvBuffer);
        if (!sent) goto fail;
        if (status == SEC_E_INCOMPLETE_MESSAGE) { if (!tv_more(s)) goto fail; continue; }
        if (status != SEC_E_OK && status != SEC_I_CONTINUE_NEEDED) goto fail;
        tv_retain(s, input[1].BufferType == SECBUFFER_EXTRA ? input[1].cbBuffer : 0);
        if (status == SEC_E_OK) break;
        if (!s->used && !tv_more(s)) goto fail;
    }
    PCCERT_CONTEXT cert = NULL;
    if (!(attrs & ISC_RET_CONFIDENTIALITY) ||
        QueryContextAttributesW(&s->ctx, SECPKG_ATTR_STREAM_SIZES, &s->sizes) != SEC_E_OK ||
        QueryContextAttributesW(&s->ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &cert) != SEC_E_OK || !cert) goto fail;
    BYTE hash[32]; DWORD len = sizeof hash;
    int ok = CryptHashCertificate2(L"SHA256", 0, NULL, cert->pbCertEncoded, cert->cbCertEncoded, hash, &len) && len == 32;
    CertFreeCertificateContext(cert);
    if (!ok) goto fail;
    hex(hash, len, fingerprint);
    return s;
fail:
    tv_close(s); return NULL;
}

static int tv_write(TvSocket *s, const BYTE *p, ULONG len) {
    BYTE record[18432];
    DWORD h = s->sizes.cbHeader, t = s->sizes.cbTrailer;
    while (len) {
        DWORD n = len < s->sizes.cbMaximumMessage ? len : s->sizes.cbMaximumMessage;
        if (!n || h + n + t > sizeof record) return 0;
        memcpy(record + h, p, n);
        SecBuffer b[] = { {h, SECBUFFER_STREAM_HEADER, record}, {n, SECBUFFER_DATA, record+h},
                          {t, SECBUFFER_STREAM_TRAILER, record+h+n}, {0} };
        SecBufferDesc d = { SECBUFFER_VERSION, 4, b };
        if (EncryptMessage(&s->ctx, 0, &d, 0) != SEC_E_OK ||
            !tv_write_all(s->fd, record, b[0].cbBuffer + b[1].cbBuffer + b[2].cbBuffer)) return 0;
        len -= n; p += n;
    }
    return 1;
}

static ULONG tv_read(TvSocket *s, BYTE *dst, ULONG cap) {
    while (s->pos == s->end) {
        if (!s->used && !tv_more(s)) return 0;
        SecBuffer b[4] = { {s->used, SECBUFFER_DATA, s->wire} };
        SecBufferDesc d = { SECBUFFER_VERSION, 4, b };
        SECURITY_STATUS status = DecryptMessage(&s->ctx, &d, 0, NULL);
        if (status == SEC_E_INCOMPLETE_MESSAGE) { if (!tv_more(s)) return 0; continue; }
        if (status != SEC_E_OK) return 0;
        DWORD extra = 0;
        for (int i = 1; i < 4; i++) {
            if (b[i].BufferType == SECBUFFER_EXTRA) extra = b[i].cbBuffer;
            if (b[i].BufferType == SECBUFFER_DATA && b[i].cbBuffer) {
                if (b[i].cbBuffer > sizeof s->plain) return 0;
                memcpy(s->plain, b[i].pvBuffer, b[i].cbBuffer);
                s->pos = 0; s->end = b[i].cbBuffer;
            }
        }
        tv_retain(s, extra);
    }
    ULONG n = cap < s->end - s->pos ? cap : s->end - s->pos;
    memcpy(dst, s->plain + s->pos, n); s->pos += n;
    return n;
}

static int tv_upgrade(TvSocket *s, const wchar_t *ip, USHORT port, const char *path) {
    if (*path != '/') return 0;
    for (const unsigned char *p = (const unsigned char *)path; *p; p++) if (*p <= 32 || *p >= 127) return 0;
    char host[48], buf[8192];
    int hn = snprintf(host, sizeof host, "%ls:%u", ip, port);
    if (hn <= 0 || hn >= sizeof host) return 0;
    WEB_SOCKET_HTTP_HEADER h = { "Host", 4, host, (ULONG)hn }, *more;
    ULONG count;
    if (FAILED(WebSocketCreateClientHandle(NULL, 0, &s->web)) ||
        FAILED(WebSocketBeginClientHandshake(s->web, NULL, 0, NULL, 0, &h, 1, &more, &count))) return 0;
    int n = snprintf(buf, sizeof buf, "GET %s HTTP/1.1\r\nHost: %s\r\n", path, host);
    for (ULONG i = 0; i < count; i++) {
        if (n < 0 || n >= sizeof buf) return 0;
        int m = snprintf(buf+n, sizeof buf-n, "%.*s: %.*s\r\n", (int)more[i].ulNameLength, more[i].pcName,
                         (int)more[i].ulValueLength, more[i].pcValue);
        if (m < 0) return 0;
        n += m;
    }
    if (n < 0 || n > sizeof buf-2) return 0;
    memcpy(buf+n, "\r\n", 2);
    if (!tv_write(s, (BYTE *)buf, n+2)) return 0;
    // Read only the upgrade response. The first frame may share its TLS record.
    for (n = 0; n < sizeof buf-1;) {
        if (!tv_read(s, (BYTE *)buf+n, 1) || !buf[n]) return 0;
        if (++n >= 4 && !memcmp(buf+n-4, "\r\n\r\n", 4)) break;
    }
    buf[n] = 0;
    if (strncmp(buf, "HTTP/1.1 101 ", 13) || !strstr(buf, "\r\n\r\n")) return 0;
    WEB_SOCKET_HTTP_HEADER headers[48];
    count = 0;
    for (char *line = strstr(buf, "\r\n")+2; *line != '\r';) {
        char *next = strstr(line, "\r\n");
        if (!next || count == _countof(headers)) return 0;
        *next = 0;
        char *value = strchr(line, ':');
        if (!value || value == line) return 0;
        *value++ = 0;
        while (*value == ' ' || *value == '\t') value++;
        headers[count++] = (WEB_SOCKET_HTTP_HEADER){ line, (ULONG)strlen(line), value, (ULONG)strlen(value) };
        line = next+2;
    }
    DWORD forever = 0;
    return SUCCEEDED(WebSocketEndClientHandshake(s->web, headers, count, NULL, NULL, NULL)) &&
        !setsockopt(s->fd, SOL_SOCKET, SO_RCVTIMEO, (char *)&forever, sizeof forever);
}

// Drain one operation. The receiver releases tx only around the blocking read.
// This lets a command (or shutdown) through while the TV has nothing to report.
static int tv_actions(TvSocket *s, char *message, size_t cap) {
    WEB_SOCKET_ACTION_QUEUE q = message ? WEB_SOCKET_ALL_ACTION_QUEUE : WEB_SOCKET_SEND_ACTION_QUEUE;
    size_t used = 0;
    for (;;) {
        WEB_SOCKET_BUFFER b[2]; ULONG count = 2, bytes = 0;
        WEB_SOCKET_ACTION a; WEB_SOCKET_BUFFER_TYPE type; void *ctx;
        if (FAILED(WebSocketGetAction(s->web, q, b, &count, &a, &type, NULL, &ctx)) || a == WEB_SOCKET_NO_ACTION) return 0;
        int ok = 1, done = 0, more = 0;
        switch (a) {
        case WEB_SOCKET_SEND_TO_NETWORK_ACTION:
            for (ULONG i = 0; i < count; i++) {
                if (!tv_write(s, b[i].Data.pbBuffer, b[i].Data.ulBufferLength)) { ok = 0; break; }
                bytes += b[i].Data.ulBufferLength;
            }
            break;
        case WEB_SOCKET_INDICATE_SEND_COMPLETE_ACTION:
            done = !message;
            break;
        case WEB_SOCKET_RECEIVE_FROM_NETWORK_ACTION:
            LeaveCriticalSection(&tx);
            bytes = tv_read(s, b[0].Data.pbBuffer, b[0].Data.ulBufferLength);
            EnterCriticalSection(&tx);
            ok = bytes != 0;
            break;
        case WEB_SOCKET_INDICATE_RECEIVE_COMPLETE_ACTION:
            if (type == WEB_SOCKET_PING_PONG_BUFFER_TYPE || type == WEB_SOCKET_UNSOLICITED_PONG_BUFFER_TYPE) more = 1;
            else if (type == WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || type == WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) {
                size_t n = b[0].Data.ulBufferLength;
                if (!message || n >= cap-used) { ok = 0; break; }
                if (n) memcpy(message+used, b[0].Data.pbBuffer, n);
                used += n; message[used] = 0;
                done = type == WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
                more = !done;
            } else ok = 0;
            break;
        default: ok = 0; break;
        }
        WebSocketCompleteAction(s->web, ctx, bytes);
        if (!ok || (more && FAILED(WebSocketReceive(s->web, NULL, NULL)))) return 0;
        if (done) return 1;
    }
}

static void tv_interrupt(TvSocket *s) {
    shutdown(s->fd, SD_BOTH);
    CancelIoEx((HANDLE)s->fd, NULL);
}

static int tv_send(TvSocket *s, const char *text) {
    WEB_SOCKET_BUFFER b = { .Data = { (BYTE *)text, (ULONG)strlen(text) } };
    if (SUCCEEDED(WebSocketSend(s->web, WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, &b, NULL)) && tv_actions(s, NULL, 0)) return 1;
    tv_interrupt(s); return 0;
}

static int tv_receive(TvSocket *s, char *message, size_t cap) {
    EnterCriticalSection(&tx);
    int ok = SUCCEEDED(WebSocketReceive(s->web, NULL, NULL)) && tv_actions(s, message, cap);
    LeaveCriticalSection(&tx);
    return ok;
}

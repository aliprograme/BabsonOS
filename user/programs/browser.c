#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/error.h"
#include "mbedtls/net_sockets.h"

// Basic Color definitions (0xAARRGGBB)
#define COLOR_BLACK       0xFF000000
#define COLOR_WHITE       0xFFFFFFFF
#define COLOR_GREEN       0xFF00FF00
#define COLOR_SKY_BLUE    0xFF87CEEB
#define COLOR_DEEP_BLUE   0xFF00008B

/* mbedTLS glue declarations */
int babson_net_recv(void *ctx, unsigned char *buf, size_t len);
int babson_net_send(void *ctx, const unsigned char *buf, size_t len);
int babson_entropy_poll(void *data, unsigned char *output, size_t len, size_t *olen);

struct parsed_url
{
    char host[64];
    char path[128];
    char query[128];
    unsigned short port;
    int is_ip;
    int is_https;
};

struct tls_conn
{
    mbedtls_ssl_context      ssl;
    mbedtls_ssl_config       conf;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_entropy_context  entropy;
    int fd;
};

static int is_ip_address(const char *str)
{
    int dots = 0, digits = 0, seg_val = 0;
    while (*str) {
        if (*str >= '0' && *str <= '9') {
            seg_val = seg_val * 10 + (*str - '0');
            if (seg_val > 255) return 0;
            digits++;
        } else if (*str == '.') {
            if (digits == 0 || digits > 3) return 0;
            dots++; digits = 0; seg_val = 0;
        } else return 0;
        str++;
    }
    return (dots == 3 && digits > 0 && digits <= 3);
}

static unsigned int parse_ip(const char *str)
{
    unsigned int ip = 0;
    int octet = 0, shift = 24;
    while (*str) {
        if (*str >= '0' && *str <= '9') {
            octet = octet * 10 + (*str - '0');
        } else if (*str == '.') {
            ip |= (octet << shift);
            octet = 0; shift -= 8;
        }
        str++;
    }
    ip |= octet;
    return ip;
}

static int parse_url(const char *url, struct parsed_url *out)
{
    memset(out, 0, sizeof(*out));
    out->port = 80;

    const char *p = url;
    if (strncmp(p, "http://", 7) == 0) {
        p += 7;
    } else if (strncmp(p, "https://", 8) == 0) {
        p += 8;
        out->port = 443;
        out->is_https = 1;
    }

    int i = 0;
    while (*p && *p != '/' && *p != '?' && *p != ':' && i < 63)
        out->host[i++] = *p++;
    out->host[i] = '\0';

    if (!out->host[0]) {
        return -1;
    }

    out->is_ip = is_ip_address(out->host);

    if (*p == ':') {
        p++;
        out->port = 0;
        while (*p >= '0' && *p <= '9')
            out->port = out->port * 10 + (*p++ - '0');
    }

    i = 0;
    if (*p == '/') {
        p++;
        while (*p && *p != '?' && i < 127)
            out->path[i++] = *p++;
    }
    out->path[i] = '\0';

    if (*p == '?') {
        p++;
        i = 0;
        while (*p && i < 127)
            out->query[i++] = *p++;
        out->query[i] = '\0';
    }

    return 0;
}

static int init_tls_connection(struct tls_conn *tls, int fd, const char *hostname)
{
    int ret;
    tls->fd = fd;

    mbedtls_ssl_init(&tls->ssl);
    mbedtls_ssl_config_init(&tls->conf);
    mbedtls_ctr_drbg_init(&tls->ctr_drbg);
    mbedtls_entropy_init(&tls->entropy);

    if ((ret = mbedtls_entropy_add_source(&tls->entropy, babson_entropy_poll, NULL,
                                          32, MBEDTLS_ENTROPY_SOURCE_STRONG)) != 0) {
        return -1;
    }

    const unsigned char *pers     = (const unsigned char *)(hostname ? hostname : "browser");
    size_t               pers_len = hostname ? strlen(hostname) : 7;

    if ((ret = mbedtls_ctr_drbg_seed(&tls->ctr_drbg, mbedtls_entropy_func,
                                     &tls->entropy, pers, pers_len)) != 0) {
        return -1;
    }

    if ((ret = mbedtls_ssl_config_defaults(&tls->conf,
                                           MBEDTLS_SSL_IS_CLIENT,
                                           MBEDTLS_SSL_TRANSPORT_STREAM,
                                           MBEDTLS_SSL_PRESET_DEFAULT)) != 0) {
        return -1;
    }

    mbedtls_ssl_conf_authmode(&tls->conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&tls->conf, mbedtls_ctr_drbg_random, &tls->ctr_drbg);

    if ((ret = mbedtls_ssl_setup(&tls->ssl, &tls->conf)) != 0) {
        return -1;
    }

    if ((ret = mbedtls_ssl_set_hostname(&tls->ssl, hostname)) != 0) {
        return -1;
    }

    mbedtls_ssl_set_bio(&tls->ssl, &tls->fd, babson_net_send, babson_net_recv, NULL);

    while ((ret = mbedtls_ssl_handshake(&tls->ssl)) != 0) {
        if (ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE) {
            return -1;
        }
        sys_yield();
    }

    return 0;
}

static void free_tls_connection(struct tls_conn *tls)
{
    mbedtls_ssl_close_notify(&tls->ssl);
    mbedtls_ssl_free(&tls->ssl);
    mbedtls_ssl_config_free(&tls->conf);
    mbedtls_ctr_drbg_free(&tls->ctr_drbg);
    mbedtls_entropy_free(&tls->entropy);
}

static int browser_send(int fd, struct tls_conn *tls, const void *buf, int len)
{
    if (tls) {
        int ret = mbedtls_ssl_write(&tls->ssl, buf, len);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            return 0;
        if (ret < 0) return -1;
        return ret;
    }
    return sys_send(fd, buf, (uint16_t)len);
}

static int browser_recv(int fd, struct tls_conn *tls, void *buf, int len)
{
    if (tls) {
        int ret = mbedtls_ssl_read(&tls->ssl, buf, len);
        if (ret == MBEDTLS_ERR_SSL_WANT_READ || ret == MBEDTLS_ERR_SSL_WANT_WRITE)
            return 0;
        if (ret == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || ret == 0)
            return -2;
        if (ret < 0)
            return -1;
        return ret;
    }

    int ret = sys_recv(fd, buf, (uint16_t)len);
    if (ret < 0)  return -1;
    if (ret == 0) return -2;
    return ret;
}

void draw_browser_frame(const char* url) {
    int sw = 800, sh = 600;
    // Wallpaper background
    sys_gfx_gradient(0, 0, sw, sh, COLOR_SKY_BLUE, COLOR_DEEP_BLUE);
    
    // Main Browser Window
    sys_gfx_rect_rounded(40, 40, 720, 500, 12, 0xFFF5F5F5);
    
    // Address Bar Area
    sys_gfx_rect_rounded(40, 40, 720, 40, 12, 0xFFE0E0E0);
    sys_gfx_rect(40, 60, 720, 20, 0xFFE0E0E0, 1); // Square bottom of header
    
    // URL Box
    sys_gfx_rect_rounded(100, 50, 580, 20, 4, COLOR_WHITE);
    sys_gfx_text(110, 52, url, COLOR_BLACK);
    sys_gfx_text(50, 52, "< > R", COLOR_DARK_GREY);
}

void render_html_content(const char* html) {
    int x = 60;
    int y = 100;
    int line_height = 18;
    int max_y = 520;
    
    char line[128];
    int lp = 0;
    int in_tag = 0;

    for (int i = 0; html[i] && y < max_y; i++) {
        if (html[i] == '<') {
            in_tag = 1;
            continue;
        }
        if (html[i] == '>') {
            in_tag = 0;
            continue;
        }
        
        if (!in_tag) {
            if (html[i] == '\n' || lp >= 80) {
                line[lp] = '\0';
                sys_gfx_text(x, y, line, COLOR_BLACK);
                y += line_height;
                lp = 0;
            } else if (html[i] >= 32) {
                line[lp++] = html[i];
            }
        }
    }
    // Final line
    if (lp > 0 && y < max_y) {
        line[lp] = '\0';
        sys_gfx_text(x, y, line, COLOR_BLACK);
    }
}

int main(int argc, char **argv)
{
    const char *url_str = (argc > 1) ? argv[1] : "http://example.com";
    struct parsed_url url;
    unsigned int ip  = 0;
    struct tls_conn tls_ctx;
    struct tls_conn *tls = NULL;

    if (parse_url(url_str, &url) < 0) {
        sys_print("Browser: Invalid URL\n");
        return 1;
    }
 
    sys_clear();
    sys_print("Browser: Resolving ");
    sys_print(url.host);
    sys_print("...\n");
 
    if (url.is_ip) {
        ip = parse_ip(url.host);
    } else {
        if (sys_dns_resolve(url.host, &ip) < 0) {
            sys_print("Browser: DNS resolution failed\n");
            sys_exit();
        }
    }
 
    draw_browser_frame(url_str);
    sys_gfx_text(60, 100, "Connecting to host...", COLOR_BLACK);
 
    int fd = sys_socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { sys_exit(); }
 
    if (sys_connect(fd, ip, url.port) < 0) {
        sys_gfx_text(60, 120, "Connection failed!", 0xFFFF0000);
        sys_exit();
    }
 
    if (url.is_https) {
        sys_gfx_text(60, 120, "Initializing TLS...", COLOR_BLACK);
        if (init_tls_connection(&tls_ctx, fd, url.host) < 0) {
            sys_gfx_text(60, 140, "TLS handshake failed!", 0xFFFF0000);
            sys_close(fd);
            sys_exit();
        }
        tls = &tls_ctx;
    }

    char req[512];
    int pos = 0;
    pos = sprintf(req, "GET /%s%s%s HTTP/1.0\r\nHost: %s", 
                  url.path, url.query[0] ? "?" : "", url.query, url.host);
    
    if (url.is_https && url.port != 443) {
        pos += sprintf(req + pos, ":%d", url.port);
    } else if (!url.is_https && url.port != 80) {
        pos += sprintf(req + pos, ":%d", url.port);
    }
    
    strcat(req, "\r\nConnection: close\r\n\r\n");
    browser_send(fd, tls, req, strlen(req));
 
    // Clear the "Connecting" text
    sys_gfx_rect(60, 100, 680, 400, 0xFFF5F5F5, 1);

    int max_resp = 16384;
    char *total_resp = malloc(max_resp);
    if (!total_resp) {
        sys_gfx_text(60, 120, "Memory allocation failed!", 0xFFFF0000);
        if (tls) free_tls_connection(tls);
        sys_close(fd);
        sys_exit();
    }

    int total_len = 0;
    char buf[512];
    int n;

    while (1) {
        n = browser_recv(fd, tls, buf, sizeof(buf) - 1);
        if (n < 0) break;
        if (n == 0) { sys_yield(); continue; }

        if (total_len + n < max_resp - 1) {
            memcpy(total_resp + total_len, buf, n);
            total_len += n;
        } else {
            break; // Buffer full
        }
    }
    total_resp[total_len] = '\0';
    
    if (tls) free_tls_connection(tls);
    sys_close(fd);

    // Render the response
    render_html_content(total_resp);
    free(total_resp);

    sys_gfx_text(40, 560, "Press any key to exit browser", COLOR_WHITE);
    
    while (!sys_kbhit()) {
        sys_yield();
    }
    
    char c;
    sys_read(0, &c, 1);
    sys_clear();
    return 0;
}

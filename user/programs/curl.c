/* curl.c - Enhanced HTTP client for BabsonOS
 * Features: pretty HTML, download progress, file type detection,
 *           resume support, better error handling
 */

#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"

#define MAX_HEADERS     8
#define MAX_REDIRECTS   5
#define BUF_SIZE        512
#define PROGRESS_WIDTH  40

#define METHOD_GET     0
#define METHOD_POST    1
#define METHOD_PUT     2
#define METHOD_DELETE  3
#define METHOD_HEAD    4

static const char *method_names[] = {
    "GET", "POST", "PUT", "DELETE", "HEAD"
};

/* HTML tag states for pretty printing */
#define HTML_NORMAL     0
#define HTML_IN_TAG     1
#define HTML_IN_SCRIPT  2

struct parsed_url {
    char host[64];
    char path[128];
    char query[128];
    unsigned short port;
    int is_ip;
};

struct curl_opts {
    int method;
    int silent;
    int verbose;
    int follow_redirects;
    int show_progress;
    int pretty_html;
    int resume;
    int resume_from;
    char *data;
    int data_len;
    char *outfile;
    char *user_agent;
    char *headers[MAX_HEADERS];
    int header_count;
};

struct http_response {
    int status_code;
    char status_text[64];
    char content_type[64];
    char location[256];
    int content_length;
    int is_chunked;
    char server[64];
    char last_modified[64];
};

/* ============================================================================
 * HELPERS
 * ============================================================================ */

static int _strncasecmp(const char *s1, const char *s2, int n)
{
    while (n > 0 && *s1 && *s2) {
        char c1 = *s1, c2 = *s2;
        if (c1 >= 'A' && c1 <= 'Z') c1 = c1 - 'A' + 'a';
        if (c2 >= 'A' && c2 <= 'Z') c2 = c2 - 'A' + 'a';
        if (c1 != c2)
            return (unsigned char)c1 - (unsigned char)c2;
        s1++; s2++; n--;
    }
    if (n == 0) return 0;
    return (unsigned char)*s1 - (unsigned char)*s2;
}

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

static void print_usage(void)
{
    sys_print("Usage: curl [options] <URL>\n");
    sys_print("\nOptions:\n");
    sys_print("  -X <method>     HTTP method (GET, POST, PUT, DELETE, HEAD)\n");
    sys_print("  -H <header>     Add custom header (repeatable)\n");
    sys_print("  -d <data>       POST/PUT data body\n");
    sys_print("  -o <file>       Save response to file\n");
    sys_print("  -O              Save with remote filename\n");
    sys_print("  -s              Silent mode (no progress)\n");
    sys_print("  -v              Verbose mode\n");
    sys_print("  -L              Follow redirects\n");
    sys_print("  -I              Fetch headers only (HEAD request)\n");
    sys_print("  -p              Pretty-print HTML to terminal\n");
    sys_print("  -#              Show download progress bar\n");
    sys_print("  -C <bytes>      Resume download from offset\n");
    sys_print("  -A <agent>      Custom User-Agent string\n");
    sys_print("  -h              Show this help\n");
    sys_print("\nExamples:\n");
    sys_print("  curl http://example.com\n");
    sys_print("  curl -o file.html http://example.com\n");
    sys_print("  curl -O http://example.com/image.png\n");
    sys_print("  curl -p http://example.com           (pretty HTML)\n");
    sys_print("  curl -# -o big.zip http://site.com/file.zip\n");
    sys_print("  curl -X POST -d \"name=value\" http://api.example.com\n");
}

/* ============================================================================
 * URL PARSING
 * ============================================================================ */

static int parse_url(const char *url, struct parsed_url *out)
{
    memset(out, 0, sizeof(*out));
    out->port = 80;
    
    const char *p = url;
    if (strncmp(p, "http://", 7) == 0) {
        p += 7;
    } else if (strncmp(p, "https://", 8) == 0) {
        p += 8; out->port = 443;
        sys_print("curl: HTTPS not supported\n");
        return -1;
    }
    
    int i = 0;
    while (*p && *p != '/' && *p != '?' && *p != ':' && i < 63) {
        out->host[i++] = *p++;
    }
    out->host[i] = '\0';
    
    if (!out->host[0]) {
        sys_print("curl: no host in URL\n");
        return -1;
    }
    
    out->is_ip = is_ip_address(out->host);
    
    if (*p == ':') {
        p++; out->port = 0;
        while (*p >= '0' && *p <= '9')
            out->port = out->port * 10 + (*p++ - '0');
    }
    
    i = 0;
    if (*p == '/') {
        p++;
        while (*p && *p != '?' && i < 127) out->path[i++] = *p++;
    }
    out->path[i] = '\0';
    
    if (*p == '?') {
        p++; i = 0;
        while (*p && i < 127) out->query[i++] = *p++;
        out->query[i] = '\0';
    }
    
    return 0;
}

/* Extract filename from URL path for -O option */
static void extract_filename(const char *path, char *out, int outlen)
{
    const char *last_slash = strrchr(path, '/');
    if (last_slash && last_slash[1]) {
        strncpy(out, last_slash + 1, outlen - 1);
        out[outlen - 1] = '\0';
    } else {
        strcpy(out, "index.html");
    }
}

static void build_path(const struct parsed_url *url, char *out, int outlen)
{
    out[0] = '/'; int pos = 1;
    int plen = strlen(url->path);
    if (plen > outlen - 2) plen = outlen - 2;
    if (plen > 0) {
        memcpy(out + pos, url->path, (uint32_t)plen);
        pos += plen;
    }
    if (url->query[0]) {
        if (pos < outlen - 1) {
            out[pos++] = '?';
            int qlen = strlen(url->query);
            if (qlen > outlen - pos - 1) qlen = outlen - pos - 1;
            memcpy(out + pos, url->query, (uint32_t)qlen);
            pos += qlen;
        }
    }
    out[pos] = '\0';
}

static int buf_append(char *buf, int pos, int max, const char *str)
{
    int len = strlen(str);
    if (pos + len >= max) len = max - pos - 1;
    if (len > 0) {
        memcpy(buf + pos, str, (uint32_t)len);
        pos += len;
    }
    buf[pos] = '\0';
    return pos;
}

static int buf_append_int(char *buf, int pos, int max, int val)
{
    char tmp[16];
    itoa(val, tmp, 10);
    return buf_append(buf, pos, max, tmp);
}

/* ============================================================================
 * REQUEST BUILDING
 * ============================================================================ */

static int send_http_request(int fd, const struct parsed_url *url, const struct curl_opts *opts)
{
    int req_size = 4096;
    char *req = (char *)sys_sbrk(req_size);
    if (!req) {
        sys_print("curl: out of memory\n");
        return -1;
    }
    
    int pos = 0;
    char path[256];
    build_path(url, path, sizeof(path));
    
    /* Request line */
    pos = buf_append(req, pos, req_size, method_names[opts->method]);
    pos = buf_append(req, pos, req_size, " ");
    pos = buf_append(req, pos, req_size, path);
    pos = buf_append(req, pos, req_size, " HTTP/1.0\r\n");
    
    /* Host */
    pos = buf_append(req, pos, req_size, "Host: ");
    pos = buf_append(req, pos, req_size, url->host);
    if (url->port != 80) {
        pos = buf_append(req, pos, req_size, ":");
        pos = buf_append_int(req, pos, req_size, url->port);
    }
    pos = buf_append(req, pos, req_size, "\r\n");
    
    /* User-Agent */
    pos = buf_append(req, pos, req_size, "User-Agent: ");
    pos = buf_append(req, pos, req_size, opts->user_agent ? opts->user_agent : "BabsonOS-curl/2.0");
    pos = buf_append(req, pos, req_size, "\r\n");
    
    /* Accept */
    pos = buf_append(req, pos, req_size, "Accept: */*\r\n");
    
    /* Connection */
    pos = buf_append(req, pos, req_size, "Connection: close\r\n");
    
    /* Range header for resume */
    if (opts->resume && opts->resume_from > 0) {
        pos = buf_append(req, pos, req_size, "Range: bytes=");
        pos = buf_append_int(req, pos, req_size, opts->resume_from);
        pos = buf_append(req, pos, req_size, "-\r\n");
    }
    
    /* Content-Length */
    if (opts->data && opts->data_len > 0) {
        pos = buf_append(req, pos, req_size, "Content-Length: ");
        pos = buf_append_int(req, pos, req_size, opts->data_len);
        pos = buf_append(req, pos, req_size, "\r\n");
    }
    
    /* Custom headers */
    for (int i = 0; i < opts->header_count; i++) {
        pos = buf_append(req, pos, req_size, opts->headers[i]);
        pos = buf_append(req, pos, req_size, "\r\n");
    }
    
    pos = buf_append(req, pos, req_size, "\r\n");
    
    /* Body */
    if (opts->data && opts->data_len > 0) {
        if (pos + opts->data_len < req_size - 1) {
            memcpy(req + pos, opts->data, (uint32_t)opts->data_len);
            pos += opts->data_len;
            req[pos] = '\0';
        }
    }
    
    /* Send */
    int total = 0;
    while (total < pos) {
        int n = sys_send(fd, req + total, pos - total);
        if (n < 0) {
            sys_print("curl: send failed\n");
            sys_sbrk(-req_size);
            return -1;
        }
        total += n;
    }
    
    sys_sbrk(-req_size);
    return 0;
}

/* ============================================================================
 * RESPONSE PARSING
 * ============================================================================ */

static int parse_headers(int fd, struct http_response *resp)
{
    memset(resp, 0, sizeof(*resp));
    resp->content_length = -1;
    
    char line[256];
    int line_pos = 0;
    int first_line = 1;
    char c;
    int n;
    
    while ((n = sys_recv(fd, &c, 1)) > 0) {
        if (line_pos < 255) line[line_pos++] = c;
        
        if (line_pos >= 2 && line[line_pos-2] == '\r' && line[line_pos-1] == '\n') {
            line[line_pos] = '\0';
            
            if (line_pos == 2) break;
            
            if (first_line) {
                char *code = strchr(line, ' ');
                if (code) resp->status_code = atoi(code + 1);
                char *text = strchr(code ? code + 1 : line, ' ');
                if (text) {
                    text++;
                    int j = 0;
                    while (*text && *text != '\r' && j < 63)
                        resp->status_text[j++] = *text++;
                    resp->status_text[j] = '\0';
                }
                first_line = 0;
            } else {
                if (_strncasecmp(line, "Content-Length:", 15) == 0) {
                    resp->content_length = atoi(line + 15);
                } else if (_strncasecmp(line, "Content-Type:", 13) == 0) {
                    char *t = line + 13;
                    while (*t == ' ') t++;
                    int j = 0;
                    while (*t && *t != '\r' && *t != ';' && j < 63)
                        resp->content_type[j++] = *t++;
                    resp->content_type[j] = '\0';
                } else if (_strncasecmp(line, "Location:", 9) == 0) {
                    char *loc = line + 9;
                    while (*loc == ' ') loc++;
                    int j = 0;
                    while (*loc && *loc != '\r' && j < 255)
                        resp->location[j++] = *loc++;
                    resp->location[j] = '\0';
                } else if (_strncasecmp(line, "Server:", 7) == 0) {
                    char *s = line + 7;
                    while (*s == ' ') s++;
                    int j = 0;
                    while (*s && *s != '\r' && j < 63)
                        resp->server[j++] = *s++;
                    resp->server[j] = '\0';
                } else if (_strncasecmp(line, "Last-Modified:", 14) == 0) {
                    char *m = line + 14;
                    while (*m == ' ') m++;
                    int j = 0;
                    while (*m && *m != '\r' && j < 63)
                        resp->last_modified[j++] = *m++;
                    resp->last_modified[j] = '\0';
                }
            }
            line_pos = 0;
        }
    }
    
    return first_line ? -1 : 0;
}

/* ============================================================================
 * PRETTY HTML PRINTING
 * ============================================================================ */

/* Simple HTML entity decoder */
static int decode_entity(const char *src, char *dst)
{
    if (strncmp(src, "&lt;", 4) == 0) { *dst = '<'; return 4; }
    if (strncmp(src, "&gt;", 4) == 0) { *dst = '>'; return 4; }
    if (strncmp(src, "&amp;", 5) == 0) { *dst = '&'; return 5; }
    if (strncmp(src, "&quot;", 6) == 0) { *dst = '"'; return 6; }
    if (strncmp(src, "&#", 2) == 0) {
        int val = 0;
        const char *p = src + 2;
        while (*p >= '0' && *p <= '9') {
            val = val * 10 + (*p - '0');
            p++;
        }
        if (*p == ';') {
            *dst = (char)val;
            return (int)(p - src) + 1;
        }
    }
    return 0;
}

/* Strip HTML tags and format text nicely */
static void pretty_print_html(const char *html)
{
    int in_tag = 0;
    int in_script = 0;
    int newline_needed = 0;
    int space_needed = 0;
    int indent = 0;
    
    while (*html) {
        if (in_script) {
            if (*html == '<' && strncasecmp(html, "</script", 8) == 0) {
                in_script = 0;
            }
            html++;
            continue;
        }
        
        if (*html == '<') {
            in_tag = 1;
            
            /* Check for block-level tags that need newlines */
            if (strncasecmp(html, "<br", 3) == 0 ||
                strncasecmp(html, "<p", 2) == 0 ||
                strncasecmp(html, "<div", 4) == 0 ||
                strncasecmp(html, "<h", 2) == 0 ||
                strncasecmp(html, "<li", 3) == 0 ||
                strncasecmp(html, "<tr", 3) == 0) {
                newline_needed = 2;
            } else if (strncasecmp(html, "<script", 7) == 0) {
                in_script = 1;
            } else if (strncasecmp(html, "<title", 6) == 0) {
                newline_needed = 1;
            }
            
            html++;
            continue;
        }
        
        if (*html == '>' && in_tag) {
            in_tag = 0;
            html++;
            continue;
        }
        
        if (in_tag) {
            html++;
            continue;
        }
        
        /* Decode HTML entities */
        char decoded;
        int skip = decode_entity(html, &decoded);
        if (skip > 0) {
            html += skip;
            if (newline_needed) {
                while (newline_needed-- > 0) sys_print("\n");
                for (int i = 0; i < indent; i++) sys_print("  ");
            }
            char tmp[2] = {decoded, '\0'};
            sys_print(tmp);
            continue;
        }
        
        /* Skip excessive whitespace */
        if (*html == ' ' || *html == '\t' || *html == '\n' || *html == '\r') {
            space_needed = 1;
            html++;
            continue;
        }
        
        if (newline_needed) {
            while (newline_needed-- > 0) sys_print("\n");
            for (int i = 0; i < indent; i++) sys_print("  ");
            newline_needed = 0;
        } else if (space_needed) {
            sys_print(" ");
            space_needed = 0;
        }
        
        char tmp[2] = {*html, '\0'};
        sys_print(tmp);
        html++;
    }
    
    sys_print("\n");
}

/* Check if content is HTML */
static int is_html(const char *content_type)
{
    return (_strncasecmp(content_type, "text/html", 9) == 0);
}

/* ============================================================================
 * PROGRESS BAR
 * ============================================================================ */

static void print_progress(int downloaded, int total, const char *filename)
{
    char bar[PROGRESS_WIDTH + 1];
    int percent = (total > 0) ? (downloaded * 100 / total) : 0;
    int filled = (total > 0) ? (downloaded * PROGRESS_WIDTH / total) : 0;
    
    for (int i = 0; i < PROGRESS_WIDTH; i++) {
        if (i < filled) bar[i] = '#';
        else bar[i] = '-';
    }
    bar[PROGRESS_WIDTH] = '\0';
    
    /* Simple progress line using sys_print */
    sys_print("\r[");
    sys_print(bar);
    sys_print("] ");
    
    char num[32];
    itoa(percent, num, 10);
    sys_print(num);
    sys_print("% ");
    
    itoa(downloaded / 1024, num, 10);
    sys_print(num);
    sys_print("KB");
    
    if (total > 0) {
        sys_print("/");
        itoa(total / 1024, num, 10);
        sys_print(num);
        sys_print("KB");
    }
    
    if (filename) {
        sys_print(" ");
        sys_print(filename);
    }
}

/* ============================================================================
 * BODY READING
 * ============================================================================ */

static void read_body(int fd, int out_fd, int silent, int pretty, int progress,
                      struct http_response *resp, const char *filename)
{
    char buf[BUF_SIZE + 1];
    int n, total = 0;
    int is_text = is_html(resp->content_type) || 
                  _strncasecmp(resp->content_type, "text/", 5) == 0;
    
    /* Accumulate HTML for pretty printing if needed */
    char *html_accum = NULL;
    int html_size = 0;
    int html_cap = 0;
    
    if (pretty && is_html) {
        html_cap = 8192;
        html_accum = (char *)sys_sbrk(html_cap);
        if (!html_accum) pretty = 0;
    }
    
    while ((n = sys_recv(fd, buf, BUF_SIZE)) > 0) {
        buf[n] = '\0';
        
        if (out_fd >= 0) {
            sys_write(out_fd, buf, n);
        } else if (pretty && is_html && html_accum) {
            /* Accumulate for pretty print */
            if (html_size + n >= html_cap) {
                int new_cap = html_cap * 2;
                char *new_buf = (char *)sys_sbrk(new_cap);
                if (new_buf) {
                    memcpy(new_buf, html_accum, (uint32_t)html_size);
                    sys_sbrk(-html_cap);
                    html_accum = new_buf;
                    html_cap = new_cap;
                }
            }
            if (html_size + n < html_cap) {
                memcpy(html_accum + html_size, buf, (uint32_t)n);
                html_size += n;
                html_accum[html_size] = '\0';
            }
        } else if (!silent) {
            /* Raw output for terminal */
            int chunk = n < BUF_SIZE ? n : BUF_SIZE;
            char save = buf[chunk];
            buf[chunk] = '\0';
            sys_print(buf);
            buf[chunk] = save;
        }
        
        total += n;
        
        if (progress && !silent) {
            print_progress(total, resp->content_length, filename);
        }
        
        if (resp->content_length > 0 && total >= resp->content_length)
            break;
    }
    
    if (progress && !silent) {
        sys_print("\n");
    }
    
    /* Pretty print accumulated HTML */
    if (pretty && html_accum && html_size > 0) {
        html_accum[html_size] = '\0';
        sys_print("\n");
        pretty_print_html(html_accum);
        sys_sbrk(-html_cap);
    }
}

/* ============================================================================
 * MAIN REQUEST
 * ============================================================================ */

static int do_request(const struct parsed_url *url, const struct curl_opts *opts,
                      struct http_response *resp, int out_fd, const char *filename)
{
    unsigned int ip = 0;
    
    if (!opts->silent) {
        sys_print("* Resolving "); sys_print(url->host); sys_print("...\n");
    }
    
    if (url->is_ip) {
        ip = parse_ip(url->host);
        if (!opts->silent) {
            sys_print("* Using IP: "); sys_print(url->host); sys_print("\n");
        }
    } else {
        if (sys_dns_resolve(url->host, &ip) < 0) {
            sys_print("curl: DNS failed\n");
            return -1;
        }
    }
    
    if (!opts->silent) sys_print("* Connecting...\n");
    
    int fd = sys_socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        sys_print("curl: socket failed\n");
        return -1;
    }
    
    if (sys_connect(fd, ip, url->port) < 0) {
        sys_print("curl: connect failed\n");
        sys_close(fd);
        return -1;
    }
    
    if (!opts->silent) sys_print("* Connected\n");
    
    if (send_http_request(fd, url, opts) < 0) {
        sys_close(fd);
        return -1;
    }
    
    if (parse_headers(fd, resp) < 0) {
        sys_print("curl: bad response\n");
        sys_close(fd);
        return -1;
    }
    
    if (!opts->silent) {
        char code[8];
        sys_print("< HTTP/1.0 "); itoa(resp->status_code, code, 10);
        sys_print(code); sys_print(" "); sys_print(resp->status_text); sys_print("\n");
        
        if (opts->verbose) {
            if (resp->content_type[0]) {
                sys_print("< Content-Type: "); sys_print(resp->content_type); sys_print("\n");
            }
            if (resp->content_length >= 0) {
                sys_print("< Content-Length: "); itoa(resp->content_length, code, 10);
                sys_print(code); sys_print("\n");
            }
            if (resp->server[0]) {
                sys_print("< Server: "); sys_print(resp->server); sys_print("\n");
            }
            sys_print("<\n");
        }
    }
    
    if (opts->method != METHOD_HEAD) {
        read_body(fd, out_fd, opts->silent, opts->pretty_html,
                  opts->show_progress, resp, filename);
    }
    
    sys_close(fd);
    return resp->status_code;
}

/* ============================================================================
 * MAIN
 * ============================================================================ */

int main(int argc, char **argv)
{
    struct curl_opts opts = {0};
    opts.method = METHOD_GET;
    
    char *url_str = NULL;
    int use_remote_name = 0;
    int i;
    
    for (i = 1; i < argc; i++) {
        if (argv[i][0] != '-') {
            url_str = argv[i];
            continue;
        }
        
        /* Handle combined flags like -sL */
        char *flag = argv[i] + 1;
        while (*flag) {
            switch (*flag) {
                case 'X':
                    if (++i >= argc || flag[1]) { sys_print("curl: -X needs arg\n"); return 1; }
                    if (strcmp(argv[i], "GET") == 0) opts.method = METHOD_GET;
                    else if (strcmp(argv[i], "POST") == 0) opts.method = METHOD_POST;
                    else if (strcmp(argv[i], "PUT") == 0) opts.method = METHOD_PUT;
                    else if (strcmp(argv[i], "DELETE") == 0) opts.method = METHOD_DELETE;
                    else if (strcmp(argv[i], "HEAD") == 0) opts.method = METHOD_HEAD;
                    else { sys_print("curl: bad method\n"); return 1; }
                    goto next_arg;
                case 'H':
                    if (++i >= argc || flag[1]) { sys_print("curl: -H needs arg\n"); return 1; }
                    if (opts.header_count < MAX_HEADERS)
                        opts.headers[opts.header_count++] = argv[i];
                    goto next_arg;
                case 'd':
                    if (++i >= argc || flag[1]) { sys_print("curl: -d needs arg\n"); return 1; }
                    opts.data = argv[i];
                    opts.data_len = strlen(opts.data);
                    if (opts.method == METHOD_GET) opts.method = METHOD_POST;
                    goto next_arg;
                case 'o':
                    if (++i >= argc || flag[1]) { sys_print("curl: -o needs arg\n"); return 1; }
                    opts.outfile = argv[i];
                    goto next_arg;
                case 'O':
                    use_remote_name = 1;
                    break;
                case 'A':
                    if (++i >= argc || flag[1]) { sys_print("curl: -A needs arg\n"); return 1; }
                    opts.user_agent = argv[i];
                    goto next_arg;
                case 'C':
                    if (++i >= argc || flag[1]) { sys_print("curl: -C needs arg\n"); return 1; }
                    opts.resume = 1;
                    opts.resume_from = atoi(argv[i]);
                    goto next_arg;
                case 's': opts.silent = 1; break;
                case 'v': opts.verbose = 1; break;
                case 'L': opts.follow_redirects = 1; break;
                case 'I': opts.method = METHOD_HEAD; break;
                case 'p': opts.pretty_html = 1; break;
                case '#': opts.show_progress = 1; break;
                case 'h':
                case '?':
                    print_usage(); return 0;
                default:
                    sys_print("curl: bad option -"); 
                    { char tmp[2] = {*flag, '\0'}; sys_print(tmp); sys_print("\n"); }
                    return 1;
            }
            flag++;
        }
        next_arg:;
    }
    
    if (!url_str) {
        sys_print("curl: no URL\n");
        return 1;
    }
    
    struct parsed_url url;
    if (parse_url(url_str, &url) < 0) return 1;
    
    /* Determine output filename */
    char remote_name[128] = {0};
    if (use_remote_name) {
        extract_filename(url.path[0] ? url.path : "index.html", remote_name, sizeof(remote_name));
        opts.outfile = remote_name;
    }
    
    /* Open output file */
    int out_fd = -1;
    char outpath[256] = {0};
    if (opts.outfile) {
        if (opts.outfile[0] != '/') {
            strcpy(outpath, "/");
            strcat(outpath, opts.outfile);
        } else {
            strcpy(outpath, opts.outfile);
        }
        
        /* For resume, check existing file size */
        if (opts.resume) {
            int test_fd = sys_open(outpath, 0);
            if (test_fd >= 0) {
                /* Simple: seek to end to get size - but VFS might not support seek */
                /* For now, use the provided offset */
                sys_close(test_fd);
            }
        }
        
        out_fd = sys_open(outpath, 0);
        if (out_fd < 0) {
            sys_touch(outpath);
            out_fd = sys_open(outpath, 0);
        }
        if (out_fd < 0) {
            sys_print("curl: cannot create output file\n");
            return 1;
        }
    }
    
    /* Handle redirects */
    int redirects = 0;
    int status;
    struct http_response resp;
    const char *display_name = opts.outfile ? opts.outfile : "download";
    
    while (1) {
        status = do_request(&url, &opts, &resp, out_fd, display_name);
        
        if (status < 0) {
            if (out_fd >= 0) sys_close(out_fd);
            return 1;
        }
        
        /* Handle 206 Partial Content for resume */
        if (opts.resume && status == 206) {
            opts.resume = 0;  /* Resume complete */
        }
        
        if (opts.follow_redirects && (status == 301 || status == 302 ||
                                       status == 303 || status == 307)) {
            if (redirects >= MAX_REDIRECTS) {
                sys_print("curl: too many redirects\n");
                break;
            }
            if (!resp.location[0]) {
                sys_print("curl: no Location header\n");
                break;
            }
            if (!opts.silent) {
                sys_print("* Redirect: "); sys_print(resp.location); sys_print("\n");
            }
            if (parse_url(resp.location, &url) < 0) break;
            if (status == 303) {
                opts.method = METHOD_GET;
                opts.data = NULL; opts.data_len = 0;
            }
            redirects++;
            continue;
        }
        break;
    }
    
    if (out_fd >= 0) sys_close(out_fd);
    
    /* Summary */
    if (!opts.silent && opts.show_progress) {
        sys_print("\nDownload complete.\n");
    }
    
    return (status >= 400) ? 1 : 0;
}
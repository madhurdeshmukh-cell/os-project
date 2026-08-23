#include "proxy_parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#define DEFAULT_BUF_SIZE 8192
#define MAX_REQ_LEN 65535
#define MIN_REQ_LEN 4

static const char *root_abs_path = "/";

typedef struct Header {
    char *key;
    char *value;
    struct Header *next;
} Header;

struct ParsedRequest {
    char *method;
    char *protocol;
    char *version;
    char *host;
    char *path;
    int port;

    Header *headers;
};

static void debug(const char *format, ...)
{
#ifdef DEBUG
    va_list args;

    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
#endif
}

static char *trim(char *str)
{
    char *end;

    while (*str && isspace((unsigned char)*str))
        str++;

    if (*str == '\0')
        return str;

    end = str + strlen(str) - 1;

    while (end > str && isspace((unsigned char)*end))
        end--;

    *(end + 1) = '\0';

    return str;
}

static int copy_string(char **destination, const char *source)
{
    if (source == NULL)
        return -1;

    *destination = malloc(strlen(source) + 1);

    if (*destination == NULL)
        return -1;

    strcpy(*destination, source);

    return 0;
}

static Header *find_header(ParsedRequest *pr, const char *key)
{
    Header *temp;

    if (pr == NULL || key == NULL)
        return NULL;

    temp = pr->headers;

    while (temp != NULL)
    {
        if (strcasecmp(temp->key, key) == 0)
            return temp;

        temp = temp->next;
    }

    return NULL;
}

ParsedRequest *ParsedRequest_create()
{
    ParsedRequest *pr;

    pr = malloc(sizeof(ParsedRequest));

    if (pr == NULL)
        return NULL;

    pr->method = NULL;
    pr->protocol = NULL;
    pr->version = NULL;
    pr->host = NULL;
    pr->path = NULL;
    pr->port = 80;
    pr->headers = NULL;

    return pr;
}

void ParsedRequest_destroy(ParsedRequest *pr)
{
    Header *temp;
    Header *next;

    if (pr == NULL)
        return;

    free(pr->method);
    free(pr->protocol);
    free(pr->version);
    free(pr->host);
    free(pr->path);

    temp = pr->headers;

    while (temp != NULL)
    {
        next = temp->next;

        free(temp->key);
        free(temp->value);
        free(temp);

        temp = next;
    }

    free(pr);
}

int ParsedRequest_setMethod(ParsedRequest *pr, const char *method)
{
    if (pr == NULL || method == NULL)
        return -1;

    free(pr->method);

    return copy_string(&pr->method, method);
}

int ParsedRequest_setProtocol(ParsedRequest *pr, const char *protocol)
{
    if (pr == NULL || protocol == NULL)
        return -1;

    free(pr->protocol);

    return copy_string(&pr->protocol, protocol);
}

int ParsedRequest_setVersion(ParsedRequest *pr, const char *version)
{
    if (pr == NULL || version == NULL)
        return -1;

    free(pr->version);

    return copy_string(&pr->version, version);
}

int ParsedRequest_setHost(ParsedRequest *pr, const char *host)
{
    if (pr == NULL || host == NULL)
        return -1;

    free(pr->host);

    return copy_string(&pr->host, host);
}

int ParsedRequest_setPath(ParsedRequest *pr, const char *path)
{
    if (pr == NULL || path == NULL)
        return -1;

    free(pr->path);

    return copy_string(&pr->path, path);
}

int ParsedRequest_setPort(ParsedRequest *pr, int port)
{
    if (pr == NULL)
        return -1;

    if (port <= 0 || port > 65535)
        return -1;

    pr->port = port;

    return 0;
}

int ParsedRequest_getPort(ParsedRequest *pr)
{
    if (pr == NULL)
        return -1;

    return pr->port;
}

const char *ParsedRequest_getMethod(ParsedRequest *pr)
{
    if (pr == NULL)
        return NULL;

    return pr->method;
}

const char *ParsedRequest_getProtocol(ParsedRequest *pr)
{
    if (pr == NULL)
        return NULL;

    return pr->protocol;
}

const char *ParsedRequest_getVersion(ParsedRequest *pr)
{
    if (pr == NULL)
        return NULL;

    return pr->version;
}

const char *ParsedRequest_getHost(ParsedRequest *pr)
{
    if (pr == NULL)
        return NULL;

    return pr->host;
}

const char *ParsedRequest_getPath(ParsedRequest *pr)
{
    if (pr == NULL)
        return NULL;

    return pr->path;
}

int ParsedRequest_setHeader(
    ParsedRequest *pr,
    const char *key,
    const char *value)
{
    Header *header;

    if (pr == NULL || key == NULL || value == NULL)
        return -1;

    header = find_header(pr, key);

    if (header != NULL)
    {
        free(header->value);

        return copy_string(&header->value, value);
    }

    header = malloc(sizeof(Header));

    if (header == NULL)
        return -1;

    header->key = NULL;
    header->value = NULL;

    if (copy_string(&header->key, key) < 0)
    {
        free(header);
        return -1;
    }

    if (copy_string(&header->value, value) < 0)
    {
        free(header->key);
        free(header);
        return -1;
    }

    header->next = pr->headers;
    pr->headers = header;

    return 0;
}

const char *ParsedRequest_getHeader(
    ParsedRequest *pr,
    const char *key)
{
    Header *header;

    header = find_header(pr, key);

    if (header == NULL)
        return NULL;

    return header->value;
}

int ParsedRequest_unsetHeader(
    ParsedRequest *pr,
    const char *key)
{
    Header *current;
    Header *previous;

    if (pr == NULL || key == NULL)
        return -1;

    current = pr->headers;
    previous = NULL;

    while (current != NULL)
    {
        if (strcasecmp(current->key, key) == 0)
        {
            if (previous == NULL)
                pr->headers = current->next;
            else
                previous->next = current->next;

            free(current->key);
            free(current->value);
            free(current);

            return 0;
        }

        previous = current;
        current = current->next;
    }

    return -1;
}

int ParsedRequest_parse(
    ParsedRequest *pr,
    const char *buf,
    int buflen)
{
    char *copy;
    char *line;
    char *saveptr;
    char *method;
    char *url;
    char *version;

    if (pr == NULL || buf == NULL)
        return -1;

    if (buflen < MIN_REQ_LEN || buflen > MAX_REQ_LEN)
        return -1;

    copy = malloc(buflen + 1);

    if (copy == NULL)
        return -1;

    memcpy(copy, buf, buflen);
    copy[buflen] = '\0';

    line = strtok_r(copy, "\r\n", &saveptr);

    if (line == NULL)
    {
        free(copy);
        return -1;
    }

    method = strtok(line, " \t");
    url = strtok(NULL, " \t");
    version = strtok(NULL, " \t");

    if (method == NULL ||
        url == NULL ||
        version == NULL)
    {
        free(copy);
        return -1;
    }

    if (ParsedRequest_setMethod(pr, method) < 0 ||
        ParsedRequest_setVersion(pr, version) < 0)
    {
        free(copy);
        return -1;
    }

    if (strstr(url, "://") != NULL)
    {
        char *scheme_end;
        char *host_start;
        char *path_start;

        scheme_end = strstr(url, "://");

        if (scheme_end == NULL)
        {
            free(copy);
            return -1;
        }

        if (ParsedRequest_setProtocol(
                pr,
                url) < 0)
        {
            free(copy);
            return -1;
        }

        host_start = scheme_end + 3;

        path_start = strchr(host_start, '/');

        if (path_start != NULL)
        {
            *path_start = '\0';

            if (ParsedRequest_setPath(
                    pr,
                    path_start + 1) < 0)
            {
                free(copy);
                return -1;
            }

            path_start[0] = '/';
        }
        else
        {
            if (ParsedRequest_setPath(
                    pr,
                    root_abs_path) < 0)
            {
                free(copy);
                return -1;
            }
        }

        char host_copy[1024];

        strncpy(
            host_copy,
            host_start,
            sizeof(host_copy) - 1
        );

        host_copy[sizeof(host_copy) - 1] = '\0';

        char *colon = strrchr(host_copy, ':');

        if (colon != NULL)
        {
            *colon = '\0';

            int port = atoi(colon + 1);

            if (ParsedRequest_setPort(pr, port) < 0)
            {
                free(copy);
                return -1;
            }
        }

        if (ParsedRequest_setHost(
                pr,
                host_copy) < 0)
        {
            free(copy);
            return -1;
        }
    }
    else
    {
        if (ParsedRequest_setPath(
                pr,
                url) < 0)
        {
            free(copy);
            return -1;
        }
    }

    while ((line = strtok_r(NULL, "\r\n", &saveptr)) != NULL)
    {
        char *colon;

        line = trim(line);

        if (*line == '\0')
            continue;

        colon = strchr(line, ':');

        if (colon == NULL)
            continue;

        *colon = '\0';

        char *key = trim(line);
        char *value = trim(colon + 1);

        if (*key == '\0')
            continue;

        ParsedRequest_setHeader(
            pr,
            key,
            value
        );
    }

    free(copy);

    debug(
        "Parsed request: %s %s %s\n",
        pr->method,
        pr->path,
        pr->version
    );

    return 0;
}

int ParsedRequest_unparse_headers(
    ParsedRequest *pr,
    char *buf,
    size_t buflen)
{
    Header *header;
    size_t used = 0;

    if (pr == NULL || buf == NULL)
        return -1;

    header = pr->headers;

    while (header != NULL)
    {
        int written;

        written = snprintf(
            buf + used,
            buflen - used,
            "%s: %s\r\n",
            header->key,
            header->value
        );

        if (written < 0)
            return -1;

        if ((size_t)written >= buflen - used)
            return -1;

        used += written;

        header = header->next;
    }

    return (int)used;
}

int ParsedRequest_unparse(
    ParsedRequest *pr,
    char *buf,
    size_t buflen)
{
    int written;
    int header_len;

    if (pr == NULL ||
        buf == NULL ||
        pr->method == NULL ||
        pr->path == NULL ||
        pr->version == NULL)
    {
        return -1;
    }

    written = snprintf(
        buf,
        buflen,
        "%s %s %s\r\n",
        pr->method,
        pr->path,
        pr->version
    );

    if (written < 0 ||
        (size_t)written >= buflen)
    {
        return -1;
    }

    header_len = ParsedRequest_unparse_headers(
        pr,
        buf + written,
        buflen - written
    );

    if (header_len < 0)
        return -1;

    written += header_len;

    if ((size_t)written + 2 >= buflen)
        return -1;

    strcpy(
        buf + written,
        "\r\n"
    );

    written += 2;

    return written;
}

void ParsedRequest_print(ParsedRequest *pr)
{
    Header *header;

    if (pr == NULL)
        return;

    printf("----- Parsed Request -----\n");

    printf(
        "Method   : %s\n",
        pr->method ? pr->method : ""
    );

    printf(
        "Protocol : %s\n",
        pr->protocol ? pr->protocol : ""
    );

    printf(
        "Version  : %s\n",
        pr->version ? pr->version : ""
    );

    printf(
        "Host     : %s\n",
        pr->host ? pr->host : ""
    );

    printf(
        "Path     : %s\n",
        pr->path ? pr->path : ""
    );

    printf(
        "Port     : %d\n",
        pr->port
    );

    printf("Headers:\n");

    header = pr->headers;

    while (header != NULL)
    {
        printf(
            "%s: %s\n",
            header->key,
            header->value
        );

        header = header->next;
    }

    printf("--------------------------\n");
}
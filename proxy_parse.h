#ifndef PROXY_PARSE_H
#define PROXY_PARSE_H

#include <stddef.h>

typedef struct ParsedRequest ParsedRequest;

ParsedRequest *ParsedRequest_create(void);

void ParsedRequest_destroy(ParsedRequest *pr);

int ParsedRequest_setMethod(
    ParsedRequest *pr,
    const char *method
);

int ParsedRequest_setProtocol(
    ParsedRequest *pr,
    const char *protocol
);

int ParsedRequest_setVersion(
    ParsedRequest *pr,
    const char *version
);

int ParsedRequest_setHost(
    ParsedRequest *pr,
    const char *host
);

int ParsedRequest_setPath(
    ParsedRequest *pr,
    const char *path
);

int ParsedRequest_setPort(
    ParsedRequest *pr,
    int port
);

int ParsedRequest_getPort(
    ParsedRequest *pr
);

const char *ParsedRequest_getMethod(
    ParsedRequest *pr
);

const char *ParsedRequest_getProtocol(
    ParsedRequest *pr
);

const char *ParsedRequest_getVersion(
    ParsedRequest *pr
);

const char *ParsedRequest_getHost(
    ParsedRequest *pr
);

const char *ParsedRequest_getPath(
    ParsedRequest *pr
);

int ParsedRequest_setHeader(
    ParsedRequest *pr,
    const char *key,
    const char *value
);

const char *ParsedRequest_getHeader(
    ParsedRequest *pr,
    const char *key
);

int ParsedRequest_unsetHeader(
    ParsedRequest *pr,
    const char *key
);

int ParsedRequest_parse(
    ParsedRequest *pr,
    const char *buf,
    int buflen
);

int ParsedRequest_unparse_headers(
    ParsedRequest *pr,
    char *buf,
    size_t buflen
);

int ParsedRequest_unparse(
    ParsedRequest *pr,
    char *buf,
    size_t buflen
);

void ParsedRequest_print(
    ParsedRequest *pr
);

#endif
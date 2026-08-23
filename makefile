CC=gcc
CFLAGS=-g -Wall

all: proxy

proxy: proxy_server_with_cache.c proxy_parse.c
	$(CC) $(CFLAGS) -o proxy proxy_server_with_cache.c proxy_parse.c -lpthread

clean:
	rm -f proxy *.o

tar:
	tar -cvzf ass1.tgz proxy_server_with_cache.c README Makefile proxy_parse.c proxy_parse.h
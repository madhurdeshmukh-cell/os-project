#include "proxy_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/wait.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>

#define MAX_CLIENTS 10
#define MAX_CACHE_SIZE 10
#define BUFFER_SIZE 8192

typedef struct cache_element cache_element;

struct cache_element {
    char *data;
    int len;
    char *url;
    time_t lru_time_track;
    cache_element *next;
};

cache_element *find(char *url);
int add_cache_element(char *data, char *url, int size);
void remove_cache_element();

int port_number = 8080;
int proxy_socketId;

pthread_t tid[MAX_CLIENTS];
sem_t semaphores;
pthread_mutex_t lock;

cache_element *head = NULL;
int cache_size = 0;

void *thread_fn(void *socket_desc);
void handle_client(int client_socketId);
int connect_to_server(char *host, int port);
void send_error(int client_socketId);

int main(int argc, char *argv[])
{
    int client_len;

    struct sockaddr_in client_addr;
    struct sockaddr_in server_addr;

    if (argc == 2)
    {
        port_number = atoi(argv[1]);
    }

    sem_init(&semaphores, 0, MAX_CLIENTS);
    pthread_mutex_init(&lock, NULL);

    proxy_socketId = socket(AF_INET, SOCK_STREAM, 0);

    if (proxy_socketId < 0)
    {
        perror("Socket creation failed");
        exit(1);
    }

    int reuse = 1;

    setsockopt(
        proxy_socketId,
        SOL_SOCKET,
        SO_REUSEADDR,
        &reuse,
        sizeof(reuse)
    );

    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port_number);

    if (bind(
        proxy_socketId,
        (struct sockaddr *)&server_addr,
        sizeof(server_addr)) < 0)
    {
        perror("Bind failed");
        close(proxy_socketId);
        exit(1);
    }

    if (listen(proxy_socketId, MAX_CLIENTS) < 0)
    {
        perror("Listen failed");
        close(proxy_socketId);
        exit(1);
    }

    printf("Proxy Server running on port %d\n", port_number);

    client_len = sizeof(client_addr);

    while (1)
    {
        sem_wait(&semaphores);

        int *client_socket = malloc(sizeof(int));

        if (client_socket == NULL)
        {
            sem_post(&semaphores);
            continue;
        }

        *client_socket = accept(
            proxy_socketId,
            (struct sockaddr *)&client_addr,
            (socklen_t *)&client_len
        );

        if (*client_socket < 0)
        {
            perror("Accept failed");
            free(client_socket);
            sem_post(&semaphores);
            continue;
        }

        printf(
            "Client connected: %s\n",
            inet_ntoa(client_addr.sin_addr)
        );

        int i;

        for (i = 0; i < MAX_CLIENTS; i++)
        {
            if (tid[i] == 0)
            {
                if (pthread_create(
                    &tid[i],
                    NULL,
                    thread_fn,
                    client_socket
                ) != 0)
                {
                    close(*client_socket);
                    free(client_socket);
                    sem_post(&semaphores);
                }

                break;
            }
        }

        if (i == MAX_CLIENTS)
        {
            close(*client_socket);
            free(client_socket);
            sem_post(&semaphores);
        }
    }

    close(proxy_socketId);

    return 0;
}

void *thread_fn(void *socket_desc)
{
    int client_socketId = *(int *)socket_desc;

    free(socket_desc);

    handle_client(client_socketId);

    close(client_socketId);

    sem_post(&semaphores);

    pthread_exit(NULL);
}

void handle_client(int client_socketId)
{
    char buffer[BUFFER_SIZE];

    memset(buffer, 0, BUFFER_SIZE);

    int bytes_received = recv(
        client_socketId,
        buffer,
        BUFFER_SIZE - 1,
        0
    );

    if (bytes_received <= 0)
    {
        return;
    }

    buffer[bytes_received] = '\0';

    printf("\nClient Request:\n%s\n", buffer);

    char method[16];
    char url[2048];
    char version[32];

    memset(method, 0, sizeof(method));
    memset(url, 0, sizeof(url));
    memset(version, 0, sizeof(version));

    sscanf(
        buffer,
        "%15s %2047s %31s",
        method,
        url,
        version
    );

    if (strcmp(method, "GET") != 0)
    {
        send_error(client_socketId);
        return;
    }

    printf("URL: %s\n", url);

    pthread_mutex_lock(&lock);

    cache_element *cached = find(url);

    if (cached != NULL)
    {
        printf("CACHE HIT: %s\n", url);

        send(
            client_socketId,
            cached->data,
            cached->len,
            0
        );

        cached->lru_time_track = time(NULL);

        pthread_mutex_unlock(&lock);

        return;
    }

    pthread_mutex_unlock(&lock);

    printf("CACHE MISS: %s\n", url);

    char host[512];
    char path[2048];

    memset(host, 0, sizeof(host));
    memset(path, 0, sizeof(path));

    int port = 80;

    if (strncmp(url, "http://", 7) == 0)
    {
        char *start = url + 7;

        char *slash = strchr(start, '/');

        if (slash != NULL)
        {
            strcpy(path, slash);

            int host_len = slash - start;

            strncpy(host, start, host_len);
            host[host_len] = '\0';
        }
        else
        {
            strcpy(host, start);
            strcpy(path, "/");
        }
    }
    else
    {
        send_error(client_socketId);
        return;
    }

    char *colon = strchr(host, ':');

    if (colon != NULL)
    {
        *colon = '\0';
        port = atoi(colon + 1);
    }

    printf("Host: %s\n", host);
    printf("Path: %s\n", path);
    printf("Port: %d\n", port);

    int server_socketId = connect_to_server(host, port);

    if (server_socketId < 0)
    {
        send_error(client_socketId);
        return;
    }

    char request[BUFFER_SIZE];

    snprintf(
        request,
        BUFFER_SIZE,
        "GET %s HTTP/1.0\r\n"
        "Host: %s\r\n"
        "Connection: close\r\n"
        "\r\n",
        path,
        host
    );

    send(
        server_socketId,
        request,
        strlen(request),
        0
    );

    char *response_data = NULL;

    int total_size = 0;

    char response_buffer[BUFFER_SIZE];

    while (1)
    {
        int bytes = recv(
            server_socketId,
            response_buffer,
            BUFFER_SIZE,
            0
        );

        if (bytes <= 0)
        {
            break;
        }

        send(
            client_socketId,
            response_buffer,
            bytes,
            0
        );

        char *new_data = realloc(
            response_data,
            total_size + bytes
        );

        if (new_data == NULL)
        {
            free(response_data);
            response_data = NULL;
            total_size = 0;
            break;
        }

        response_data = new_data;

        memcpy(
            response_data + total_size,
            response_buffer,
            bytes
        );

        total_size += bytes;
    }

    close(server_socketId);

    if (response_data != NULL && total_size > 0)
    {
        pthread_mutex_lock(&lock);

        add_cache_element(
            response_data,
            url,
            total_size
        );

        pthread_mutex_unlock(&lock);

        free(response_data);
    }
}

int connect_to_server(char *host, int port)
{
    struct sockaddr_in server_addr;

    struct hostent *server = gethostbyname(host);

    if (server == NULL)
    {
        printf("Unable to resolve host: %s\n", host);
        return -1;
    }

    int socketId = socket(
        AF_INET,
        SOCK_STREAM,
        0
    );

    if (socketId < 0)
    {
        perror("Server socket creation failed");
        return -1;
    }

    memset(
        &server_addr,
        0,
        sizeof(server_addr)
    );

    server_addr.sin_family = AF_INET;

    memcpy(
        &server_addr.sin_addr.s_addr,
        server->h_addr,
        server->h_length
    );

    server_addr.sin_port = htons(port);

    if (connect(
        socketId,
        (struct sockaddr *)&server_addr,
        sizeof(server_addr)
    ) < 0)
    {
        perror("Connection to web server failed");
        close(socketId);
        return -1;
    }

    return socketId;
}

cache_element *find(char *url)
{
    cache_element *temp = head;

    while (temp != NULL)
    {
        if (strcmp(temp->url, url) == 0)
        {
            return temp;
        }

        temp = temp->next;
    }

    return NULL;
}

int add_cache_element(char *data, char *url, int size)
{
    if (size <= 0)
    {
        return -1;
    }

    while (cache_size >= MAX_CACHE_SIZE)
    {
        remove_cache_element();
    }

    cache_element *new_element =
        (cache_element *)malloc(sizeof(cache_element));

    if (new_element == NULL)
    {
        return -1;
    }

    new_element->data =
        (char *)malloc(size);

    if (new_element->data == NULL)
    {
        free(new_element);
        return -1;
    }

    new_element->url =
        (char *)malloc(strlen(url) + 1);

    if (new_element->url == NULL)
    {
        free(new_element->data);
        free(new_element);
        return -1;
    }

    memcpy(
        new_element->data,
        data,
        size
    );

    strcpy(
        new_element->url,
        url
    );

    new_element->len = size;

    new_element->lru_time_track = time(NULL);

    new_element->next = head;

    head = new_element;

    cache_size++;

    printf(
        "Added to cache: %s\n",
        url
    );

    return 0;
}

void remove_cache_element()
{
    if (head == NULL)
    {
        return;
    }

    cache_element *temp = head;
    cache_element *prev = NULL;

    cache_element *lru = head;
    cache_element *lru_prev = NULL;

    time_t oldest_time =
        head->lru_time_track;

    while (temp != NULL)
    {
        if (temp->lru_time_track < oldest_time)
        {
            oldest_time =
                temp->lru_time_track;

            lru = temp;
            lru_prev = prev;
        }

        prev = temp;
        temp = temp->next;
    }

    if (lru_prev == NULL)
    {
        head = lru->next;
    }
    else
    {
        lru_prev->next = lru->next;
    }

    printf(
        "Removing from cache: %s\n",
        lru->url
    );

    free(lru->data);
    free(lru->url);
    free(lru);

    cache_size--;
}

void send_error(int client_socketId)
{
    char response[] =
        "HTTP/1.0 400 Bad Request\r\n"
        "Content-Type: text/html\r\n"
        "Connection: close\r\n"
        "\r\n"
        "<html>"
        "<body>"
        "<h1>400 Bad Request</h1>"
        "</body>"
        "</html>";

    send(
        client_socketId,
        response,
        strlen(response),
        0
    );
}
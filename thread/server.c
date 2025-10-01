// server.c
// Simple multi-client chat server (improved)

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <pthread.h>
#include <sys/types.h>
#include <signal.h>
#include <stdatomic.h>

#define MAX_CLIENTS 100
#define BUFFER_SZ 2048
#define NAME_LEN 32

static atomic_uint cli_count = 0;
static int uid = 10;

/* Client structure */
typedef struct{
    struct sockaddr_in address;
    int sockfd;
    int uid;
    char name[NAME_LEN];
} client_t;

client_t *clients[MAX_CLIENTS];
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;

void str_trim_lf (char* arr, int length) {
    for (int i = 0; i < length; i++) {
        if (arr[i] == '\n' || arr[i] == '\r') {
            arr[i] = '\0';
            break;
        }
    }
}

void print_client_addr(struct sockaddr_in addr){
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &(addr.sin_addr), ip, INET_ADDRSTRLEN);
    printf("%s", ip);
}

/* Add clients to queue */
void queue_add(client_t *cl){
    pthread_mutex_lock(&clients_mutex);
    for(int i=0; i < MAX_CLIENTS; ++i){
        if(!clients[i]){
            clients[i] = cl;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

/* Remove clients from queue */
void queue_remove(int uid){
    pthread_mutex_lock(&clients_mutex);
    for(int i=0; i < MAX_CLIENTS; ++i){
        if(clients[i]){
            if(clients[i]->uid == uid){
                clients[i] = NULL;
                break;
            }
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

/* Send message to all clients except sender */
void send_message_all(const char *s, int uid){
    pthread_mutex_lock(&clients_mutex);
    for(int i=0; i<MAX_CLIENTS; ++i){
        if(clients[i]){
            if(clients[i]->uid != uid){
                ssize_t sent = send(clients[i]->sockfd, s, strlen(s), 0);
                if(sent == -1){
                    // most likely client disconnected; ignore here
                }
            }
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

/* Handle all communication with the client */
void *handle_client(void *arg){
    char buff_out[BUFFER_SZ];
    char name[NAME_LEN];
    int leave_flag = 0;

    client_t *cli = (client_t *)arg;

    // ensure thread resources are freed automatically
    pthread_detach(pthread_self());

    // Receive name
    memset(name, 0, NAME_LEN);
    ssize_t r = recv(cli->sockfd, name, NAME_LEN - 1, 0);
    if (r <= 0 || strlen(name) < 2 || strlen(name) >= NAME_LEN - 1){
        printf("Client did not enter a valid name. Disconnecting.\n");
        leave_flag = 1;
    } else {
        str_trim_lf(name, strlen(name));
        strncpy(cli->name, name, NAME_LEN - 1);
        cli->name[NAME_LEN - 1] = '\0';

        snprintf(buff_out, sizeof(buff_out), "%s has joined\n", cli->name);
        printf("%s", buff_out);
        send_message_all(buff_out, cli->uid);
    }

    // main receive loop
    while (!leave_flag){
        memset(buff_out, 0, BUFFER_SZ);
        ssize_t receive = recv(cli->sockfd, buff_out, BUFFER_SZ - 1, 0);
        if (receive > 0){
            str_trim_lf(buff_out, strlen(buff_out));
            if (strlen(buff_out) == 0) continue;

            // if client typed "exit" (protocol uses plain message content)
            if (strcmp(buff_out, "exit") == 0){
                snprintf(buff_out, sizeof(buff_out), "%s has left\n", cli->name);
                printf("%s", buff_out);
                send_message_all(buff_out, cli->uid);
                leave_flag = 1;
            } else {
                // prefix message with name for broadcasting
                char message[BUFFER_SZ + NAME_LEN];
                snprintf(message, sizeof(message), "%s: %s\n", cli->name, buff_out);
                printf("%s", message);
                send_message_all(message, cli->uid);
            }
        } else if (receive == 0){
            // client disconnected
            snprintf(buff_out, sizeof(buff_out), "%s has disconnected\n", cli->name);
            printf("%s", buff_out);
            send_message_all(buff_out, cli->uid);
            leave_flag = 1;
        } else {
            // -1 error
            perror("recv");
            leave_flag = 1;
        }
    }

    /* Clean up */
    close(cli->sockfd);
    queue_remove(cli->uid);
    free(cli);
    atomic_fetch_sub(&cli_count, 1);

    return NULL;
}

int main(int argc, char **argv){
    if(argc != 2){
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *ip = "127.0.0.1";
    int port = atoi(argv[1]);
    int option = 1;
    int listenfd = 0, connfd = 0;
    struct sockaddr_in serv_addr;
    struct sockaddr_in cli_addr;
    pthread_t tid;

    /* Socket settings */
    listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0){
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = inet_addr(ip);
    serv_addr.sin_port = htons(port);

    /* Ignore pipe signals so the server doesn't crash when writing to closed sockets */
    signal(SIGPIPE, SIG_IGN);

    /* Set socket options: reuse address (and port if available) */
    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) < 0){
        perror("setsockopt(SO_REUSEADDR) failed");
        close(listenfd);
        return EXIT_FAILURE;
    }
#ifdef SO_REUSEPORT
    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEPORT, &option, sizeof(option)) < 0){
        // not fatal; just print
        perror("setsockopt(SO_REUSEPORT) failed (continuing)");
    }
#endif

    /* Bind */
    if(bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Socket binding failed");
        close(listenfd);
        return EXIT_FAILURE;
    }

    /* Listen */
    if (listen(listenfd, 10) < 0) {
        perror("Socket listening failed");
        close(listenfd);
        return EXIT_FAILURE;
    }

    printf("=== WELCOME TO THE CHATROOM ===\n");

    while(1){
        socklen_t clilen = sizeof(cli_addr);
        connfd = accept(listenfd, (struct sockaddr*)&cli_addr, &clilen);
        if (connfd < 0){
            perror("accept");
            continue;
        }

        /* Check if max clients is reached */
        if(atomic_load(&cli_count) >= MAX_CLIENTS){
            printf("Max clients reached. Rejected: ");
            print_client_addr(cli_addr);
            printf(":%d\n", ntohs(cli_addr.sin_port));
            close(connfd);
            continue;
        }

        /* Client settings */
        client_t *cli = (client_t *)malloc(sizeof(client_t));
        if(!cli){
            perror("malloc");
            close(connfd);
            continue;
        }
        memset(cli, 0, sizeof(client_t));
        cli->address = cli_addr;
        cli->sockfd = connfd;
        cli->uid = uid++;

        /* Add client to the queue and fork thread */
        queue_add(cli);
        atomic_fetch_add(&cli_count, 1);

        if(pthread_create(&tid, NULL, &handle_client, (void*)cli) != 0){
            perror("pthread_create");
            // rollback
            queue_remove(cli->uid);
            atomic_fetch_sub(&cli_count, 1);
            close(connfd);
            free(cli);
            continue;
        }

        /* no busy loop */
        usleep(100000); // 100 ms
    }

    close(listenfd);
    return EXIT_SUCCESS;
}

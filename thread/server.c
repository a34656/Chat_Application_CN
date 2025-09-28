#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <string.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h> 
#include "sqlite_users.h"

#define MAX_CLIENTS 100
#define BUFFER_SIZE 2048

static unsigned int client_count  = 0;
static int uid = 10;

typedef struct{
    struct sockaddr_in addr;
    int sockfd;
    int uid;
    char name[32];
}client_t;

client_t *clients[MAX_CLIENTS];
pthread_mutex_t clients_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;


/*Add clients to queue*/
void queue_add(client_t *cl)
{
    pthread_mutex_lock(&clients_mutex);

    for(int i = 0; i < MAX_CLIENTS; i++)
    {
        if(!clients[i])
        {
            clients[i] = cl;
            break;
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

/*Remove clients from queue*/
void queue_remove(int uid)
{
    pthread_mutex_lock(&clients_mutex);

    for(int i = 0; i < MAX_CLIENTS ; i++)
    {
        if(clients[i])
        {
            if(clients[i]->uid == uid)
            {
                clients[i] = NULL;
                break;
            }
        }
    }
}

/*Send message to all the clients*/
void send_message(char *s, int uid)
{
    pthread_mutex_lock(&clients_mutex);

    for(int i = 0; i < MAX_CLIENTS; i++)
    {
        if(clients[i])
        {
            if(clients[i]->uid != uid)
            {
                if(write(clients[i]->sockfd, s, strlen(s)) < 0)
                {
                    perror("ERROR: write to descriptor failed");
                    break;
                }
            }
        }
    }
    pthread_mutex_unlock(&clients_mutex);
}

/*Handle all communcation*/
void *handle_client(void *arg)
{
    client_t *cli = (client_t *)arg;
    char username[50], password[50], buff_out[BUFFER_SIZE];
    int choice, leave_flag = 0;

    // Receive menu choice (1 = login, 2 = register)
    if (recv(cli->sockfd, &choice, sizeof(choice), 0) <= 0) {
        leave_flag = 1;
    }

    int len;
    recv(cli->sockfd, &len, sizeof(len), 0);
    recv(cli->sockfd, username, len, 0);

    recv(cli->sockfd, &len, sizeof(len), 0);
    recv(cli->sockfd, password, len, 0);

    if (choice == 1) {  // Login
        if (login_user(username, password) == 0) {
            send(cli->sockfd, "OK", strlen("OK"), 0);
            printf("✅ Login success for %s\n", username);
        } else {
            send(cli->sockfd, "FAIL", strlen("FAIL"), 0);
            leave_flag = 1;
        }
    } else if (choice == 2) {  // Register
        if (create_user(username, password) == 0) {
            send(cli->sockfd, "OK", strlen("OK"), 0);
            printf("🟢 User registered: %s\n", username);
        } else {
            send(cli->sockfd, "FAIL", strlen("FAIL"), 0);
            leave_flag = 1;
        }
    }

    if (leave_flag) {
        close(cli->sockfd);
        queue_remove(cli->uid);
        free(cli);
        client_count--;
        pthread_detach(pthread_self());
        return NULL;
    }

    while(1)
    {
        if(leave_flag)
            break;

        int receive = recv(cli->sockfd, buff_out, BUFFER_SIZE, 0);
        if(receive > 0)
        {
            if(strlen(buff_out) > 0)
            {
                save_message_to_db(cli->name, buff_out);
                send_message(buff_out, cli->uid);
                printf("%s", buff_out);
            }
        }
        else if(receive ==0 || strcmp(buff_out, "exit") == 0)
        {
            sprintf(buff_out, "%s has left\n", cli->name);
            printf("%s", buff_out);
            send_message(buff_out, cli->uid);
            leave_flag = 1;
        }
        else{
            printf("ERROR: -1\n");
            leave_flag = 1;
        }

        bzero(buff_out, BUFFER_SIZE);
    }

    close(cli->sockfd);
    queue_remove(cli->uid);
    free(cli);
    client_count--;
    pthread_detach(pthread_self());
    return NULL;
}

int main(int argc, char **argv)
{
     if (argc != 2) {
        printf("Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    int port = atoi(argv[1]);
    int option = 1;
    int listenfd = 0, connfd = 0;
    struct sockaddr_in serv_addr, cli_addr;
    pthread_t tid;

    // Initialize DB (from sqlite_users.c)
    init_db();

    listenfd = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option));

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = INADDR_ANY;
    serv_addr.sin_port = htons(port);

    bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr));
    listen(listenfd, 10);

    printf("=== WELCOME TO THE CHATROOM ===\n");

    while(1)
    {
        socklen_t clilen = sizeof(cli_addr);
        connfd = accept(listenfd, (struct sockaddr*)&cli_addr, &clilen);

        /*Check for max clients*/
        if((client_count + 1) == MAX_CLIENTS)
        {
            printf("Max clients reached. Rejected: ");
            printf(": %s:%d\n", inet_ntoa(cli_addr.sin_addr), ntohs(cli_addr.sin_port));
            close(connfd);
            continue;
        }

        client_t *cli = (client_t *)malloc(sizeof(client_t));
        cli->addr = cli_addr;
        cli->sockfd = connfd;
        cli->uid = uid++;

        /*Add client to the queue and fork thread*/
        queue_add(cli);
        client_count++;
        pthread_create(&tid, NULL, &handle_client, (void*)cli);     

        /*Reduce CPU usage*/
        sleep(1);
    }
    return EXIT_SUCCESS;
}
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
#include "sql.h"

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

/* Find client by username */
client_t *find_client_by_name(const char *name) {
    pthread_mutex_lock(&clients_mutex);
    client_t *found = NULL;
    
    for(int i = 0; i < MAX_CLIENTS; ++i){
        if(clients[i] && strcmp(clients[i]->name, name) == 0){
            found = clients[i];
            break;
        }
    }
    
    pthread_mutex_unlock(&clients_mutex);
    return found;
}

/* Get list of online users - SIMPLIFIED VERSION */
void get_online_users_list(char *buffer, int buffer_size) {
    pthread_mutex_lock(&clients_mutex);
    
    strncpy(buffer, "📋 Online users: ", buffer_size);
    int length = strlen(buffer);
    int first = 1;
    
    for(int i = 0; i < MAX_CLIENTS; ++i){
        if(clients[i] && clients[i]->name[0] != '\0'){
            if (!first) {
                strncat(buffer, ", ", buffer_size - length - 1);
                length += 2;
            }
            strncat(buffer, clients[i]->name, buffer_size - length - 1);
            length += strlen(clients[i]->name);
            first = 0;
        }
    }
    
    if (first) {
        strncat(buffer, "none", buffer_size - length - 1);
    }
    
    strncat(buffer, "\n", buffer_size - length - 1);
    pthread_mutex_unlock(&clients_mutex);
}

/* Handle all communication with the client */
void *handle_client(void *arg){
    char buff_out[BUFFER_SZ];
    char command[32];
    int leave_flag = 0;

    client_t *cli = (client_t *)arg;
    pthread_detach(pthread_self());

    // Authentication phase
    while (!leave_flag) {
        // Step 1: Ask for command
        if (send(cli->sockfd, "Enter command (LOGIN or REGISTER): ", 38, 0) <= 0) {
            leave_flag = 1;
            break;
        }

        // Receive command
        memset(command, 0, sizeof(command));
        if (recv(cli->sockfd, command, 32, 0) <= 0) {
            leave_flag = 1;
            break;
        }
        str_trim_lf(command, strlen(command));

        // Step 2: Get username and password
        char username[50], password[50];
        memset(username, 0, sizeof(username));
        memset(password, 0, sizeof(password));
        
        if (send(cli->sockfd, "Enter username: ", 16, 0) <= 0) {
            leave_flag = 1;
            break;
        }
        if (recv(cli->sockfd, username, 50, 0) <= 0) {
            leave_flag = 1;
            break;
        }
        str_trim_lf(username, strlen(username));

        if (send(cli->sockfd, "Enter password: ", 16, 0) <= 0) {
            leave_flag = 1;
            break;
        }
        if (recv(cli->sockfd, password, 50, 0) <= 0) {
            leave_flag = 1;
            break;
        }
        str_trim_lf(password, strlen(password));

        // Step 3: Register or login
        if (strncmp(command, "REGISTER", 8) == 0) {
            if (create_user(username, password) == 0) {
                send(cli->sockfd, "✅ Registration successful. Please LOGIN now.\n", 45, 0);
                // Don't set leave_flag - let them login immediately
            } else {
                send(cli->sockfd, "❌ Registration failed. Try again.\n", 35, 0);
            }
        } else if (strncmp(command, "LOGIN", 5) == 0) {
            if (login_user(username, password) == 0) {
                strncpy(cli->name, logged_in_user.username, NAME_LEN - 1);
                cli->name[NAME_LEN - 1] = '\0';
                cli->uid = logged_in_user.id;
                
                send(cli->sockfd, "✅ Login successful!\n", 20, 0);
                send(cli->sockfd, "💡 Commands: 'LIST' - online users, '@username message' - private chat, 'exit' - logout\n", 85, 0);
                
                // Notify others
                snprintf(buff_out, BUFFER_SZ, "🔔 %s has joined the chat\n", cli->name);
                send_message_all(buff_out, cli->uid);
                break; // Exit auth loop, go to chat loop
            } else {
                send(cli->sockfd, "❌ Login failed. Try again.\n", 28, 0);
            }
        } else {
            send(cli->sockfd, "❌ Invalid command. Use LOGIN or REGISTER.\n", 42, 0);
        }
    }

    // Main chat loop - only if login was successful
    while (!leave_flag){
        memset(buff_out, 0, BUFFER_SZ);
        ssize_t receive = recv(cli->sockfd, buff_out, BUFFER_SZ - 1, 0);
        
        if (receive > 0){
            buff_out[receive] = '\0';
            str_trim_lf(buff_out, strlen(buff_out));
            if (strlen(buff_out) == 0) continue;

            printf("Received from %s: %s\n", cli->name, buff_out);

            // Handle commands
            if (strcmp(buff_out, "exit") == 0){
                snprintf(buff_out, BUFFER_SZ, "🔔 %s has left\n", cli->name);
                send_message_all(buff_out, cli->uid);
                leave_flag = 1;
            } 
            else if (strcmp(buff_out, "LIST") == 0) {
                get_online_users_list(buff_out, BUFFER_SZ);
                send(cli->sockfd, buff_out, strlen(buff_out), 0);
            }
            else if (buff_out[0] == '@') {
                // Private message: @username message
                char *space = strchr(buff_out, ' ');
                if (space != NULL) {
                    *space = '\0'; // Split at space
                    char *target_name = buff_out + 1; // Skip '@'
                    char *message = space + 1;
                    
                    client_t *target = find_client_by_name(target_name);
                    if (target != NULL && target->uid != cli->uid) {
                        // Format private messages
                        char private_msg[BUFFER_SZ];
                        snprintf(private_msg, BUFFER_SZ, "🔒 [PM from %s]: %s\n", cli->name, message);
                        send(target->sockfd, private_msg, strlen(private_msg), 0);
                        
                        snprintf(private_msg, BUFFER_SZ, "🔒 [PM to %s]: %s\n", target_name, message);
                        send(cli->sockfd, private_msg, strlen(private_msg), 0);
                        
                        // Save to database as private message
                        send_private_message(cli->name, target_name, message);
                    } else {
                        char error_msg[BUFFER_SZ];
                        snprintf(error_msg, BUFFER_SZ, "❌ User '%s' not found or not online\n", target_name);
                        send(cli->sockfd, error_msg, strlen(error_msg), 0);
                    }
                } else {
                    send(cli->sockfd, "❌ Usage: @username message\n", 28, 0);
                }
            }
            else {
                // Broadcast message (group chat)
                char message[BUFFER_SZ + NAME_LEN + 3];
                snprintf(message, sizeof(message), "%s: %s\n", cli->name, buff_out);
                send_message_all(message, cli->uid);
                save_message_to_db(cli->name, buff_out);
            }
        } else if (receive == 0){
            // Client disconnected
            snprintf(buff_out, BUFFER_SZ, "🔔 %s has disconnected\n", cli->name);
            send_message_all(buff_out, cli->uid);
            leave_flag = 1;
        } else {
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

    if (init_db("chat_users.db") != 0) {
        fprintf(stderr, "DB initialization failed\n");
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

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_addr.s_addr = inet_addr(ip);
    serv_addr.sin_port = htons(port);

    signal(SIGPIPE, SIG_IGN);

    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) < 0){
        perror("setsockopt");
        close(listenfd);
        return EXIT_FAILURE;
    }

    /* Bind */
    if(bind(listenfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("bind");
        close(listenfd);
        return EXIT_FAILURE;
    }

    /* Listen */
    if (listen(listenfd, 10) < 0) {
        perror("listen");
        close(listenfd);
        return EXIT_FAILURE;
    }

    printf("=== WELCOME TO THE CHATROOM ===\n");
    printf("Server listening on %s:%d\n", ip, port);

    while(1){
        socklen_t clilen = sizeof(cli_addr);
        connfd = accept(listenfd, (struct sockaddr*)&cli_addr, &clilen);
        if (connfd < 0){
            perror("accept");
            continue;
        }

        if(atomic_load(&cli_count) >= MAX_CLIENTS){
            printf("Max clients reached. Rejected connection.\n");
            close(connfd);
            continue;
        }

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

        queue_add(cli);
        atomic_fetch_add(&cli_count, 1);

        if(pthread_create(&tid, NULL, &handle_client, (void*)cli) != 0){
            perror("pthread_create");
            queue_remove(cli->uid);
            atomic_fetch_sub(&cli_count, 1);
            close(connfd);
            free(cli);
            continue;
        }

        usleep(100000);
    }

    close(listenfd);
    close_db();
    return EXIT_SUCCESS;
}
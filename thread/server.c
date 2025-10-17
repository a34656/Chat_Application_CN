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
/* Handle all communication with the client */
void *handle_client(void *arg){
    char buff_out[BUFFER_SZ];
    char command[32];
    int leave_flag = 0;

    client_t *cli = (client_t *)arg;
    pthread_detach(pthread_self());

    // Step 1: Ask client for command (LOGIN or REGISTER)
    if (send(cli->sockfd, "Enter command (LOGIN or REGISTER): ", 38, 0) <= 0) {
        leave_flag = 1;
    }

    // Receive command
    memset(command, 0, sizeof(command));
    if (recv(cli->sockfd, command, 32, 0) <= 0) {
        leave_flag = 1;
    }
    str_trim_lf(command, strlen(command));

    // Step 2: Get username and password
    char username[50], password[50];
    memset(username, 0, sizeof(username));
    memset(password, 0, sizeof(password));
    
    if (!leave_flag) {
        if (send(cli->sockfd, "Enter username: ", 16, 0) <= 0) {
            leave_flag = 1;
        }
        if (!leave_flag && recv(cli->sockfd, username, 50, 0) <= 0) {
            leave_flag = 1;
        }
        if (!leave_flag) str_trim_lf(username, strlen(username));
    }

    if (!leave_flag) {
        if (send(cli->sockfd, "Enter password: ", 16, 0) <= 0) {
            leave_flag = 1;
        }
        if (!leave_flag && recv(cli->sockfd, password, 50, 0) <= 0) {
            leave_flag = 1;
        }
        if (!leave_flag) str_trim_lf(password, strlen(password));
    }

    // Step 3: Register or login
    if (!leave_flag) {
        if (strncmp(command, "REGISTER", 8) == 0) {
            if (create_user(username, password) == 0) {
                send(cli->sockfd, "✅ Registration successful. Please LOGIN now.\n", 45, 0);
                leave_flag = 1;
            } else {
                send(cli->sockfd, "❌ Registration failed. Try again.\n", 35, 0);
                leave_flag = 1;
            }
        } else if (strncmp(command, "LOGIN", 5) == 0) {
            if (login_user(username, password) == 0) {
                strncpy(cli->name, logged_in_user.username, NAME_LEN - 1);
                cli->name[NAME_LEN - 1] = '\0';
                cli->uid = logged_in_user.id;
                
                // Send login success with instructions
                char welcome_msg[BUFFER_SZ];
                snprintf(welcome_msg, BUFFER_SZ, 
                    "✅ Login successful! Welcome %s\n"
                    "Commands:\n"
                    "  @username message - Send private message\n"
                    "  LIST - Show online users\n"
                    "  exit - Logout\n", 
                    cli->name);
                send(cli->sockfd, welcome_msg, strlen(welcome_msg), 0);
                
                // Notify others
                snprintf(buff_out, BUFFER_SZ, "🔔 %s has joined the chat\n", cli->name);
                send_message_all(buff_out, cli->uid);
                
            } else {
                send(cli->sockfd, "❌ Login failed. Disconnecting.\n", 32, 0);
                leave_flag = 1;
            }
        } else {
            send(cli->sockfd, "❌ Invalid command. Use LOGIN or REGISTER.\n", 42, 0);
            leave_flag = 1;
        }
    }

    // Main message handling loop
    while (!leave_flag){
        memset(buff_out, 0, BUFFER_SZ);
        ssize_t receive = recv(cli->sockfd, buff_out, BUFFER_SZ - 1, 0);
        
        if (receive > 0){
            buff_out[receive] = '\0';
            str_trim_lf(buff_out, strlen(buff_out));
            if (strlen(buff_out) == 0) continue;

            // Handle commands
            if (strcmp(buff_out, "exit") == 0){
                snprintf(buff_out, BUFFER_SZ, "🔔 %s has left\n", cli->name);
                send_message_all(buff_out, cli->uid);
                leave_flag = 1;
            } 
            else if (strcmp(buff_out, "LIST") == 0) {
                // List online users
                char **usernames = NULL;
                int count = 0;
                
                if (get_online_users(&usernames, &count) == 0 && count > 0) {
                    char list_msg[BUFFER_SZ] = "📋 Online users:\n";
                    for (int i = 0; i < count; i++) {
                        strncat(list_msg, usernames[i], BUFFER_SZ - strlen(list_msg) - 1);
                        strncat(list_msg, "\n", BUFFER_SZ - strlen(list_msg) - 1);
                        free(usernames[i]);
                    }
                    free(usernames);
                    send(cli->sockfd, list_msg, strlen(list_msg), 0);
                } else {
                    send(cli->sockfd, "No users online\n", 16, 0);
                }
            }
            else if (buff_out[0] == '@') {
                // Private message format: @username message
                char target_user[NAME_LEN];
                char private_msg[BUFFER_SZ];
                char *space = strchr(buff_out, ' ');
                
                if (space != NULL) {
                    // Extract target username and message
                    strncpy(target_user, buff_out + 1, space - buff_out - 1);
                    target_user[space - buff_out - 1] = '\0';
                    strcpy(private_msg, space + 1);
                    
                    // Find target client
                    client_t *target = find_client_by_name(target_user);
                    if (target != NULL && target->uid != cli->uid) {
                        // Format private message
                        char formatted_msg[BUFFER_SZ + NAME_LEN * 2];
                        snprintf(formatted_msg, sizeof(formatted_msg), 
                                "🔒 [PM from %s]: %s\n", cli->name, private_msg);
                        
                        // Send to target
                        send(target->sockfd, formatted_msg, strlen(formatted_msg), 0);
                        
                        // Send confirmation to sender
                        char confirm_msg[BUFFER_SZ];
                        snprintf(confirm_msg, sizeof(confirm_msg), 
                                "🔒 [PM to %s]: %s\n", target_user, private_msg);
                        send(cli->sockfd, confirm_msg, strlen(confirm_msg), 0);
                        
                        // Save to database
                        send_private_message(cli->name, target_user, private_msg);
                    } else {
                        char error_msg[BUFFER_SZ];
                        snprintf(error_msg, sizeof(error_msg), 
                                "❌ User '%s' not found or not online\n", target_user);
                        send(cli->sockfd, error_msg, strlen(error_msg), 0);
                    }
                } else {
                    send(cli->sockfd, "❌ Usage: @username message\n", 28, 0);
                }
            }
            else {
                // Group message (original functionality)
                char message[BUFFER_SZ + NAME_LEN + 3];
                snprintf(message, sizeof(message), "%s: %s\n", cli->name, buff_out);
                printf("%s", message);

                // Save to DB (as group message)
                save_message_to_db(cli->name, buff_out);

                // Broadcast to all clients
                send_message_all(message, cli->uid);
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

/* Find client by username */

int main(int argc, char **argv){
    if(argc != 2){
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (init_db("chat_users.db") != 0) 
    {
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
    printf("Server listening on %s:%d\n", ip, port);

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
    close_db();
    return EXIT_SUCCESS;
}
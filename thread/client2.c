#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#define LENGTH 2048
#define NAME_LEN 32
#define BUFFER_SZ 2048

volatile sig_atomic_t flag = 0;
volatile sig_atomic_t logged_in = 0;
int sockfd = 0;
char name[NAME_LEN];

void str_overwrite_stdout() {
    printf("\r> ");
    fflush(stdout);
}

void str_trim_lf (char* arr, int length) {
    for (int i = 0; i < length; i++) {
        if (arr[i] == '\n' || arr[i] == '\r') {
            arr[i] = '\0';
            break;
        }
    }
}

void catch_ctrl_c_and_exit(int sig) {
    flag = 1;
    // close the socket to interrupt blocking recv/send
    if (sockfd) close(sockfd);
}

void *send_msg_handler(void *arg) {
    char message[LENGTH] = {};
    char buffer[LENGTH + NAME_LEN] = {};

    // Wait until logged in
    while (!logged_in && !flag) {
        sleep(1);
    }

    while(!flag) {
        str_overwrite_stdout();
        if (!fgets(message, LENGTH, stdin)) {
            break;
        }
        str_trim_lf(message, LENGTH);

        if (strcmp(message, "exit") == 0) {
            break;
        } else if (strlen(message) == 0) {
            continue;
        } else {
            // Send the message directly (server will prefix with name)
            if (send(sockfd, message, strlen(message), 0) < 0) {
                perror("send");
                break;
            }
        }

        memset(message, 0, LENGTH);
        memset(buffer, 0, LENGTH + NAME_LEN);
    }
    catch_ctrl_c_and_exit(2);
    return NULL;
}

void *recv_msg_handler(void *arg) {
    char message[LENGTH] = {};
    while (!flag) {
        ssize_t receive = recv(sockfd, message, LENGTH - 1, 0);
        if (receive > 0) {
            message[receive] = '\0';
            
            // Check for login success
            if (strstr(message, "LOGIN_SUCCESS") != NULL) {
                logged_in = 1;
                printf("Login successful! You can now start chatting.\n");
                str_overwrite_stdout();
            } else {
                printf("\r%s\n", message);
                str_overwrite_stdout();
            }
        } else if (receive == 0) {
            printf("\nServer closed connection\n");
            break;
        } else {
            // error
            perror("recv");
            break;
        }
        memset(message, 0, sizeof(message));
    }
    catch_ctrl_c_and_exit(2);
    return NULL;
}

int main(int argc, char **argv){
    if(argc != 2){
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *ip = "127.0.0.1";
    int port = atoi(argv[1]);

    signal(SIGINT, catch_ctrl_c_and_exit);

    struct sockaddr_in server_addr;

    /* Socket settings */
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0){
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    if(inet_pton(AF_INET, ip, &server_addr.sin_addr) <= 0){
        perror("inet_pton");
        close(sockfd);
        return EXIT_FAILURE;
    }

    // Connect to Server
    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1) {
        perror("connect");
        close(sockfd);
        return EXIT_FAILURE;
    }

    printf("Connected to server at %s:%d\n", ip, port);

    char buffer[BUFFER_SZ];

    // Read server prompt for LOGIN/REGISTER
    memset(buffer, 0, BUFFER_SZ);
    recv(sockfd, buffer, BUFFER_SZ, 0);
    printf("%s", buffer);
    
    // Get command from user
    memset(buffer, 0, BUFFER_SZ);
    fgets(buffer, BUFFER_SZ, stdin);
    str_trim_lf(buffer, BUFFER_SZ);
    send(sockfd, buffer, strlen(buffer), 0);

    // Username
    memset(buffer, 0, BUFFER_SZ);
    recv(sockfd, buffer, BUFFER_SZ, 0);
    printf("%s", buffer);
    memset(buffer, 0, BUFFER_SZ);
    fgets(buffer, BUFFER_SZ, stdin);
    str_trim_lf(buffer, BUFFER_SZ);
    send(sockfd, buffer, strlen(buffer), 0);

    // Password
    memset(buffer, 0, BUFFER_SZ);
    recv(sockfd, buffer, BUFFER_SZ, 0);
    printf("%s", buffer);
    memset(buffer, 0, BUFFER_SZ);
    fgets(buffer, BUFFER_SZ, stdin);
    str_trim_lf(buffer, BUFFER_SZ);
    send(sockfd, buffer, strlen(buffer), 0);

    printf("=== WELCOME TO THE CHATROOM ===\n");

    pthread_t send_msg_thread;
    if(pthread_create(&send_msg_thread, NULL, &send_msg_handler, NULL) != 0){
        perror("pthread_create send");
        close(sockfd);
        return EXIT_FAILURE;
    }

    pthread_t recv_msg_thread;
    if(pthread_create(&recv_msg_thread, NULL, &recv_msg_handler, NULL) != 0){
        perror("pthread_create recv");
        close(sockfd);
        return EXIT_FAILURE;
    }

    while (1){
        if(flag){
            printf("\nBye\n");
            break;
        }
        sleep(1);
    }

    close(sockfd);
    return EXIT_SUCCESS;
}
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define LENGTH 2048

volatile sig_atomic_t flag = 0;
int sockfd = 0;
char name[32];

void str_overwrite_stdout() {
    printf("%s", "> ");
    fflush(stdout);
}

void str_trim_lf (char* arr, int length) {
    for (int i = 0; i < length; i++) {
        if (arr[i] == '\n') {
            arr[i] = '\0';
            break;
        }
    }
}

void catch_ctrl_c_and_exit(int sig) {
    flag = 1;
}

void send_msg_handler() {
    char message[LENGTH] = {};
    char buffer[LENGTH + 32] = {};

    while(1) {
        str_overwrite_stdout();
        fgets(message, LENGTH, stdin);
        str_trim_lf(message, LENGTH);

        if (strcmp(message, "exit") == 0) {
            break;
        } else {
            sprintf(buffer, "%s: %s\n", name, message);
            send(sockfd, buffer, strlen(buffer), 0);
        }

        bzero(message, LENGTH);
        bzero(buffer, LENGTH + 32);
    }
    catch_ctrl_c_and_exit(2);
}

void recv_msg_handler() {
    char message[LENGTH] = {};
    while (1) {
        int receive = recv(sockfd, message, LENGTH, 0);
        if (receive > 0) {
            printf("%s", message);
            str_overwrite_stdout();
        } else if (receive == 0) {
            break;
        } else {
            // error
        }
        memset(message, 0, sizeof(message));
    }
}

int login_or_register() {
    int choice;
    char username[50], password[50], response[100];

    printf("\n=== MENU ===\n");
    printf("1. Login\n");
    printf("2. Register\n");
    printf("Choice: ");
    scanf("%d", &choice);
    getchar(); // consume newline

    send(sockfd, &choice, sizeof(choice), 0);

    printf("Enter username: ");
    scanf("%s", username);
    printf("Enter password: ");
    scanf("%s", password);

    int len = strlen(username) + 1;
    send(sockfd, &len, sizeof(len), 0);
    send(sockfd, username, len, 0);

    len = strlen(password) + 1;
    send(sockfd, &len, sizeof(len), 0);
    send(sockfd, password, len, 0);

    recv(sockfd, response, sizeof(response), 0);

    if (strcmp(response, "OK") == 0) {
        printf("✅ Success!\n");
        return 1; // proceed to chat
    } else {
        printf("❌ Failed: %s\n", response);
        return 0;
        exit(EXIT_FAILURE);
    }
}

void start_chatroom() {
    printf("Please enter your display name: ");
    getchar(); // clear buffer
    fgets(name, 32, stdin);
    str_trim_lf(name, strlen(name));

    if (strlen(name) > 32 || strlen(name) < 2) {
        printf("Name must be 2–30 chars.\n");
        exit(EXIT_FAILURE);
    }

    send(sockfd, name, 32, 0);

    printf("\n=== WELCOME TO THE CHATROOM ===\n");

    pthread_t send_msg_thread, recv_msg_thread;

    if (pthread_create(&send_msg_thread, NULL, (void *)send_msg_handler, NULL) != 0) {
        printf("ERROR: pthread send\n");
        exit(EXIT_FAILURE);
    }

    if (pthread_create(&recv_msg_thread, NULL, (void *)recv_msg_handler, NULL) != 0) {
        printf("ERROR: pthread recv\n");
        exit(EXIT_FAILURE);
    }

    while (1) {
        if (flag) {
            printf("\nBye\n");
            break;
        }
    }
}

int main(int argc, char **argv) {
    if (argc != 2) {
        printf("Usage: %s <port>\n", argv[0]);
        return EXIT_FAILURE;
    }

    char *ip = "127.0.0.1";
    int port = atoi(argv[1]);

    signal(SIGINT, catch_ctrl_c_and_exit);

    struct sockaddr_in server_addr;
    sockfd = socket(AF_INET, SOCK_STREAM, 0);
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(ip);
    server_addr.sin_port = htons(port);

    if (connect(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        printf("❌ ERROR: connect\n");
        return EXIT_FAILURE;
    }

    // Loop menu until success
    while (!login_or_register()) {
        printf("Try again...\n");
    }

    // Start chat only if login/register succeeded
    start_chatroom();

    close(sockfd);
    return EXIT_SUCCESS;
}
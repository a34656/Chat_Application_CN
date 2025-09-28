#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 8080
#define BUFFER_SIZE 1024

int main() 
{
    int sock = 0;
    struct sockaddr_in serv_addr;
    char buffer[BUFFER_SIZE] = {0};
    const char *hello = "Hello from client";

    // Creating socket file descriptor
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        printf("\n Socket creation error \n");
        return -1;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);

    // Converting IPv4 and IPv6 addresses from text to binary form
    if (inet_pton(AF_INET, "127.0.0.1", &serv_addr.sin_addr) <= 0) {
        printf("\nInvalid address/ Address not supported \n");
        return -1;
    }

    // Connecting to the server
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\nConnection Failed \n");
        return -1;
    }

    // // Sending a message to the server
    // send(sock, hello, strlen(hello), 0);
    // printf("Hello message sent\n");

    // // Reading the server's response
    // read(sock, buffer, BUFFER_SIZE);
    // printf("Message from server: %s\n", buffer);

    // // Closing the socket
    // close(sock);

    while (1) 
    {
        char input[BUFFER_SIZE];
        printf("Enter message: ");
        fgets(input, BUFFER_SIZE, stdin);

        // Remove newline
        input[strcspn(input, "\n")] = 0;

        send(sock, input, strlen(input), 0);

        if (strncmp(input, "exit", 4) == 0) {
            printf("Exiting chat...\n");
            break;
        }

        memset(buffer, 0, BUFFER_SIZE);
        int valread = read(sock, buffer, BUFFER_SIZE);
        if (valread > 0)
            printf("Message from server: %s\n", buffer);
        else {
            printf("Server disconnected.\n");
            break;
        }
    }
    close(sock);

    return 0;
}
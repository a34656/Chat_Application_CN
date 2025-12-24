#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 8080
#define BUFFER_SIZE 1024

int main() 
{
    int server_fd, client_socket;
    struct sockaddr_in address;
    char buffer[BUFFER_SIZE];
    
    // Create socket
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) 
    {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    // Setup server address
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    // Bind and listen
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    if (listen(server_fd, 3) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d...\n", PORT);

    // Accept client connection
    client_socket = accept(server_fd, NULL, NULL);
    if (client_socket < 0) 
    {
        perror("accept");
        exit(EXIT_FAILURE);
    }

    printf("Client connected!\n");

    // Chat loop
    while (1) 
    {
        // Receive message from client
        memset(buffer, 0, BUFFER_SIZE);
        if (read(client_socket, buffer, BUFFER_SIZE) <= 0) {
            printf("Client disconnected.\n");
            break;
        }

        if (strcmp(buffer, "exit") == 0) {
            printf("Client exited.\n");
            break;
        }

        printf("Client: %s\n", buffer);

        // Send response
        printf("You: ");
        fgets(buffer, BUFFER_SIZE, stdin);
        buffer[strcspn(buffer, "\n")] = 0;
        
        send(client_socket, buffer, strlen(buffer), 0);
        
        if (strcmp(buffer, "exit") == 0) {
            printf("Closing server...\n");
            break;
        }
    }

    close(client_socket);
    close(server_fd);
    return 0;
}
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#define BUFFER_SIZE 4096
#define PORT 4221

ssize_t send_all(int sockfd, const char *buffer, size_t length) 
{
    size_t total_sent = 0;
    while (total_sent < length) 
    {
        ssize_t sent = send(sockfd, buffer + total_sent, length - total_sent, 0);
        if (sent <= 0) return -1;
        total_sent += sent;
    }
    return total_sent;
}

void send_file_response(int client_fd, const char *filename)
{
    FILE *fp = fopen(filename, "r");
    if (!fp) 
    {
        const char *not_found = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n\r\nFile not found\n";
        send_all(client_fd, not_found, strlen(not_found));
        return;
    }

    char file_buffer[BUFFER_SIZE];
    size_t bytes_read = fread(file_buffer, 1, BUFFER_SIZE, fp);
    fclose(fp);

    char header[256];
    snprintf(header, sizeof(header),
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: text/plain\r\n"
             "Content-Length: %zu\r\n"
             "\r\n",
             bytes_read);

    send_all(client_fd, header, strlen(header));
    send_all(client_fd, file_buffer, bytes_read);
}


int main() {
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("Socket creation failed");
        return 1;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt failed");
        return 1;
    }

    struct sockaddr_in serv_addr = { .sin_family = AF_INET,
                                     .sin_port = htons(PORT),
                                     .sin_addr = { htonl(INADDR_ANY) } };

    if (bind(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0) {
        perror("Bind failed");
        return 1;
    }

    if (listen(server_fd, 5) != 0) {
        perror("Listen failed");
        return 1;
    }

    printf("Server listening on port %d...\n", PORT);

    while (1) 
    {
        struct sockaddr_in client_addr;
        socklen_t client_addr_len = sizeof(client_addr);
        int client_fd = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);
        if (client_fd == -1) {
            perror("Accept failed");
            continue;
        }

        char read_buffer[BUFFER_SIZE] = {0};
        ssize_t status_read = recv(client_fd, read_buffer, BUFFER_SIZE - 1, 0);
        if (status_read <= 0) {
            close(client_fd);
            continue;
        }

        printf("Request:\n%s\n", read_buffer);

        // Auto detect HTTP
        if (strncmp(read_buffer, "GET ", 4) == 0) {
            // Extract path
            char path[BUFFER_SIZE];
            sscanf(read_buffer, "GET %s", path);

            if (strcmp(path, "/") == 0) 
            {
                send_file_response(client_fd, "index.html\n");
            } 
            else 
            {
                send_file_response(client_fd, path + 1);
            }
        } 
        else 
        {
            // Raw TCP mode
            const char *msg = "Welcome via raw TCP!\n";
            send_all(client_fd, msg, strlen(msg));
        }

        close(client_fd);
    }

    close(server_fd);
    return 0;
}
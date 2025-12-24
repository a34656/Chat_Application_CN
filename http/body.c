#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#define BUFFER_SIZE 1024
#define PORT 4221

int main() 
{
    // Disable output buffering
    setbuf(stdout, NULL);
    setbuf(stderr, NULL);

    int server_fd, client_addr_len;
    struct sockaddr_in client_addr;

    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd == -1) {
        printf("Socket creation failed: %s...\n", strerror(errno));
        return 1;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        printf("SO_REUSEADDR failed: %s \n", strerror(errno));
        return 1;
    }

    struct sockaddr_in serv_addr = { .sin_family = AF_INET,
                                     .sin_port = htons(PORT),
                                     .sin_addr = { htonl(INADDR_ANY) },};

    if (bind(server_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) != 0) {
        printf("Bind failed: %s \n", strerror(errno));
        return 1;
    }

    int connection_backlog = 5;
    if (listen(server_fd, connection_backlog) != 0) 
    {
        printf("Listen failed: %s \n", strerror(errno));
        return 1;
    }

    printf("Server listening on port %d...\n", PORT);

    client_addr_len = sizeof(client_addr);
    int id = accept(server_fd, (struct sockaddr *)&client_addr, &client_addr_len);
    if (id == -1) 
    {
        printf("Accept failed: %s \n", strerror(errno));
        return 1;
    }

    printf("Client connected\n");

    char read_buffer[BUFFER_SIZE] = {0};
    ssize_t status_read = recv(id, read_buffer, BUFFER_SIZE - 1, 0);
    if (status_read == -1) 
    {
        printf("Receiving data failed: %s\n", strerror(errno));
        close(id);
        close(server_fd);
        return 1;
    }

    printf("Received %ld bytes\n", status_read);
    printf("Request:\n%s\n", read_buffer);

    const char *write_buffer;
    /*char *strstr(const char *__haystack, const char *__needle)
The strstr function in C++ searches for the first occurrence of the substring specified by __needle within the string __haystack. 
It returns a pointer to the beginning of the located substring, or nullptr if the substring is not foun*/
    // --- Auto detection ---
    if (strncmp(read_buffer, "GET ", 4) == 0 || strncmp(read_buffer, "POST ", 5) == 0) {
        // Treat as HTTP
        if (strstr(read_buffer, "GET / ") != NULL) 
        {
            write_buffer = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\nWelcome via HTTP!";
        }
        else if (strstr(read_buffer, "GET /hello") == 0) 
        {
                write_buffer = "<html><body><h1>Hello World!</h1></body></html>"; 
        }
        else 
        {
            write_buffer = "HTTP/1.1 404 Not Found\r\nContent-Type: text/plain\r\n\r\nPage not found";
        }
    } 
    else 
    {
        // Treat as raw TCP
        write_buffer = "Welcome via raw TCP!";
    }

    // Send response
    ssize_t status_write = send(id, write_buffer, strlen(write_buffer), 0);
    if (status_write == -1) {
        printf("Sending failed: %s\n", strerror(errno));
    } else {
        printf("Sent %ld bytes\n", status_write);
    }

    close(id);
    close(server_fd);
    return 0;
}




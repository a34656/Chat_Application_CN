#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>

#define BUFFER_SIZE 1024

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
	
	// Since the tester restarts your program quite often, setting SO_REUSEADDR
	// ensures that we don't run into 'Address already in use' errors
	int reuse = 1;
	if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
		printf("SO_REUSEADDR failed: %s \n", strerror(errno));
		return 1;
	}
	
	struct sockaddr_in serv_addr = { .sin_family = AF_INET ,
									 .sin_port = htons(4221),
									 .sin_addr = { htonl(INADDR_ANY) },
									};
	
	if (bind(server_fd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) != 0) {
		printf("Bind failed: %s \n", strerror(errno));
		return 1;
	}
	
	int connection_backlog = 5;
	if (listen(server_fd, connection_backlog) != 0) {
		printf("Listen failed: %s \n", strerror(errno));
		return 1;
	}
	
	printf("Waiting for a client to connect...\n");
	client_addr_len = sizeof(client_addr);
	
	int id = accept(server_fd, (struct sockaddr *) &client_addr, &client_addr_len);
	if (id == -1) 
    {
        printf("Accept failed: %s \n", strerror(errno));
        return 1;
    }
    printf("Client connected\n");
    // char response[] = 
    //     "HTTP/1.1 200 OK\r\n"
    //     "Content-Type: text/html\r\n"
    //     "Connection: close\r\n"
    //     "\r\n"
    //     "<html><body><h1>Hello from C Web Server!</h1></body></html>\r\n";

    /*Additional info
    char response[] =
    "HTTP/1.1 200 OK\r\n"
    "Content-Type: text/html\r\n"
    "Connection: keep-alive\r\n"
    "Keep-Alive: timeout=10, max=5\r\n"
    "\r\n"
    "<html><body><h1>Hello from Persistent C Server!</h1></body></html>\r\n";

    while (1) {
    char buffer[2048] = {0};
    int bytes = recv(id, buffer, sizeof(buffer) - 1, 0);
    if (bytes <= 0) break; // client closed
    printf("Request:\n%s\n", buffer);
    send(id, response, strlen(response), 0);
}
close(id);
To keep the connection alive, and for multiple requests from diffrent http servers
*/

    // send(id, response, strlen(response), 0);
    // close(id);

    // Parse the actual HTTP request line
    char read_buffer[BUFFER_SIZE] = {0};
    ssize_t status_read = recv(id, read_buffer, BUFFER_SIZE - 1, 0);
    /*ssize_t recv(int __fd, void *__buf, size_t __n, int __flags)
    Read N bytes into BUF from socket FD.
    Returns the number read or -1 for errors.

    This function is a cancellation point and therefore not marked with
    __THROW.*/
    if (status_read == -1) 
    {
        printf("Receiving data from client failed: %s \n", strerror(errno));
        close(id);
        close(server_fd);
        return 1;
    }

    printf("Received %ld bytes from client\n", status_read);
    printf("Request: %s\n", read_buffer);

    // Determine response based on request
    const char *write_buffer;
    if (strstr(read_buffer, "GET / ") != NULL || strstr(read_buffer, "GET / HTTP/1.1") != NULL) 
    {
        write_buffer = "HTTP/1.1 200 OK\r\n\r\nWelcome!";
    } 
    else 
    {
        write_buffer = "HTTP/1.1 404 Not Found\r\n\r\nPage not found";
    }

    // Send response to client
    ssize_t status_write = send(id, write_buffer, strlen(write_buffer), 0);
    if (status_write == -1) 
    {
        printf("Sending data to client failed: %s \n", strerror(errno));
        close(id);
        close(server_fd);
        return 1;
    }

    printf("Sent %ld bytes to client\n", status_write);
    
    // Close connections
    close(id);
    close(server_fd);
	return 0;
}
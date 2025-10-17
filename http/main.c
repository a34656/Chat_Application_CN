#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <zlib.h>
#include <pthread.h>

#define BUFFER_SIZE 1024
#define PORT 4221

// HTTP status codes
#define HTTP_200 "HTTP/1.1 200 OK\r\n"
#define HTTP_201 "HTTP/1.1 201 Created\r\n"
#define HTTP_404 "HTTP/1.1 404 Not Found\r\n"
#define HTTP_400 "HTTP/1.1 400 Bad Request\r\n"

typedef struct {
    int client_fd;
    char *directory;  // For file operations
} client_data_t;

void send_response(int client_fd, const char *status, const char *details) {
    char response[BUFFER_SIZE * 2];
    
    if (details && strlen(details) > 0) {
        snprintf(response, sizeof(response),
                "%sContent-Type: text/plain\r\nContent-Length: %zu\r\n\r\n%s",
                status, strlen(details), details);
    } else {
        snprintf(response, sizeof(response), "%s\r\n\r\n", status);
    }
    
    send(client_fd, response, strlen(response), 0);
}

int gzip_compress(const char *source, size_t source_len, char *dest, size_t dest_len) {
    if (!source || source_len == 0) return 0;
    
    z_stream strm = {0};
    int ret = deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 
                          15 + 16, 8, Z_DEFAULT_STRATEGY);
    if (ret != Z_OK) return -1;

    strm.avail_in = source_len;
    strm.next_in = (Bytef *)source;
    strm.avail_out = dest_len;
    strm.next_out = (Bytef *)dest;

    ret = deflate(&strm, Z_FINISH);
    if (ret != Z_STREAM_END) {
        deflateEnd(&strm);
        return -1;
    }

    size_t compressed_size = dest_len - strm.avail_out;
    deflateEnd(&strm);
    return compressed_size;
}

int accepts_gzip(const char *request) {
    char *accept_encoding = strstr(request, "Accept-Encoding:");
    if (!accept_encoding) return 0;
    
    // Look for "gzip" in the Accept-Encoding header
    char *gzip_pos = strstr(accept_encoding, "gzip");
    return (gzip_pos != NULL);
}

void send_compressed_response(int client_fd, const char *status, const char *content) {
    if (!content) content = "";
    
    char compressed[BUFFER_SIZE];
    int compressed_size = gzip_compress(content, strlen(content), compressed, sizeof(compressed));
    
    if (compressed_size > 0) {
        char headers[BUFFER_SIZE];
        snprintf(headers, sizeof(headers),
                "%sContent-Encoding: gzip\r\nContent-Type: text/plain\r\nContent-Length: %d\r\n\r\n",
                status, compressed_size);
        
        send(client_fd, headers, strlen(headers), 0);
        send(client_fd, compressed, compressed_size, 0);
    } else {
        // Fallback to uncompressed
        send_response(client_fd, status, content);
    }
}

void handle_echo(int client_fd, const char *path, int use_gzip) {
    // Extract content after "/echo/"
    const char *echo_content = path + 6; // Skip "/echo/"
    
    if (use_gzip) {
        send_compressed_response(client_fd, HTTP_200, echo_content);
    } else {
        send_response(client_fd, HTTP_200, echo_content);
    }
}

void handle_user_agent(int client_fd, const char *request, int use_gzip) {
    char *user_agent_start = strstr(request, "User-Agent: ");
    if (!user_agent_start) {
        send_response(client_fd, HTTP_400, "No User-Agent header");
        return;
    }
    
    user_agent_start += 12; // Skip "User-Agent: "
    char *user_agent_end = strstr(user_agent_start, "\r\n");
    if (!user_agent_end) {
        send_response(client_fd, HTTP_400, "Invalid User-Agent header");
        return;
    }
    
    char user_agent[256];
    size_t agent_len = user_agent_end - user_agent_start;
    strncpy(user_agent, user_agent_start, agent_len);
    user_agent[agent_len] = '\0';
    
    if (use_gzip) {
        send_compressed_response(client_fd, HTTP_200, user_agent);
    } else {
        send_response(client_fd, HTTP_200, user_agent);
    }
}

void handle_file_get(int client_fd, const char *filename) {
    FILE *file = fopen(filename, "r");
    if (!file) {
        send_response(client_fd, HTTP_404, "File not found");
        return;
    }
    
    char content[BUFFER_SIZE];
    size_t bytes_read = fread(content, 1, sizeof(content) - 1, file);
    content[bytes_read] = '\0';
    fclose(file);
    
    // For files, we send as application/octet-stream
    char response[BUFFER_SIZE * 2];
    snprintf(response, sizeof(response),
            "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: %zu\r\n\r\n%s",
            bytes_read, content);
    send(client_fd, response, strlen(response), 0);
}

void handle_file_post(int client_fd, const char *filename, const char *request) {
    char *body_start = strstr(request, "\r\n\r\n");
    if (!body_start) {
        send_response(client_fd, HTTP_400, "No request body");
        return;
    }
    body_start += 4; // Skip "\r\n\r\n"
    
    FILE *file = fopen(filename, "w");
    if (!file) {
        send_response(client_fd, HTTP_400, "Cannot create file");
        return;
    }
    
    fprintf(file, "%s", body_start);
    fclose(file);
    
    send_response(client_fd, HTTP_201, "File created");
}

void handle_request(int client_fd, const char *request) {
    printf("Processing request...\n");
    
    // Parse method and path from request
    char method[16], path[256], protocol[16];
    if (sscanf(request, "%15s %255s %15s", method, path, protocol) != 3) {
        send_response(client_fd, HTTP_400, "Invalid request");
        return;
    }
    
    int use_gzip = accepts_gzip(request);
    
    printf("Method: %s, Path: %s\n", method, path);
    
    if (strcmp(path, "/") == 0) {
        // Root path
        if (use_gzip) {
            send_compressed_response(client_fd, HTTP_200, "Welcome!");
        } else {
            send_response(client_fd, HTTP_200, "Welcome!");
        }
    }
    else if (strncmp(path, "/echo/", 6) == 0 && strcmp(method, "GET") == 0) {
        handle_echo(client_fd, path, use_gzip);
    }
    else if (strcmp(path, "/user-agent") == 0 && strcmp(method, "GET") == 0) {
        handle_user_agent(client_fd, request, use_gzip);
    }
    else if (strncmp(path, "/files/", 7) == 0) {
        const char *filename = path + 7; // Skip "/files/"
        
        if (strcmp(method, "GET") == 0) {
            handle_file_get(client_fd, filename);
        }
        else if (strcmp(method, "POST") == 0) {
            handle_file_post(client_fd, filename, request);
        }
        else {
            send_response(client_fd, HTTP_400, "Method not allowed");
        }
    }
    else {
        send_response(client_fd, HTTP_404, "Not found");
    }
}

void* client_handler(void* arg) {
    client_data_t *data = (client_data_t*)arg;
    int client_fd = data->client_fd;
    
    char request[BUFFER_SIZE] = {0};
    ssize_t bytes_read = recv(client_fd, request, sizeof(request) - 1, 0);
    
    if (bytes_read > 0) {
        request[bytes_read] = '\0';
        handle_request(client_fd, request);
    }
    
    close(client_fd);
    free(data);
    return NULL;
}

int main(int argc, char *argv[]) {
    setbuf(stdout, NULL);
    
    // Parse command line arguments for directory
    char *directory = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--directory") == 0 && i + 1 < argc) {
            directory = argv[i + 1];
            printf("Serving files from: %s\n", directory);
            break;
        }
    }

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        perror("Socket creation failed");
        return 1;
    }

    int reuse = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
        perror("setsockopt failed");
        close(server_fd);
        return 1;
    }

    struct sockaddr_in serv_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };

    if (bind(server_fd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Bind failed");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 10) < 0) {
        perror("Listen failed");
        close(server_fd);
        return 1;
    }

    printf("Server listening on port %d...\n", PORT);

    while (1) {
        int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            perror("Accept failed");
            continue;
        }

        printf("Client connected\n");

        // Create client data and start thread
        client_data_t *client_data = malloc(sizeof(client_data_t));
        client_data->client_fd = client_fd;
        client_data->directory = directory;

        pthread_t thread_id;
        if (pthread_create(&thread_id, NULL, client_handler, client_data) != 0) {
            perror("Thread creation failed");
            close(client_fd);
            free(client_data);
            continue;
        }
        
        pthread_detach(thread_id); // Don't wait for thread to finish
    }

    close(server_fd);
    return 0;
}
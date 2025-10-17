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


void send_response(int client_fd,const char *status, const char *details)
{
    char response[BUFFER_SIZE];
    
    if (details) {
        snprintf(response, sizeof(response),
                "%s\r\nContent-Length: %zu\r\n\r\n%s",
                status, strlen(details), details);
    } else {
        snprintf(response, sizeof(response), "%s\r\n\r\n", status);
    }
    
    send(client_fd, response, strlen(response), 0);
}

int gzip_compress(const char *source, size_t source_len, char *dest, size_t dest_len) 
{
    z_stream strm;
    int ret;
    
    // Initialize zlib stream
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;
    strm.avail_in = source_len;
    strm.next_in = (Bytef *)source;
    strm.avail_out = dest_len;
    strm.next_out = (Bytef *)dest;
    
    // Initialize deflate for gzip compression
    ret = deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 
                      15 + 16, 8, Z_DEFAULT_STRATEGY); // 15+16 for gzip header/trailer
    
                      if (ret != Z_OK) {
                          return -1;
    }
    
    // Compress the data
    ret = deflate(&strm, Z_FINISH);
    if (ret != Z_STREAM_END) {
        deflateEnd(&strm);
        return -1;
    }
    
    size_t compressed_size = strm.total_out;
    
    // Clean up
    deflateEnd(&strm);
    
    return compressed_size;
}

int accepts_gzip(const char *request) 
{
    char *accept_encoding = strstr(request, "Accept-Encoding:");
    if (!accept_encoding) 
    {
        return 0;
    }
    
    accept_encoding += strlen("Accept-Encoding: ");
    
    // Look for gzip in the encoding list
    if (strstr(accept_encoding, "gzip")) 
    {
        return 1;
    }
    
    return 0;
}

void send_response_with_encoding(int client_fd, const char *status, const char *details, int use_gzip)
{
    if (use_gzip && details && strlen(details) > 0) {
        // Compress the body
        char compressed[BUFFER_SIZE];
        int compressed_size = gzip_compress(details, strlen(details), compressed, sizeof(compressed));
        
        if (compressed_size > 0) {
            // Successfully compressed - send with gzip headers
            char headers[BUFFER_SIZE];
            snprintf(headers, sizeof(headers),
            "%s\r\n"
                    "Content-Encoding: gzip\r\n"
                    "Content-Type: text/plain\r\n"
                    "Content-Length: %d\r\n"
                    "\r\n",
                    status, compressed_size);
            
                    // Send headers
                    send(client_fd, headers, strlen(headers), 0);
            // Send compressed body
            send(client_fd, compressed, compressed_size, 0);
            
            printf("Sent compressed response (%d bytes -> %d bytes)\n", (int)strlen(details), compressed_size);
            return;
        }
    }
    
    // Fallback: send uncompressed
    char response[BUFFER_SIZE];
    snprintf(response, sizeof(response),
            "%s\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: %zu\r\n"
            "\r\n"
            "%s",
            status, strlen(details), details);
    
    send(client_fd, response, strlen(response), 0);
}

char* get_user_agent(const char *request) 
{
    char *line = strstr(request, "User-Agent: ");
    if (!line) return NULL;
    
    line += 12; // Move past "User-Agent: "
    char *end = strstr(line, "\r\n");
    if (!end) return NULL;
    
    // Copy the User-Agent value
    static char agent[256];
    strncpy(agent, line, end - line);
    agent[end - line] = '\0';
    return agent;
}

void handle_echo(int client_fd, const char *request, int use_gzip)
{
    char *path_start = strstr(request, "GET /echo/")+ strlen("GET /echo/");\
    char *path_end = strstr(path_start, " "); 
    
    if(!path_end)
    {
        send_response(client_fd, "HTTP/1.1 400 Bad Request", "Invalid Echo Request");
        return;
    }

    char echo_content[BUFFER_SIZE];
    strncpy(echo_content, path_start, path_end - path_start);
    echo_content[path_end - path_start] = '\0';

    // send_response(client_fd, "HTTP/1.1 200 OK", echo_content);
    send_response_with_encoding(client_fd, "HTTP/1.1 200 OK", echo_content, use_gzip);
}

void handle_file_requests(int client_fd, const char *request)
{
    // char *path_start = strstr(request, "GET /files/") + strlen("GET /files/");
    // char *path_end = strstr(path_start, " ");

    // if(!path_end)
    // {
    //     send_response(client_fd, "HTTP/1.1 400 Bad Request", "Invalid File Request");
    //     return;
    // }
    // char filename[BUFFER_SIZE];
    // strncpy(filename, path_start, path_end - path_start);
    // filename[path_end - path_start] = '\0';

    
    // char filepath[BUFFER_SIZE];
    // snprintf(filepath, sizeof(filepath), "%s/%s", directory, filename);
    
    // FILE *fp = fopen(filename, "r");
    // if(!fp)
    // {
    //     send_response(client_fd, "HTTP/1.1 404 Not Found", "File not found");
    //     return;
    // }

    // // char file_content[BUFFER_SIZE];
    // // size_t bytes_file = fread(file_content, 1, sizeof(file_content), fp);
    // // fclose(fp);

    // fseek(fp, 0, SEEK_END);
    // long file_size = ftell(fp);
    // fseek(fp, 0, SEEK_SET);
    
    // // Read entire file
    // char *file_content = malloc(file_size + 1);
    // if (!file_content) {
    //     fclose(fp);
    //     send_response(client_fd, "HTTP/1.1 500 Internal Error", "Memory allocation failed");
    //     return;
    // }

    // size_t bytes_read = fread(file_content, 1, file_size, fp);
    // file_content[bytes_read] = '\0';
    // fclose(fp);
    
    // // For binary files, we need to send raw data
    // if (bytes_read > 0) 
    // {
        //     // Build custom response for binary data
        //     char response[BUFFER_SIZE * 2];
        //     snprintf(response, sizeof(response),
        //             "HTTP/1.1 200 OK\r\n"
        //             "Content-Type: application/octet-stream\r\n"
        //             "Content-Length: %zu\r\n"
    //             "\r\n", bytes_read);
    
    //     // Send headers
    //     send(client_fd, response, strlen(response), 0);
    //     // Send file content
    //     send(client_fd, file_content, bytes_read, 0);
    // } else {
        //     send_response(client_fd, "HTTP/1.1 200 OK", "");
    // }

    // free(file_content);
     char *path_start = strstr(request, "GET /files/") + strlen("GET /files/");
    char *path_end = strstr(path_start, " ");

    if(!path_end) {
        send_response(client_fd, "HTTP/1.1 400 Bad Request", "Invalid File Request");
        return;
    }

    char filename[BUFFER_SIZE];
    strncpy(filename, path_start, path_end - path_start);
    filename[path_end - path_start] = '\0';
    
    FILE *fp = fopen(filename, "r");
    if(!fp) {
        send_response(client_fd, "HTTP/1.1 404 Not Found", "File not found");
        return;
    }

    char file_content[BUFFER_SIZE];
    size_t bytes_read = fread(file_content, 1, sizeof(file_content) - 1, fp);
    file_content[bytes_read] = '\0';
    fclose(fp);
    
    send_response(client_fd, "HTTP/1.1 200 OK", file_content);
    
}

void handle_post_requests(int client_fd, const char *request)
{
    char *path_start = strstr(request, "POST /files") + strlen("POST /files/");
    char *path_end = strstr(path_start," ");

    if(!path_end)
    {
        send_response(client_fd, "HTTP/1.1 400 Bad Request", "Invalid POST Request");
        return;
    }
    
    char filename[BUFFER_SIZE];
    strncpy(filename, path_start, path_end - path_start);
    filename[path_end - path_start] = '\0';

    char *body_start = strstr(request, "\r\n\r\n");
    if (!body_start) 
    {
        send_response(client_fd, "HTTP/1.1 400 Bad Request", "No body in request");
        return;
    }
    body_start += 4;

    FILE *fp = fopen(filename, "w");
    if(!fp) 
    {
        send_response(client_fd, "HTTP/1.1 500 Internal Error", "Could not create file");
        return;
    }

    /*char *cl_header = strstr(request, "Content-Length:");
    int content_length = 0;
    if (cl_header) {
    int sscanf(const char *str, const char *format, ...);
        sscanf(cl_header, "Content-Length: %d", &content_length);
    }
    fwrite(body_start, 1, content_length, fp);*/
    fprintf(fp, "%s", body_start);
    fclose(fp);

    send_response(client_fd, "HTTP/1.1 201 Created", "File created successfully");

}

void handle_request(int client_fd, const char *request)
{
    printf("Processing Request...\n");
    
    int use_gzip = accepts_gzip(request);
    if (use_gzip) 
    {
        printf("Client accepts gzip encoding\n");
    }
    
    if(strstr(request, "GET /user-agent"))
    {
        char *user_agent = strstr(request, "User-Agent: ");
        if(user_agent)
        {
            // send_response(client_fd, "HTTP/1.1 200 OK", user_agent);
            send_response_with_encoding(client_fd, "HTTP/1.1 200 OK", user_agent, use_gzip);
        }
        else 
        {
            // send_response(client_fd, "HTTP/1.1 400 Bad Request", "No User-Agent found");
            send_response_with_encoding(client_fd, "HTTP/1.1 400 Bad Request", "No User-Agent found", use_gzip);
        }
    }
    else if(strstr(request, "GET /echo"))
    {
        handle_echo(client_fd, request, use_gzip);
    }
    else if(strstr(request, "GET /files/"))
    {
        handle_file_requests(client_fd, request);
    }
    else if(strstr(request, "POST /files"))
    {
        handle_post_requests(client_fd, request);
    }
    else if(strstr(request, "GET /")!= NULL || strstr(request, "GET / HTTP/1.1"))
    {
        // send_response(client_fd, "HTTP/1.1 200 OK", "Welcome!");
        send_response_with_encoding(client_fd, "HTTP/1.1 200 OK", "Welcome!", use_gzip);
    }
    else 
    {
        // send_response(client_fd, "HTTP/1.1 404 Not Found", "Page not found");
        send_response_with_encoding(client_fd, "HTTP/1.1 404 Not Found", "Page not found", use_gzip);
    }
}

void *client_handler(void *arg) {
    int client_fd = *(int *)arg;
    free(arg);  // free memory allocated in main()

    char read_buffer[BUFFER_SIZE];
    while (1) {
        memset(read_buffer, 0, sizeof(read_buffer));
        ssize_t status_read = recv(client_fd, read_buffer, BUFFER_SIZE - 1, 0);

        if (status_read <= 0) {
            break; // client closed connection
        }

        printf("Request:\n%s\n", read_buffer);
        handle_request(client_fd, read_buffer);
    }

    close(client_fd);
    return NULL;
}

int main()
{
    setbuf(stdout, NULL);

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if(server_fd < 0)
    {
        perror("Socket creation failed");
        return 1;
    }

    int reuse = 1;
    if(setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0)
    {
        perror("setsockopt failed");
        return 1;  
    }

    struct sockaddr_in serv_addr = { .sin_family = AF_INET,
        .sin_port = htons(PORT),
        .sin_addr = { htonl(INADDR_ANY) } };
        
    if(bind(server_fd, (struct sock_addr *)&serv_addr, sizeof(serv_addr)) < 0)
    {
        perror("Bind failed");
        return 1;
    }
    
    if (listen(server_fd, 5) < 0)
    {
        perror("Listen failed");
        return 1;
    }
    
    printf("Server listening on port %d...\n", PORT);

    int client_fd = accept(server_fd, NULL, NULL);
    if(client_fd < 0)
    {
        perror("Accept failed");
        return 1;
    }

    printf("Client connected\n");
    
    // char request[BUFFER_SIZE] = {0};
    // ssize_t bytes_read = recv(client_fd, request, BUFFER_SIZE - 1, 0);

    // if(bytes_read > 0)
    // {
    //     handle_request(client_fd, request);
    // }

    // close(client_fd);

    // while (1) 
    // {
    //     char read_buffer[BUFFER_SIZE] = {0};
    //     ssize_t status_read = recv(client_fd, read_buffer, BUFFER_SIZE - 1, 0);

    //     if (status_read <= 0) 
    //     {
    //         // Client closed connection or error
    //         break;
    //     }

    //     printf("Request: %s\n", read_buffer);

    //     // Call your handler functions (echo, user-agent, files, etc.)
    //     handle_request(client_fd, read_buffer);
    // }
    // close(client_fd);
    // close(server_fd);

    while (1) {
        int *client_fd = malloc(sizeof(int));
        *client_fd = accept(server_fd, NULL, NULL);
        if (*client_fd < 0) {
            perror("Accept failed");
            free(client_fd);
            continue;
        }

        printf("Client connected\n");

        pthread_t tid;
        pthread_create(&tid, NULL, client_handler, client_fd);
        pthread_detach(tid);  // auto cleanup when thread exits
    }

    close(server_fd);
    return 0;
}
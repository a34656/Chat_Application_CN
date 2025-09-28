// #include <stdio.h>
// #include <stdlib.h>
// #include <string.h>
// #include <unistd.h>
// #include <arpa/inet.h>
// #include <sys/socket.h>
// #include <sys/types.h>
// #include <sys/select.h>
// #include <netinet/in.h>
// #include <errno.h>

// #define PORT 8888
// #define MAX_CLIENTS 30
// #define BUFFER_SIZE 1024

// int main()
// {
//     int server_fd, new_socket, client_socket[MAX_CLIENTS];

//     struct sockaddr_in ina;
//     fd_set readfds; //An fd_set readfds; declaration creates a variable named readfds of the type fd_set. This variable is used in network and file I/O programming to hold a collection of file descriptors (integers that represent open files or sockets) that a program wants to monitor for reading data. 
//     char buffer[BUFFER_SIZE];
//     int sd, max_sd, activity, valread;
//     socklen_t addrlen;

//     // INitialize all client sockets to 0
//     for(int i = 0; i< MAX_CLIENTS; i++)
//     {
//         client_socket[i] = 0;
//     }

//     // Create a master socket
//     if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0)
//     {
//         perror("sOCKET FAILED");
//         exit(EXIT_FAILURE);
//     } 

//     //set socket options
//     int opt = 1;
//     if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (char *)&opt, sizeof(opt)) < 0)
//     {
//         perror("setsockopt");
//         exit(EXIT_FAILURE);
//     }

//     //SET ADDRESS
//     ina.sin_family = AF_INET;
//     ina.sin_addr.s_addr = INADDR_ANY;
//     ina.sin_port = htons(PORT);

//     //bind the socket
//     //Imagine server_fd is like a physical mailbox, and ina is the specific street address and mailbox number you want to put on that mailbox. When you bind(), you're attaching that address to the mailbox, so anyone looking for that address will know where to send mail to. 
//     //server_fd: This is a socket file descriptor, a number representing an open network socket on the server. It's created by the socket() function. (struct sockaddr*)&ina: This is a pointer to a struct sockaddr (or its IPv4/IPv6-specific version, like sockaddr_in), which contains the local IP address and port number you want the socket to use. What it's being bound to: The server_fd is being bound to the local network interface and port number that are specified within the ina structure.
//     if( bind(server_fd, (struct sockaddr*)&ina, sizeof(ina)) < 0)
//     {
//         perror("bind failed");
//         exit(EXIT_FAILURE);
//     }

//     printf("Server listening on port %d \n", PORT);

//     //listen
//     if (listen(server_fd, 5) < 0)
//     {
//         perror("listen");
//         exit(EXIT_FAILURE);
//     }
//     addrlen = sizeof(ina);

//     while(1) //Loop over client sockets → Adds all active clients to readfds.
//     {
//         FD_ZERO(&readfds); //clar the socket set
//         FD_SET(server_fd, &readfds); // add server socket to the set
//         max_sd = server_fd; //Needed because select() scans sockets from 0 to max_sd.

//         //add client sockets to the set
//         for(int i = 0; i < MAX_CLIENTS; i++)
//         {
//             sd = client_socket[i];
//             if(sd > 0)
//             {
//                 FD_SET(sd, &readfds);
//             }
//             if(sd > max_sd)
//             {
//                 max_sd = sd;
//             }

//             //wait for activity on one of the sockets
//             activity = select(max_sd + 1, &readfds, NULL, NULL, NULL);
//             if((activity < 0) && (errno != EINTR))
//             {
//                 perror("select error");
//             }
            
//             //incoming connection
//             if (FD_ISSET(server_fd, &readfds))
//             {
//                 if ((new_socket = accept(server_fd, (struct sockaddr *)&ina, &addrlen)) < 0)
//                 {
//                     perror("accept");
//                     exit(EXIT_FAILURE);
//                 }
//                 printf("New connection , socket fd is %d , ip is : %s , port : %d \n" , new_socket , inet_ntoa(ina.sin_addr) , ntohs(ina.sin_port));

//                 //add new socket to array of sockets
//                 for (int i = 0; i < MAX_CLIENTS; i++)
//                 {
//                     if( client_socket[i] == 0 )
//                     {
//                         client_socket[i] = new_socket;
//                         printf("Adding to list of sockets as %d\n" , i);
//                         break;
//                     }
//                 }
//             }

//             for (int i = 0; i < MAX_CLIENTS; i++)
//             {
//                 sd = client_socket[i];
//                 if (FD_ISSET(sd, &readfds))
//                 {
//                     //Check if it was for closing , and also read the incoming message
//                     if ((valread = read(sd, buffer, BUFFER_SIZE)) == 0)
//                     {
//                         //Somebody disconnected , get his details and print
//                         getpeername(sd, (struct sockaddr*)&ina, &addrlen);
//                         printf("Host disconnected , ip %s , port %d \n" , inet_ntoa(ina.sin_addr) , ntohs(ina.sin_port));

//                         //Close the socket and mark as 0 in list for reuse
//                         close(sd);
//                         client_socket[i] = 0;
//                     }
//                     else
//                     {
//                         //set the string terminating NULL byte on the end of the data read
//                         buffer[valread] = '\0';
//                         printf("Received message: %d : %s\n", sd, buffer);
//                         //Echo back the message that came in
//                         for (int j = 0; j < MAX_CLIENTS; j++) 
//                         {
//                             int other_sd = client_socket[j];

//                             // Send to everyone except the sender and empty slots
//                             if (other_sd > 0 && other_sd != sd) 
//                             {
//                                 send(other_sd, buffer, strlen(buffer), 0);
//                             }
//                         }
//                     }
//                 }
//             }
//         }
//     }
// }

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <errno.h>

#define PORT 8888
#define MAX_CLIENTS 30
#define BUFFER_SIZE 1024

int main() 
{
    int server_fd, new_socket, client_socket[MAX_CLIENTS];
    struct sockaddr_in ina;
    fd_set readfds;
    char buffer[BUFFER_SIZE];
    int sd, max_sd, activity, valread;
    socklen_t addrlen;

    // Initialize all client sockets to 0
    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_socket[i] = 0;
    }

    // Create a master socket
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("socket failed");
        exit(EXIT_FAILURE);
    }

    // Set socket options
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, (char *)&opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        exit(EXIT_FAILURE);
    }

    // Setup address
    ina.sin_family = AF_INET;
    ina.sin_addr.s_addr = INADDR_ANY;
    ina.sin_port = htons(PORT);

    // Bind the socket
    if (bind(server_fd, (struct sockaddr *)&ina, sizeof(ina)) < 0) {
        perror("bind failed");
        exit(EXIT_FAILURE);
    }

    printf("Server listening on port %d\n", PORT);

    // Listen
    if (listen(server_fd, 5) < 0) {
        perror("listen");
        exit(EXIT_FAILURE);
    }
    addrlen = sizeof(ina);

    while (1) {
        // Clear the socket set
        FD_ZERO(&readfds);

        // Add server socket to set
        FD_SET(server_fd, &readfds);
        max_sd = server_fd;

        // Add client sockets to set
        for (int i = 0; i < MAX_CLIENTS; i++) {
            sd = client_socket[i];
            if (sd > 0) {
                FD_SET(sd, &readfds);
            }
            if (sd > max_sd) {
                max_sd = sd;
            }
        }

        // Wait for activity on one of the sockets
        activity = select(max_sd + 1, &readfds, NULL, NULL, NULL);

        if ((activity < 0) && (errno != EINTR)) {
            perror("select error");
        }

        // Incoming connection
        if (FD_ISSET(server_fd, &readfds)) {
            if ((new_socket = accept(server_fd, (struct sockaddr *)&ina, &addrlen)) < 0) {
                perror("accept");
                exit(EXIT_FAILURE);
            }

            printf("New connection: socket fd %d, ip %s, port %d\n",
                   new_socket, inet_ntoa(ina.sin_addr), ntohs(ina.sin_port));

            // Add new socket to array
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (client_socket[i] == 0) {
                    client_socket[i] = new_socket;
                    printf("Added to list of sockets as %d\n", i);
                    break;
                }
            }
        }

        // Handle IO from client sockets
        for (int i = 0; i < MAX_CLIENTS; i++) {
            sd = client_socket[i];

            if (FD_ISSET(sd, &readfds)) {
                // Check if it was closing
                if ((valread = read(sd, buffer, BUFFER_SIZE)) == 0) {
                    getpeername(sd, (struct sockaddr *)&ina, &addrlen);
                    printf("Host disconnected: ip %s, port %d\n",
                           inet_ntoa(ina.sin_addr), ntohs(ina.sin_port));

                    close(sd);
                    client_socket[i] = 0;
                } else {
                    // Null terminate and print message
                    buffer[valread] = '\0';
                    printf("Message from %d: %s\n", sd, buffer);

                    // Broadcast to all other clients
                    for (int j = 0; j < MAX_CLIENTS; j++) {
                        int other_sd = client_socket[j];
                        if (other_sd > 0 && other_sd != sd) {
                            send(other_sd, buffer, strlen(buffer), 0);
                        }
                    }
                }
            }
        }
    }
}

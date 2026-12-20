#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>

int main(){

    int server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if(server_fd < 0){
        perror("socket");
        return 1;
    }

    printf("Socket created successfully!\n");

    struct sockaddr_in server_addr;

    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;

    server_addr.sin_port = htons(8080);

    server_addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);//INADDR_LOOPBACK is the current machine's loopback address.

    if (bind(server_fd, (struct sockaddr *)&server_addr,
         sizeof(server_addr)) == -1) {

        perror("bind failed");
        close(server_fd);
        return 1;
    }

    printf("Socket bound successfully!\n");

    if(listen(server_fd, 5) == -1){
         perror("listen failed");
         close(server_fd);
         return 1;
    }

    printf("Server is listening on port 8080...\n");

    printf("Waiting for client connection... \n");

    int client_fd = accept(server_fd,NULL,NULL);

    if(client_fd == -1){
        perror("accept failed");
        close(server_fd);
        return 1;
    }

    printf("Client connected successfully!\n");

    char buffer[1024];

    ssize_t bytes_received = recv(
        client_fd,
        buffer,
        sizeof(buffer) - 1,
        0
    );

    //here after receiving the bytes from the client, we have to standardize this according to the HTTP Request format.
    buffer[bytes_received] = '\0';

    char method[8],path[256],version[16];

    int parsed = sscanf(buffer, "%7s %255s %15s",method,path,version);

    if(parsed == 3){
        printf("HTTP Method: %s\n", method);
        printf("Request Path: %s\n", path);
        printf("HTTP Version: %s\n", version);
    }else{
        printf("Invalid HTTP request line\n");
    }

    // if (bytes_received == -1) {
    //     perror("recv failed");
    // } else if (bytes_received == 0) {
    //     printf("Client disconnected.\n");
    // } else {
    //     buffer[bytes_received] = '\0';

    //     printf("Received from client:\n%s\n", buffer);
    // }
    
    // const char *response = "Hello from my C server!";
    const char *body = "Hello from my C server!";

    char response[1024];

    int response_length = snprintf(
        response,
        sizeof(response),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n"
        "\r\n"
        "%s",
        strlen(body),
        body
    );

    // ssize_t bytes_sent = send(client_fd, response, strlen(response), 0);

    // if (bytes_sent == -1) {
    // perror("send failed");
    // } else {
    //     printf("Sent %zd bytes to client.\n", bytes_sent);
    // }

    if (response_length < 0 || response_length >= sizeof(response)) {
    fprintf(stderr, "Failed to construct HTTP response\n");
    close(client_fd);
    close(server_fd);
    return 1;
    }

    ssize_t bytes_sent = send(
        client_fd,
        response,
        (size_t)response_length,
        0
    );

    if (bytes_sent == -1) {
        perror("send failed");
    } else {
        printf("Sent %zd bytes to client.\n", bytes_sent);
    }
    
    close(client_fd);
    close(server_fd);

    return 0;
}
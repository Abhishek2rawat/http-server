#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>   // SIZE_MAX
#include <strings.h>  // strncasecmp()
#include <stddef.h>
#include <errno.h>
#include <ctype.h>

int is_valid_header_name(const char *name, size_t length) {
    if (length == 0) {
        return 0;
    }

    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)name[i];

        if (!isalnum(c) &&
            c != '!' && c != '#' && c != '$' &&
            c != '%' && c != '&' && c != '\'' &&
            c != '*' && c != '+' && c != '-' &&
            c != '.' && c != '^' && c != '_' &&
            c != '`' && c != '|' && c != '~') {
            return 0;
        }
    }

    return 1;
}

int validate_headers(char *buffer) {
    char *header_end = strstr(buffer, "\r\n\r\n");

    if (header_end == NULL) {
        return -1;
    }

    char *line = strstr(buffer, "\r\n");

    if (line == NULL) {
        return -1;
    }

    line += 2; // Skip request line.

    while (line < header_end) {
        char *line_end = strstr(line, "\r\n");

        if (line_end == NULL || line_end > header_end) {
            return -1;
        }

        char *colon = memchr(
            line,
            ':',
            (size_t)(line_end - line)
        );

        if (colon == NULL) {
            return -1;
        }

        size_t name_length = (size_t)(colon - line);

        if (!is_valid_header_name(line, name_length)) {
            return -1;
        }

        // Validate header value.
        for (char *p = colon + 1; p < line_end; p++) {
            unsigned char c = (unsigned char)*p;

            if ((c < 32 && c != '\t') || c == 127) {
                return -1;
            }
        }

        line = line_end + 2;
    }

    return 0;
}

int parse_request_line(
    const char *buffer,
    char *method,
    char *path,
    char *version
) {
    int position = 0;

    int parsed = sscanf(
        buffer,
        "%7s %255s %15s%n",
        method,
        path,
        version,
        &position
    );

    if (parsed != 3) {
        return -1;
    }

    // The third token must end exactly at CRLF.
    if (buffer[position] != '\r' ||
        buffer[position + 1] != '\n') {
        return -1;
    }

    // Initially, support HTTP/1.1 only.
    if (strcmp(version, "HTTP/1.1") != 0) {
        return -1;
    }

    return 0;
}

int send_all(int client_fd, const char *data, size_t length) {
    size_t total_sent = 0;

    while (total_sent < length) {
        ssize_t bytes_sent = send(
            client_fd,
            data + total_sent,
            length - total_sent,
            0
        );

        if (bytes_sent == -1) {
            if (errno == EINTR) {
                continue;
            }

            return -1;
        }

        if (bytes_sent == 0) {
            return -1;
        }

        total_sent += (size_t)bytes_sent;
    }

    return 0;
}

void parse_headers(char *buffer) {
    char *line = strstr(buffer, "\r\n");

    if (line == NULL) {
        return;
    }

    line += 2; // Skip request line

    while (1) {
        char *line_end = strstr(line, "\r\n");

        if (line_end == NULL || line_end == line) {
            break;
        }

        char *colon = memchr(line, ':', (size_t)(line_end - line));

        if (colon != NULL) {
            char *name_start = line;
            char *name_end = colon;

            char *value_start = colon + 1;
            char *value_end = line_end;

            // Remove leading whitespace from value.
            while (value_start < value_end &&
                   (*value_start == ' ' || *value_start == '\t')) {
                value_start++;
            }

            // Remove trailing whitespace from value.
            while (value_end > value_start &&
                   (*(value_end - 1) == ' ' ||
                    *(value_end - 1) == '\t')) {
                value_end--;
            }

            printf("Header: %.*s\n",
                   (int)(name_end - name_start), name_start);

            printf("Value: %.*s\n\n",
                   (int)(value_end - value_start), value_start);
        }

        line = line_end + 2;
    }
}

int get_content_length(char *buffer, size_t *content_length) {
    char *header_end = strstr(buffer, "\r\n\r\n");

    if (header_end == NULL) {
        return -1;
    }

    char *request_line_end = strstr(buffer, "\r\n");

    if (request_line_end == NULL || request_line_end >= header_end) {
        return -1;
    }

    char *line = request_line_end + 2;

    int found = 0;
    size_t parsed_length = 0;

    while (line < header_end) {
        char *line_end = strstr(line, "\r\n");

        if (line_end == NULL || line_end > header_end) {
            return -1;
        }

        char *colon = memchr(
            line,
            ':',
            (size_t)(line_end - line)
        );

        if (colon == NULL) {
            return -1;
        }

        size_t name_length = (size_t)(colon - line);

        if (name_length == strlen("Content-Length") &&
            strncasecmp(line, "Content-Length", name_length) == 0) {

            // Reject duplicate Content-Length.
            if (found) {
                return -1;
            }

            found = 1;

            char *value = colon + 1;

            while (value < line_end &&
                   (*value == ' ' || *value == '\t')) {
                value++;
            }

            char *value_end = line_end;

            while (value_end > value &&
                   (*(value_end - 1) == ' ' ||
                    *(value_end - 1) == '\t')) {
                value_end--;
            }

            if (value == value_end) {
                return -1;
            }

            size_t length = 0;

            while (value < value_end) {
                if (*value < '0' || *value > '9') {
                    return -1;
                }

                size_t digit = (size_t)(*value - '0');

                if (length > (SIZE_MAX - digit) / 10) {
                    return -1;
                }

                length = length * 10 + digit;
                value++;
            }

            parsed_length = length;
        }

        line = line_end + 2;
    }

    if (!found) {
        return 0;
    }

    *content_length = parsed_length;
    return 1;
}

int get_transfer_encoding(char *buffer) {
    char *header_end = strstr(buffer, "\r\n\r\n");

    if (header_end == NULL) {
        return -1;
    }

    char *request_line_end = strstr(buffer, "\r\n");

    if (request_line_end == NULL || request_line_end >= header_end) {
        return -1;
    }

    char *line = request_line_end + 2;

    int found = 0;

    while (line < header_end) {
        char *line_end = strstr(line, "\r\n");

        if (line_end == NULL || line_end > header_end) {
            return -1;
        }

        char *colon = memchr(
            line,
            ':',
            (size_t)(line_end - line)
        );

        if (colon == NULL) {
            return -1;
        }

        size_t name_length = (size_t)(colon - line);

        if (name_length == strlen("Transfer-Encoding") &&
            strncasecmp(line, "Transfer-Encoding", name_length) == 0) {

            if (found) {
                return -1;
            }

            found = 1;
        }

        line = line_end + 2;
    }

    return found;
}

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

    // char buffer[8192];
    // size_t total_received = 0;

    // while (total_received < sizeof(buffer) - 1) {

    //     ssize_t bytes_received = recv(
    //         client_fd,
    //         buffer + total_received,
    //         sizeof(buffer) - 1 - total_received,
    //         0
    //     );

    //     if (bytes_received == -1) {
    //         perror("recv failed");
    //         close(client_fd);
    //         close(server_fd);
    //         return 1;
    //     }

    //     if (bytes_received == 0) {
    //         printf("Client disconnected before completing headers.\n");
    //         close(client_fd);
    //         close(server_fd);
    //         return 1;
    //     }

    //     total_received += bytes_received;

    //     buffer[total_received] = '\0';

    //     if (strstr(buffer, "\r\n\r\n") != NULL) {
    //         printf("Complete HTTP headers received!\n");
    //         break;
    //     }
    // }

    // if (strstr(buffer, "\r\n\r\n") == NULL) {
    //     printf("HTTP headers too large or incomplete.\n");
    //     close(client_fd);
    //     close(server_fd);
    //     return 1;
    // }
    
    //single loop receiving the bytes and getting the headers and body bytes seperately and then parsing the headers and body separately.
    char buffer[8192];
    size_t total_received = 0;

    size_t header_size = 0;
    size_t content_length = 0;

    int headers_complete = 0;

    while (total_received < sizeof(buffer) - 1) {

        // Receive more data into the buffer.
        ssize_t bytes_received = recv(
            client_fd,
            buffer + total_received,
            sizeof(buffer) - 1 - total_received,
            0
        );

        if (bytes_received == -1) {
            perror("recv failed");
            close(client_fd);
            close(server_fd);
            return 1;
        }

        if (bytes_received == 0) {
            fprintf(stderr, "Client disconnected before request was complete.\n");
            close(client_fd);
            close(server_fd);
            return 1;
        }

        total_received += (size_t)bytes_received;
        buffer[total_received] = '\0';

        // STEP 1: Check whether HTTP headers are complete.
        if (!headers_complete) {

            char *header_end = strstr(buffer, "\r\n\r\n");

            if (header_end != NULL) {

                headers_complete = 1;

                // Calculate header size, including \r\n\r\n.
                header_size = (size_t)(header_end - buffer) + 4;

                printf("Complete HTTP headers received!\n");

                // Extract Content-Length.
                int content_length_result =
                get_content_length(buffer, &content_length);

                int transfer_encoding =
                    get_transfer_encoding(buffer);

                if (content_length_result == -1 || transfer_encoding == -1) {
                    fprintf(stderr, "Invalid request framing headers.\n");
                    close(client_fd);
                    close(server_fd);
                    return 1;
                }

                if (content_length_result == 1 && transfer_encoding == 1) {
                    fprintf(stderr, "Conflicting request framing headers.\n");
                    close(client_fd);
                    close(server_fd);
                    return 1;
                }

                if (transfer_encoding == 1) {
                    fprintf(stderr, "Chunked transfer encoding is not supported yet.\n");
                    close(client_fd);
                    close(server_fd);
                    return 1;
                }

                if (content_length_result == 0) {
                    content_length = 0;
                }

                // Make sure the declared body fits in the buffer.
                if (content_length > sizeof(buffer) - 1 - header_size) {
                    fprintf(stderr, "Request body too large.\n");
                    close(client_fd);
                    close(server_fd);
                    return 1;
                }
            }
        }

        // STEP 2: Once headers are complete, check the body.
        if (headers_complete) {

            size_t body_received = total_received - header_size;

            // Reject unexpected extra bytes when Content-Length is absent.
            if (content_length == 0 && body_received > 0) {
                fprintf(stderr, "Unexpected data after headers.\n");
                close(client_fd);
                close(server_fd);
                return 1;
            }

            // STEP 3: Stop only when the complete body has arrived.
            if (body_received == content_length) {
                printf("Complete HTTP request received!\n");
                break;
            }
        }
    }

    // STEP 4: Check whether we received the complete request.
    if (!headers_complete) {
        fprintf(stderr, "HTTP headers too large or incomplete.\n");
        close(client_fd);
        close(server_fd);
        return 1;
    }

    if (validate_headers(buffer) == -1) {
        fprintf(stderr, "Invalid HTTP headers.\n");

        close(client_fd);
        close(server_fd);
        return 1;
    }

    printf("HTTP headers are valid.\n");

    size_t body_received = total_received - header_size;

    if (body_received != content_length) {
        fprintf(stderr, "HTTP request body incomplete or too large.\n");
        close(client_fd);
        close(server_fd);
        return 1;
    }

    // STEP 5: Identify the body.
    char *request_body = buffer + header_size;

    printf("Received HTTP request:\n%s\n", buffer);

    printf("Content-Length: %zu\n", content_length);

    printf("Request body:\n");
    fwrite(request_body, 1, body_received, stdout);
    printf("\n");

    // STEP 6: Parse the headers.
    parse_headers(buffer);

    //here after receiving the bytes from the client, we have to standardize this according to the HTTP Request format.
    char method[8];
    char path[256];
    char version[16];

    if (parse_request_line(buffer, method, path, version) == -1) {
        fprintf(stderr, "Invalid HTTP request line.\n");

        close(client_fd);
        close(server_fd);
        return 1;
    }

    printf("Method: %s\n", method);
    printf("Path: %s\n", path);
    printf("Version: %s\n", version);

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

    if (response_length < 0 || (size_t)response_length >= sizeof(response)) {
    fprintf(stderr, "Failed to construct HTTP response\n");
    close(client_fd);
    close(server_fd);
    return 1;
    }

    if (send_all(client_fd, response, (size_t)response_length) == -1) {
        perror("send_all failed");
        close(client_fd);
        close(server_fd);
        return 1;
    }

    // if (bytes_sent == -1) {
    //     perror("send failed");
    // } else {
    //     printf("Sent %zd bytes to client.\n", bytes_sent);
    // }
    
    close(client_fd);
    close(server_fd);

    return 0;
}
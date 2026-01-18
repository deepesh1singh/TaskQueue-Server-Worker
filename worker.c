/*=====================================
Assignment 5 Submission
Name: Deepesh singh
Roll number: 22CS30020
=====================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>

#define PORT 8080
#define BUFFER_SIZE 1024

// Global variable for socket to close it properly on SIGINT
int sock = 0;

// Signal handler for clean exit
void handle_signal(int sig) {
    if (sock > 0) {
        printf("\nSending exit signal to server...\n");
        send(sock, "exit", 4, 0);
        close(sock);
    }
    exit(EXIT_SUCCESS);
}

// Function to perform the arithmetic operation
int calculate(const char* task) {
    int a, b;
    char op;
    if (sscanf(task, "%d %c %d", &a, &op, &b) != 3) {
        fprintf(stderr, "Invalid task format: %s\n", task);
        return -1;
    }

    switch (op) {
        case '+': return a + b;
        case '-': return a - b;
        case '*': return a * b;
        case '/': 
            if (b == 0) {
                fprintf(stderr, "Division by zero!\n");
                return -1;
            }
            return a / b;
        default:
            fprintf(stderr, "Unsupported operation: %c\n", op);
            return -1;
    }
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <server_ip>\n", argv[0]);
        return EXIT_FAILURE;
    }

    // Set up signal handlers
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    const char* server_ip = argv[1];
    struct sockaddr_in serv_addr;
    char buffer[BUFFER_SIZE] = {0};
    
    // Create socket
    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Socket creation failed");
        return EXIT_FAILURE;
    }
    
    // Configure server address
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(PORT);
    
    // Convert IP address from text to binary form
    if (inet_pton(AF_INET, server_ip, &serv_addr.sin_addr) <= 0) {
        perror("Invalid address or address not supported");
        return EXIT_FAILURE;
    }
    
    // Connect to server
    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Connection failed");
        return EXIT_FAILURE;
    }
    
    printf("Connected to server at %s:%d\n", server_ip, PORT);
    
    int running = 1;
    while (running) {
        printf("\nOptions:\n");
        printf("1. Get a task\n");
        printf("2. Exit\n");
        printf("Enter your choice (or Ctrl+C to exit): ");
        
        int choice;
        if (scanf("%d", &choice) != 1) {
            // Handle invalid input
            printf("Invalid input. Please enter a number.\n");
            while (getchar() != '\n'); // Clear input buffer
            continue;
        }
        getchar(); // Consume newline
        
        switch (choice) {
            case 1: {
                // Request a task
                const char* request = "GET_TASK";
                send(sock, request, strlen(request), 0);
                printf("Sent task request to server\n");
                
                // Receive task
                memset(buffer, 0, BUFFER_SIZE);
                int bytes_read = read(sock, buffer, BUFFER_SIZE - 1);
                if (bytes_read <= 0) {
                    printf("Server disconnected\n");
                    running = 0;
                    break;
                }
                
                buffer[bytes_read] = '\0';
                printf("Received from server: %s\n", buffer);
                
                // Check if task is available
                if (strncmp(buffer, "No tasks available", 18) == 0) {
                    printf("No more tasks available, exiting...\n");
                    running = 0;
                    break;
                }
                
                if (strncmp(buffer, "Error:", 6) == 0) {
                    printf("%s\n", buffer);
                    break;
                }
                
                // Extract the actual task (skip "Task: " prefix)
                char task[BUFFER_SIZE];
                if (sscanf(buffer, "Task: %[^\n]", task) != 1) {
                    fprintf(stderr, "Invalid task format from server\n");
                    break;
                }
                
                // Process the task
                printf("Processing task: %s\n", task);
                int result = calculate(task);
                if (result == -1) {
                    fprintf(stderr, "Error calculating result\n");
                    break;
                }
                
                // Send result back to server
                char result_msg[BUFFER_SIZE];
                snprintf(result_msg, sizeof(result_msg) - 1, "RESULT %d", result);
                send(sock, result_msg, strlen(result_msg), 0);
                printf("Sent result to server: %s\n", result_msg);
                
                // Receive confirmation
                memset(buffer, 0, BUFFER_SIZE);
                bytes_read = read(sock, buffer, BUFFER_SIZE - 1);
                if (bytes_read <= 0) {
                    printf("Server disconnected\n");
                    running = 0;
                    break;
                }
                buffer[bytes_read] = '\0';
                printf("Server response: %s\n", buffer);
                
                break;
            }
            case 2:
                // Exit
                printf("Exiting...\n");
                send(sock, "exit", 4, 0);
                running = 0;
                break;
            default:
                printf("Invalid choice. Please try again.\n");
        }
    }
    
    close(sock);
    return 0;
}
/*=====================================
Assignment 5 Submission
Name: Deepesh singh
Roll number: 22CS30020
=====================================*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/wait.h>
#include <errno.h>
#include <sys/shm.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <arpa/inet.h>

#define PORT 8080
#define MAX_TASKS 100
#define BUFFER_SIZE 1024
#define MAX_CLIENTS 10
#define SHM_NAME "/task_queue_shm"

// Structure to represent a task
typedef struct {
    char task[BUFFER_SIZE];
    int assigned;  // 0 if not assigned, non-zero if assigned
} Task;

// Structure to track client information
typedef struct {
    int client_id;
    char ip_address[INET_ADDRSTRLEN];
    int port;
    pid_t pid;
    int active;
} ClientInfo;

// Shared memory structure
typedef struct {
    Task tasks[MAX_TASKS];
    int task_count;
    int mutex;  // Simple mutex (0 = unlocked, 1 = locked)
    ClientInfo clients[MAX_CLIENTS];
    int client_count;
    int next_client_id;
} SharedData;

SharedData *shared_data;
int shm_fd;

// Function prototypes
void load_tasks(const char* filename);
void handle_client(int client_socket, int client_id, const char* client_ip, int client_port);
void sigchld_handler(int);
void cleanup_shared_memory();

// Simple mutex functions for shared memory synchronization
void lock_mutex() {
    while (__sync_lock_test_and_set(&shared_data->mutex, 1)) {
        usleep(1000);  // Small delay to reduce CPU usage
    }
}

void unlock_mutex() {
    __sync_lock_release(&shared_data->mutex);
}

// Handler for SIGCHLD to prevent zombie processes and update client status
void sigchld_handler(int _) {
    int saved_errno = errno;
    pid_t pid;
    int status;
    
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        // Update client status in shared memory
        lock_mutex();
        for (int i = 0; i < shared_data->client_count; i++) {
            if (shared_data->clients[i].pid == pid && shared_data->clients[i].active) {
                printf("Client%d exited\n", shared_data->clients[i].client_id);
                shared_data->clients[i].active = 0;
                
                // We keep the client in the array for now but mark as inactive
                break;
            }
        }
        unlock_mutex();
    }
    
    errno = saved_errno;
}

// Load tasks from config file into shared memory
void load_tasks(const char* filename) {
    FILE* file = fopen(filename, "r");
    if (file == NULL) {
        perror("Error opening task file");
        exit(EXIT_FAILURE);
    }

    lock_mutex();
    shared_data->task_count = 0;
    
    while (fgets(shared_data->tasks[shared_data->task_count].task, BUFFER_SIZE, file) && 
           shared_data->task_count < MAX_TASKS) {
        // Remove newline character if present
        size_t len = strlen(shared_data->tasks[shared_data->task_count].task);
        if (len > 0 && shared_data->tasks[shared_data->task_count].task[len-1] == '\n') {
            shared_data->tasks[shared_data->task_count].task[len-1] = '\0';
        }
        shared_data->tasks[shared_data->task_count].assigned = 0;
        shared_data->task_count++;
    }
    
    int loaded_count = shared_data->task_count;
    unlock_mutex();

    fclose(file);
    printf("Loaded %d tasks from %s\n", loaded_count, filename);
}

// Clean up shared memory
void cleanup_shared_memory() {
    munmap(shared_data, sizeof(SharedData));
    close(shm_fd);
    shm_unlink(SHM_NAME);
    exit(EXIT_SUCCESS);
}

// Handle client connection in a child process
void handle_client(int client_socket, int client_id, const char* client_ip, int client_port) {
    char buffer[BUFFER_SIZE];
    ssize_t bytes_read;
    int assigned_task_index = -1;

    while (1) {
        memset(buffer, 0, BUFFER_SIZE);
        bytes_read = read(client_socket, buffer, BUFFER_SIZE - 1);
        
        if (bytes_read <= 0) {
            if (assigned_task_index != -1) {
                // Client disconnected without completing its task
                lock_mutex();
                if (assigned_task_index < shared_data->task_count) {
                    shared_data->tasks[assigned_task_index].assigned = 0;
                    printf("Client%d disconnected without completing task, unassigning task: %s\n", 
                           client_id, shared_data->tasks[assigned_task_index].task);
                }
                unlock_mutex();
            }
            break;
        }

        buffer[bytes_read] = '\0';
        printf("Received from Client%d: %s\n", client_id, buffer);

        // Handle client requests
        if (strncmp(buffer, "GET_TASK", 8) == 0) {
            // Check if client already has an assigned task
            if (assigned_task_index != -1) {
                const char* msg = "Error: You already have a task assigned. Complete it first.";
                write(client_socket, msg, strlen(msg));
                continue;
            }

            // Find an unassigned task
            int task_found = 0;
            lock_mutex();
            
            for (int i = 0; i < shared_data->task_count; i++) {
                if (shared_data->tasks[i].assigned == 0) {
                    // Assign task to this client
                    shared_data->tasks[i].assigned = 1;  // Mark as assigned
                    assigned_task_index = i;
                    
                    // Send task to client
                    char task_msg[BUFFER_SIZE];
                    snprintf(task_msg, sizeof(task_msg) - 1, "Task: %s", shared_data->tasks[i].task);
                    write(client_socket, task_msg, strlen(task_msg));
                    
                    printf("Assigned task '%s' to Client%d\n", shared_data->tasks[i].task, client_id);
                    task_found = 1;
                    break;
                }
            }
            
            unlock_mutex();

            if (!task_found) {
                const char* msg = "No tasks available";
                write(client_socket, msg, strlen(msg));
                printf("No tasks available for Client%d\n", client_id);
            }
        } 
        else if (strncmp(buffer, "RESULT", 6) == 0) {
            if (assigned_task_index == -1) {
                const char* msg = "Error: No task was assigned to you.";
                write(client_socket, msg, strlen(msg));
                continue;
            }
            
            lock_mutex();
            
            // Process the result
            if (assigned_task_index < shared_data->task_count) {
                printf("Received result from Client%d for task '%s': %s\n", 
                       client_id, shared_data->tasks[assigned_task_index].task, buffer);
                
                // Mark the task as completed (remove from queue by shifting)
                for (int i = assigned_task_index; i < shared_data->task_count - 1; i++) {
                    strcpy(shared_data->tasks[i].task, shared_data->tasks[i+1].task);
                    shared_data->tasks[i].assigned = shared_data->tasks[i+1].assigned;
                }
                shared_data->task_count--;
            }
            
            unlock_mutex();
            
            const char* msg = "Result received. You can request a new task.";
            write(client_socket, msg, strlen(msg));
            assigned_task_index = -1;
        } 
        else if (strncmp(buffer, "exit", 4) == 0) {
            if (assigned_task_index != -1) {
                // Client is exiting but has an assigned task
                lock_mutex();
                if (assigned_task_index < shared_data->task_count) {
                    shared_data->tasks[assigned_task_index].assigned = 0;
                    printf("Client%d exiting, unassigning task: %s\n", 
                           client_id, shared_data->tasks[assigned_task_index].task);
                }
                unlock_mutex();
            }
            printf("Client%d exited\n", client_id);
            break;
        }
    }
    
    // Close client socket and exit child process
    close(client_socket);
    exit(EXIT_SUCCESS);
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <task_file>\n", argv[0]);
        return EXIT_FAILURE;
    }

    // Set up signal handler for SIGCHLD
    struct sigaction sa;
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    if (sigaction(SIGCHLD, &sa, 0) == -1) {
        perror("sigaction");  
        return EXIT_FAILURE;
    }

    // Set up handler for SIGINT to clean up shared memory
    signal(SIGINT, cleanup_shared_memory);

    // Create shared memory
    shm_fd = shm_open(SHM_NAME, O_CREAT | O_RDWR, 0666);
    if (shm_fd == -1) {
        perror("shm_open");
        return EXIT_FAILURE;
    }

    // Configure the size of the shared memory segment
    if (ftruncate(shm_fd, sizeof(SharedData)) == -1) {
        perror("ftruncate");
        return EXIT_FAILURE;
    }

    // Map the shared memory segment
    shared_data = mmap(NULL, sizeof(SharedData), PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    if (shared_data == MAP_FAILED) {
        perror("mmap");
        return EXIT_FAILURE;
    }

    // Initialize shared memory
    shared_data->mutex = 0;
    shared_data->task_count = 0;
    shared_data->client_count = 0;
    shared_data->next_client_id = 1;

    // Load tasks from file
    load_tasks(argv[1]);

    // Create socket
    int server_fd;
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("Socket creation failed");
        cleanup_shared_memory();
        return EXIT_FAILURE;
    }

    // Set socket options
    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) {
        perror("setsockopt failed");
        cleanup_shared_memory();
        return EXIT_FAILURE;
    }

    // Configure server address
    struct sockaddr_in address;
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(PORT);

    // Bind socket
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Bind failed");
        cleanup_shared_memory();
        return EXIT_FAILURE;
    }

    // Listen for connections
    if (listen(server_fd, 5) < 0) {
        perror("Listen failed");
        cleanup_shared_memory();
        return EXIT_FAILURE;
    }

    printf("Task Queue Server started on port %d\n", PORT);

    // Set server socket to non-blocking
    int flags = fcntl(server_fd, F_GETFL, 0);
    fcntl(server_fd, F_SETFL, flags | O_NONBLOCK);

    // Main server loop
    while (1) {
        // Accept connection (non-blocking)
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_socket = accept(server_fd, (struct sockaddr *)&client_addr, &client_len);

        if (client_socket < 0) {
            if (errno == EWOULDBLOCK || errno == EAGAIN) {
                // No connections available, continue
                sleep(1);
                continue;
            } else {
                perror("Accept failed");
                continue;
            }
        }

        // Get client information
        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        int client_port = ntohs(client_addr.sin_port);
        
        // Assign client ID and store client information
        int client_id;
        lock_mutex();
        client_id = shared_data->next_client_id++;
        
        // Find available slot in clients array
        int client_index = -1;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (i >= shared_data->client_count || shared_data->clients[i].active == 0) {
                client_index = i;
                if (i >= shared_data->client_count) {
                    shared_data->client_count++;
                }
                break;
            }
        }
        
        if (client_index >= 0) {
            shared_data->clients[client_index].client_id = client_id;
            strncpy(shared_data->clients[client_index].ip_address, client_ip, INET_ADDRSTRLEN);
            shared_data->clients[client_index].port = client_port;
            shared_data->clients[client_index].active = 1;
        }
        unlock_mutex();

        printf("Client%d connected from %s:%d\n", client_id, client_ip, client_port);

        // Fork a new process to handle this client
        pid_t pid = fork();
        if (pid < 0) {
            perror("Fork failed");
            close(client_socket);
        } else if (pid == 0) {
            // Child process
            close(server_fd);  // Close the listening socket in child
            handle_client(client_socket, client_id, client_ip, client_port);
            // Child process exits in handle_client
        } else {
            // Parent process
            lock_mutex();
            if (client_index >= 0) {
                shared_data->clients[client_index].pid = pid;
            }
            unlock_mutex();
            close(client_socket);  // Close client socket in parent
        }
    }

    // Clean up and exit
    cleanup_shared_memory();
    return 0;
}
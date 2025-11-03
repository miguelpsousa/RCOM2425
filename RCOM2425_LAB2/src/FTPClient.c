// FTPClient.c

// Preprocessor Directive to define the 2001 POSIX version needed for addrinfo
#define _POSIX_C_SOURCE 200112L

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h> // Added for fcntl
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

// Constants
#define BUFFER_SIZE 4096
#define RESPONSE_BUFFER_SIZE 8192
#define DEFAULT_TIMEOUT 20 // seconds

// Global flag for graceful shutdown
volatile sig_atomic_t stop = 0;

// Signal handler for SIGINT
void handle_sigint(int signum) {
  (void)signum; // Suppress unused parameter warning
  stop = 1;
  printf("\n[INFO] Interrupt received, shutting down gracefully...\n");
}

// Structure to hold FTP URL components
typedef struct {
  char user[256];
  char password[256];
  char host[256];
  char path[512];
} FTPURL;

// Function Prototypes
int parseFTPURL(const char *url, FTPURL *ftpURL);
int resolveHostname(const char *hostname, const char *port,
                    struct addrinfo **res);
int connectToServer(const char *hostname, const char *port, int *sockfd);
int setSocketTimeout(int sockfd, int seconds);
ssize_t send_all(int sockfd, const char *buffer, size_t length);
int receiveFullResponse(int sockfd, char *response, size_t resp_size);
int sendCommand(int sockfd, const char *cmd, char *response, size_t resp_size);
int ftpLogin(int sockfd, const char *user, const char *password);
int ftpSetTransferType(int sockfd, const char *type);
int ftpEnterPassiveMode(int sockfd, char *data_ip, int *data_port);
int ftpDownloadFile(int control_sock, const char *filepath,
                    const char *local_filename);
const char *determineTransferType(const char *filename);
int sanitizePath(const char *path, char *sanitized, size_t size);
int sanitizeAndValidatePath(const char *path, char *sanitized, size_t size);

// Function to parse FTP URL
int parseFTPURL(const char *url, FTPURL *ftpURL) {
  // Initialize default values
  strcpy(ftpURL->user, "anonymous");
  strcpy(ftpURL->password, "anonymous@");
  ftpURL->host[0] = '\0';
  ftpURL->path[0] = '\0';

  // Check if URL starts with ftp://
  if (strncmp(url, "ftp://", 6) != 0) {
    fprintf(stderr, "[ERROR] Invalid FTP URL. Must start with ftp://\n");
    return -1;
  }

  // Remove ftp://
  const char *ptr = url + 6;

  // Check for user:password@
  char *at = strchr(ptr, '@');
  if (at) {
    char credentials[512];
    size_t cred_len = at - ptr;
    if (cred_len >= sizeof(credentials)) {
      fprintf(stderr, "[ERROR] Credentials part too long.\n");
      return -1;
    }
    strncpy(credentials, ptr, cred_len);
    credentials[cred_len] = '\0';

    char *colon = strchr(credentials, ':');
    if (colon) {
      *colon = '\0';
      // Limit the number of characters copied to prevent truncation
      snprintf(ftpURL->user, sizeof(ftpURL->user), "%.255s", credentials);
      snprintf(ftpURL->password, sizeof(ftpURL->password), "%.255s", colon + 1);
    } else {
      // If no password provided, use default password
      snprintf(ftpURL->user, sizeof(ftpURL->user), "%.255s", credentials);
      // ftpURL->password remains "anonymous@"
    }
    ptr = at + 1;
  }

  // Extract host
  char *slash = strchr(ptr, '/');
  if (slash) {
    size_t host_len = slash - ptr;
    if (host_len >= sizeof(ftpURL->host)) {
      fprintf(stderr, "[ERROR] Host part too long.\n");
      return -1;
    }
    // Use snprintf to safely copy the host
    snprintf(ftpURL->host, sizeof(ftpURL->host), "%.*s", (int)host_len, ptr);
    snprintf(ftpURL->path, sizeof(ftpURL->path), "%.511s",
             slash + 1); // Limit to 511 chars
  } else {
    // No path provided
    if (strlen(ptr) >= sizeof(ftpURL->host)) {
      fprintf(stderr, "[ERROR] Host part too long.\n");
      return -1;
    }
    snprintf(ftpURL->host, sizeof(ftpURL->host), "%.255s", ptr);
  }

  // Validate that host is not empty
  if (strlen(ftpURL->host) == 0) {
    fprintf(stderr, "[ERROR] Hostname is missing in the FTP URL.\n");
    return -1;
  }

  return 0;
}

// Function to resolve hostname using getaddrinfo
int resolveHostname(const char *hostname, const char *port,
                    struct addrinfo **res) {
  struct addrinfo hints;
  int status;

  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;       // Force IPv4
  hints.ai_socktype = SOCK_STREAM; // TCP stream sockets

  if ((status = getaddrinfo(hostname, port, &hints, res)) != 0) {
    fprintf(stderr, "[ERROR] getaddrinfo: %s\n", gai_strerror(status));
    return -1;
  }

  return 0;
}

// Function to establish TCP connection
int connectToServer(const char *hostname, const char *port, int *sockfd) {
  struct addrinfo *res, *p;

  if (resolveHostname(hostname, port, &res) < 0) {
    fprintf(stderr, "[ERROR] Failed to resolve hostname '%s'.\n", hostname);
    return -1;
  }

  for (p = res; p != NULL; p = p->ai_next) {
    // Create socket
    *sockfd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
    if (*sockfd < 0) {
      perror("[ERROR] socket()");
      continue;
    }

    // Set socket timeout
    if (setSocketTimeout(*sockfd, DEFAULT_TIMEOUT) < 0) {
      fprintf(stderr, "[ERROR] Failed to set socket timeout.\n");
      close(*sockfd);
      continue;
    }

    // Connect to server
    if (connect(*sockfd, p->ai_addr, p->ai_addrlen) < 0) {
      perror("[ERROR] connect()");
      close(*sockfd);
      continue;
    }

    printf("[INFO] Successfully connected to %s:%s.\n", hostname, port);
    break; // Successfully connected
  }

  if (p == NULL) {
    fprintf(stderr, "[ERROR] Failed to connect to %s:%s.\n", hostname, port);
    freeaddrinfo(res);
    return -1;
  }

  freeaddrinfo(res);
  return 0;
}

// Function to set timeouts on a socket
int setSocketTimeout(int sockfd, int seconds) {
  struct timeval timeout;
  timeout.tv_sec = seconds;
  timeout.tv_usec = 0;

  // Set receive timeout
  if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout,
                 sizeof(timeout)) < 0) {
    perror("[ERROR] setsockopt(SO_RCVTIMEO)");
    return -1;
  }

  // Set send timeout
  if (setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout,
                 sizeof(timeout)) < 0) {
    perror("[ERROR] setsockopt(SO_SNDTIMEO)");
    return -1;
  }

  return 0;
}

// Function to send all bytes of a command
ssize_t send_all(int sockfd, const char *buffer, size_t length) {
  size_t total_sent = 0;
  while (total_sent < length) {
    ssize_t sent = send(sockfd, buffer + total_sent, length - total_sent, 0);
    if (sent < 0) {
      if (errno == EINTR)
        continue; // Interrupted by signal, retry
      perror("[ERROR] send_all()");
      return -1;
    }
    total_sent += sent;
  }
  return total_sent;
}

// Function to receive full FTP response (handles multi-line responses)
int receiveFullResponse(int sockfd, char *response, size_t resp_size) {
  size_t total_received = 0;
  int done = 0;
  char buffer[BUFFER_SIZE];
  int code = 0;
  int multi_line = 0;

  response[0] = '\0'; // Initialize response buffer

  while (!done && total_received < resp_size - 1 && !stop) {
    ssize_t received = recv(sockfd, buffer, sizeof(buffer) - 1, 0);
    if (received < 0) {
      if (errno == EWOULDBLOCK || errno == EAGAIN) {
        fprintf(stderr, "[ERROR] Receive operation timed out.\n");
      } else {
        perror("[ERROR] recv()");
      }
      return -1;
    } else if (received == 0) {
      fprintf(stderr, "[ERROR] Connection closed by server unexpectedly.\n");
      return -1;
    }

    buffer[received] = '\0';
    strncat(response, buffer, resp_size - total_received - 1);
    total_received += received;

    // Log the received data
    printf("[DEBUG] Received %zd bytes: %s", received, buffer);

    // Check for response code
    if (received >= 4 && isdigit(buffer[0]) && isdigit(buffer[1]) &&
        isdigit(buffer[2])) {
      code =
          (buffer[0] - '0') * 100 + (buffer[1] - '0') * 10 + (buffer[2] - '0');
      if (buffer[3] == '-') {
        multi_line = 1;
        printf("[DEBUG] Detected multi-line response with code: %d\n", code);
      } else if (buffer[3] == ' ') {
        printf("[DEBUG] Detected single-line response with code: %d\n", code);
        done = 1;
      }
    }

    // If multi-line, check for termination line
    if (multi_line) {
      // Look for a line that starts with the code followed by a space
      char termination_str[8];
      snprintf(termination_str, sizeof(termination_str), "%d ", code);
      if (strstr(response, termination_str)) {
        printf("[DEBUG] Detected termination of multi-line response.\n");
        done = 1;
      }
    }
  }

  if (stop) {
    fprintf(stderr, "[INFO] Shutdown signal received.\n");
    return -1;
  }

  printf("[SERVER] %s", response);
  return 0;
}

// Function to send a command and receive response
int sendCommand(int sockfd, const char *cmd, char *response, size_t resp_size) {
  size_t cmd_len = strlen(cmd);
  ssize_t len = send_all(sockfd, cmd, cmd_len);
  if (len < 0) {
    fprintf(stderr, "[ERROR] Failed to send command: %s\n", cmd);
    return -1;
  }
  printf("[CLIENT] %s", cmd); // Echo the command

  if (receiveFullResponse(sockfd, response, resp_size) < 0) {
    fprintf(stderr, "[ERROR] Failed to receive response for command: %s", cmd);
    return -1;
  }

  return 0;
}

// Function to login to the FTP server
int ftpLogin(int sockfd, const char *user, const char *password) {
  char cmd[512];
  char response[RESPONSE_BUFFER_SIZE];

  // Send USER command
  snprintf(cmd, sizeof(cmd), "USER %s\r\n", user);
  if (sendCommand(sockfd, cmd, response, sizeof(response)) < 0)
    return -1;

  if (strncmp(response, "331", 3) == 0) {
    // Password required
    snprintf(cmd, sizeof(cmd), "PASS %s\r\n", password);
    if (sendCommand(sockfd, cmd, response, sizeof(response)) < 0)
      return -1;

    if (strncmp(response, "230", 3) != 0) {
      fprintf(stderr, "[ERROR] Login failed: %s", response);
      return -1;
    }
  } else if (strncmp(response, "230", 3) == 0) {
    // Logged in without password
    printf("[INFO] Logged in successfully without password.\n");
  } else {
    fprintf(stderr, "[ERROR] Unexpected response to USER command: %s",
            response);
    return -1;
  }

  printf("[INFO] Logged in successfully.\n");
  return 0;
}

// Function to set transfer type (ASCII/Binary)
int ftpSetTransferType(int sockfd, const char *type) {
  char cmd[16];
  char response[RESPONSE_BUFFER_SIZE];

  snprintf(cmd, sizeof(cmd), "TYPE %s\r\n", type);
  if (sendCommand(sockfd, cmd, response, sizeof(response)) < 0)
    return -1;

  if (strncmp(response, "200", 3) != 0) {
    fprintf(stderr, "[ERROR] Failed to set transfer type to %s: %s", type,
            response);
    return -1;
  }

  printf("[INFO] Transfer type set to %s.\n", type);
  return 0;
}

// Function to enter passive mode and get data connection details
int ftpEnterPassiveMode(int sockfd, char *data_ip, int *data_port) {
  char cmd[] = "pasv\r\n";
  char response[RESPONSE_BUFFER_SIZE];

  printf("[DEBUG] Sending command: %s", cmd); // Added log

  if (sendCommand(sockfd, cmd, response, sizeof(response)) < 0)
    return -1;

  if (strncmp(response, "227", 3) != 0) {
    fprintf(stderr, "[ERROR] PASV command failed: %s", response);
    return -1;
  }

  // Parse PASV response to get IP and port
  const char *p1 = strchr(response, '(');
  const char *p2 = strchr(response, ')');
  if (!p1 || !p2 || p2 < p1) {
    fprintf(stderr, "[ERROR] Malformed PASV response.\n");
    return -1;
  }

  char nums[128];
  size_t len = p2 - p1 - 1;
  if (len >= sizeof(nums)) {
    fprintf(stderr, "[ERROR] PASV response numbers too long.\n");
    return -1;
  }
  strncpy(nums, p1 + 1, len);
  nums[len] = '\0';

  int h1, h2, h3, h4, p_high, p_low;
  if (sscanf(nums, "%d,%d,%d,%d,%d,%d", &h1, &h2, &h3, &h4, &p_high, &p_low) !=
      6) {
    fprintf(stderr, "[ERROR] Failed to parse PASV response numbers.\n");
    return -1;
  }

  snprintf(data_ip, 64, "%d.%d.%d.%d", h1, h2, h3, h4);
  *data_port = p_high * 256 + p_low;

  printf("[DEBUG] Parsed Data IP: %s, Data Port: %d\n", data_ip, *data_port);

  printf("[INFO] Passive mode: Connecting to %s:%d.\n", data_ip, *data_port);
  return 0;
}

// Function to determine transfer type based on file extension
const char *determineTransferType(const char *filename) {
  const char *ext = strrchr(filename, '.');
  if (!ext)
    return "A"; // Default to ASCII

  if (strcasecmp(ext, ".txt") == 0 || strcasecmp(ext, ".html") == 0 ||
      strcasecmp(ext, ".htm") == 0 || strcasecmp(ext, ".md") == 0 ||
      strcasecmp(ext, ".c") == 0 || strcasecmp(ext, ".cpp") == 0 ||
      strcasecmp(ext, ".java") == 0 || strcasecmp(ext, ".py") == 0)
    return "A"; // ASCII

  return "I"; // else Binary
}

// Function to sanitize file path
int sanitizePath(const char *path, char *sanitized, size_t size) {
  // Prevent directory traversal by rejecting ".."
  if (strstr(path, "..")) {
    fprintf(stderr, "[ERROR] Invalid path: Directory traversal detected.\n");
    return -1;
  }

  // other sanitization rules..

  strncpy(sanitized, path, size - 1);
  sanitized[size - 1] = '\0';
  return 0;
}

// Function to sanitize and validate the file path
int sanitizeAndValidatePath(const char *path, char *sanitized, size_t size) {
  if (sanitizePath(path, sanitized, size) < 0)
    return -1;

  if (strlen(sanitized) == 0) {
    fprintf(stderr, "[ERROR] File path is empty after sanitization.\n");
    return -1;
  }

  return 0;
}

// Function to download file
int ftpDownloadFile(int control_sock, const char *filepath,
                    const char *local_filename) {
  char response[RESPONSE_BUFFER_SIZE];
  char data_ip[64];
  int data_port;
  int data_sock = -1;
  FILE *fp = NULL;

  // Enter passive mode
  if (ftpEnterPassiveMode(control_sock, data_ip, &data_port) < 0)
    return -1;

  // Convert data_port to string
  char port_str[6]; // Maximum port number is 65535
  snprintf(port_str, sizeof(port_str), "%d", data_port);

  // Connect to data socket
  if (connectToServer(data_ip, port_str, &data_sock) <
      0) { // Correct port handling
    fprintf(stderr, "[ERROR] Failed to establish data connection.\n");
    return -1;
  }
  printf("[INFO] Data connection established to %s:%d.\n", data_ip, data_port);

  // Send RETR command
  char cmd[512];
  snprintf(cmd, sizeof(cmd), "RETR %s\r\n", filepath);
  if (sendCommand(control_sock, cmd, response, sizeof(response)) < 0) {
    fprintf(stderr, "[ERROR] Failed to send RETR command.\n");
    close(data_sock);
    return -1;
  }

  if (strncmp(response, "150", 3) != 0 && strncmp(response, "125", 3) != 0) {
    fprintf(stderr, "[ERROR] RETR command failed: %s", response);
    close(data_sock);
    return -1;
  }

  // Open local file for writing
  fp = fopen(local_filename, "wb");
  if (!fp) {
    perror("[ERROR] fopen()");
    close(data_sock);
    return -1;
  }

  printf("[INFO] Downloading '%s'...\n", local_filename);

  // Receive data
  char buffer[BUFFER_SIZE];
  ssize_t bytes_received;
  size_t total_bytes = 0;
  while ((bytes_received = recv(data_sock, buffer, sizeof(buffer), 0)) > 0) {
    if (fwrite(buffer, 1, bytes_received, fp) != (size_t)bytes_received) {
      fprintf(stderr, "[ERROR] Failed to write to file '%s'.\n",
              local_filename);
      fclose(fp);
      close(data_sock);
      return -1;
    }
    total_bytes += bytes_received;
    printf("[DEBUG] Downloaded %zu bytes.\n", total_bytes);
  }

  if (bytes_received < 0) {
    perror("[ERROR] recv()");
    fclose(fp);
    close(data_sock);
    return -1;
  }

  fclose(fp);
  close(data_sock);
  printf("[INFO] File '%s' downloaded successfully (%zu bytes).\n",
         local_filename, total_bytes);

  // Receive final response from control connection
  if (receiveFullResponse(control_sock, response, sizeof(response)) < 0) {
    fprintf(stderr,
            "[ERROR] Failed to receive final response after download.\n");
    return -1;
  }

  return 0;
}

int main(int argc, char **argv) {
  // Register signal handler for graceful shutdown
  signal(SIGINT, handle_sigint);

  if (argc != 2) {
    fprintf(stderr, "Usage: %s ftp://[user:password@]host/path/to/file\n",
            argv[0]);
    exit(EXIT_FAILURE);
  }

  FTPURL ftpURL;
  if (parseFTPURL(argv[1], &ftpURL) < 0) {
    fprintf(stderr, "[ERROR] Failed to parse FTP URL.\n");
    exit(EXIT_FAILURE);
  }

  // Sanitize file path
  char sanitized_path[512];
  if (sanitizeAndValidatePath(ftpURL.path, sanitized_path,
                              sizeof(sanitized_path)) < 0) {
    fprintf(stderr, "[ERROR] Invalid file path.\n");
    exit(EXIT_FAILURE);
  }

  // Determine local filename
  const char *filename = strrchr(sanitized_path, '/');
  if (filename)
    filename++;
  else
    filename = sanitized_path;

  if (strlen(filename) == 0) {
    fprintf(stderr, "[ERROR] Cannot determine local filename from path.\n");
    exit(EXIT_FAILURE);
  }

  // Determine transfer type based on file extension
  const char *transfer_type = determineTransferType(filename);

  // Establish control connection
  int control_sock = -1;
  if (connectToServer(ftpURL.host, "21", &control_sock) < 0) {
    fprintf(stderr, "[ERROR] Could not establish control connection.\n");
    exit(EXIT_FAILURE);
  }

  // Receive welcome message
  char response[RESPONSE_BUFFER_SIZE];
  if (receiveFullResponse(control_sock, response, sizeof(response)) < 0) {
    fprintf(stderr, "[ERROR] Failed to receive welcome message.\n");
    close(control_sock);
    exit(EXIT_FAILURE);
  }

  // Login to FTP server
  if (ftpLogin(control_sock, ftpURL.user, ftpURL.password) < 0) {
    fprintf(stderr, "[ERROR] FTP login failed.\n");
    close(control_sock);
    exit(EXIT_FAILURE);
  }

  // Set transfer type
  if (ftpSetTransferType(control_sock, transfer_type) < 0) {
    fprintf(stderr, "[ERROR] Failed to set transfer type.\n");
    close(control_sock);
    exit(EXIT_FAILURE);
  }

  // Download the file
  if (ftpDownloadFile(control_sock, sanitized_path, filename) < 0) {
    fprintf(stderr, "[ERROR] Failed to download file.\n");
    close(control_sock);
    exit(EXIT_FAILURE);
  }

  // Send QUIT command
  snprintf(response, sizeof(response), "QUIT\r\n");
  if (sendCommand(control_sock, response, response, sizeof(response)) < 0) {
    fprintf(stderr, "[ERROR] Failed to send QUIT command.\n");
    // Proceed to close even if QUIT fails
  } else {
    printf("[INFO] Disconnected from server.\n");
  }

  close(control_sock);
  return 0;
}

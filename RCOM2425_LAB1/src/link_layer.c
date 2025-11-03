// Link layer protocol implementation

#include "link_layer.h"
#include "serial_port.h"

// MISC
#define _POSIX_SOURCE 1 // POSIX compliant source
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>

// Define constants used in the protocol
#define FLAG 0x7E
#define A_TX 0x03   // Address field for commands sent by transmitter
#define A_RX 0x01   // Address field for commands sent by receiver
#define C_SET 0x03  // Control field for SET command
#define C_UA 0x07   // Control field for UA response
#define C_DISC 0x0B // Control field for DISC command
#define C_RR(r) ((r << 7) | 0x05)  // RR (Receive Ready) command
#define C_REJ(r) ((r << 7) | 0x01) // REJ (Reject) command
#define C_DATA(s) ((s << 6))       // Data frame control field
#define MAX_FRAME_SIZE                                                         \
  (2 * MAX_PAYLOAD_SIZE + 6) // Account for byte stuffing and control fields

// Global variables
static int fd;                // File descriptor for serial port
static struct termios oldtio; // Serial port settings to restore on closing

// Store the connection parameters globally
static LinkLayer connectionParams;

/////////////////////////////////////////////
// LLOPEN
/////////////////////////////////////////////
int llopen(LinkLayer connectionParameters) {
  // Store the connection parameters globally
  connectionParams = connectionParameters;

  // Open the serial port
  fd = openSerialPort(connectionParams.serialPort, connectionParams.baudRate);
  if (fd < 0) {
    perror("Error opening serial port");
    return -1;
  }

  if (connectionParams.role == LlTx) {
    // Transmitter sends SET and waits for UA
    unsigned char set[5] = {FLAG, A_TX, C_SET, A_TX ^ C_SET, FLAG};
    unsigned char byte;
    int state = 0;
    int attempts = 0;

    while (attempts < connectionParams.nRetransmissions) {
      // Send SET
      printf("Transmitter: Sending SET frame\n");
      ssize_t bytes_written = write(fd, set, 5);
      if (bytes_written != 5) {
        perror("Error writing SET frame");
        return -1;
      }

      // Wait for UA
      fd_set readfds;
      struct timeval timeout;
      FD_ZERO(&readfds);
      FD_SET(fd, &readfds);
      timeout.tv_sec = connectionParams.timeout;
      timeout.tv_usec = 0;

      int res = select(fd + 1, &readfds, NULL, NULL, &timeout);
      if (res > 0 && FD_ISSET(fd, &readfds)) {
        // Read response using state machine
        state = 0;
        printf("Transmitter: Waiting for UA frame\n");
        while (1) {
          int read_res = read(fd, &byte, 1);
          if (read_res < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
              // No data available, continue
              continue;
            } else {
              perror("llopen LlTx: read");
              return -1;
            }
          } else if (read_res == 0) {
            // No data read, continue
            continue;
          }

          printf("Transmitter: Read byte 0x%02X, State %d\n", byte, state);

          // State machine to parse UA frame
          switch (state) {
          case 0:
            if (byte == FLAG)
              state = 1;
            break;
          case 1:
            if (byte == A_RX)
              state = 2;
            else if (byte != FLAG)
              state = 0;
            break;
          case 2:
            if (byte == C_UA)
              state = 3;
            else if (byte == FLAG)
              state = 1;
            else
              state = 0;
            break;
          case 3:
            if (byte == (A_RX ^ C_UA))
              state = 4;
            else if (byte == FLAG)
              state = 1;
            else
              state = 0;
            break;
          case 4:
            if (byte == FLAG) {
              // Received valid UA frame
              printf(
                  "Transmitter: Received UA frame, connection established\n");
              return 1; // Connection established
            } else {
              state = 0;
            }
            break;
          default:
            state = 0;
            break;
          }
        }
      } else {
        // Timeout, resend SET
        printf("Transmitter: Timeout, resending SET frame (Attempt %d)\n",
               attempts + 1);
        attempts++;
      }
    }
    // Failed to establish connection
    printf("Transmitter: Failed to establish connection after %d attempts\n",
           attempts);
    closeSerialPort();
    return -1;
  } else if (connectionParams.role == LlRx) {
    // Receiver waits for SET and replies with UA
    unsigned char ua[5] = {FLAG, A_RX, C_UA, A_RX ^ C_UA, FLAG};
    unsigned char byte;
    int state = 0;

    printf("Receiver: Waiting for SET frame\n");

    while (1) {
      int res = read(fd, &byte, 1);
      if (res < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          // No data available, continue
          continue;
        } else {
          perror("llopen LlRx: read");
          return -1;
        }
      } else if (res == 0) {
        // No data read, continue
        continue;
      }

      printf("Receiver: Read byte 0x%02X, State %d\n", byte, state);

      // State machine to parse SET frame
      switch (state) {
      case 0:
        if (byte == FLAG)
          state = 1;
        break;
      case 1:
        if (byte == A_TX)
          state = 2;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 2:
        if (byte == C_SET)
          state = 3;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 3:
        if (byte == (A_TX ^ C_SET))
          state = 4;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 4:
        if (byte == FLAG) {
          // Received valid SET frame, send UA
          printf("Receiver: Received SET frame, sending UA\n");
          ssize_t bytes_written = write(fd, ua, 5);
          if (bytes_written != 5) {
            perror("Error writing UA frame");
            return -1;
          }
          printf("Receiver: UA frame sent, connection established\n");
          return 1; // Connection established
        } else {
          state = 0;
        }
        break;
      default:
        state = 0;
        break;
      }
    }
  }

  // Invalid role
  closeSerialPort();
  return -1;
}

/////////////////////////////////////////////
// LLWRITE
/////////////////////////////////////////////
int llwrite(int fd_unused, const unsigned char *buf, int bufSize) {
  static unsigned char sequenceNumber = 0;
  unsigned char frame[MAX_FRAME_SIZE];
  int frameSize = 0;
  int bytesWritten;
  int timeouts = 0;

  // Build the data frame
  frame[frameSize++] = FLAG;
  frame[frameSize++] = A_TX;
  frame[frameSize++] = C_DATA(sequenceNumber);
  frame[frameSize++] = A_TX ^ C_DATA(sequenceNumber);

  // Compute BCC2 and perform byte stuffing
  unsigned char BCC2 = 0x00;
  for (int i = 0; i < bufSize; i++) {
    BCC2 ^= buf[i];
    if (buf[i] == FLAG || buf[i] == 0x7D) {
      frame[frameSize++] = 0x7D;
      frame[frameSize++] = buf[i] ^ 0x20;
    } else {
      frame[frameSize++] = buf[i];
    }
  }

  // Add BCC2 with byte stuffing
  if (BCC2 == FLAG || BCC2 == 0x7D) {
    frame[frameSize++] = 0x7D;
    frame[frameSize++] = BCC2 ^ 0x20;
  } else {
    frame[frameSize++] = BCC2;
  }

  frame[frameSize++] = FLAG;

  if (frameSize >= MAX_FRAME_SIZE) {
    fprintf(stderr, "llwrite: Frame size exceeds buffer capacity\n");
    return -1;
  }

  while (timeouts < connectionParams.nRetransmissions) {
    // Write the frame to the serial port
    bytesWritten = write(fd, frame, frameSize);
    if (bytesWritten < 0) {
      perror("llwrite: write");
      return -1;
    }
    printf("llwrite: Data frame sent, waiting for acknowledgment\n");

    // Wait for acknowledgment
    unsigned char byte;
    int state = 0;
    fd_set readfds;
    struct timeval timeout;
    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    timeout.tv_sec = connectionParams.timeout;
    timeout.tv_usec = 0;

    int res = select(fd + 1, &readfds, NULL, NULL, &timeout);
    if (res > 0 && FD_ISSET(fd, &readfds)) {
      // Read response using state machine
      state = 0;
      printf("llwrite: Waiting for acknowledgment frame\n");
      int acknowledgmentReceived = 0; // Flag to indicate if we should resend
      while (!acknowledgmentReceived) {
        int read_res = read(fd, &byte, 1);
        if (read_res < 0) {
          if (errno == EAGAIN || errno == EWOULDBLOCK) {
            // No data available, continue
            continue;
          } else {
            perror("llwrite: read error");
            return -1;
          }
        } else if (read_res == 0) {
          // No data read, continue
          continue;
        }

        printf("llwrite: Read byte 0x%02X, State %d\n", byte, state);

        // State machine to parse acknowledgment
        switch (state) {
        case 0:
          if (byte == FLAG)
            state = 1;
          break;
        case 1:
          if (byte == A_RX)
            state = 2;
          else if (byte == FLAG)
            state = 1;
          else
            state = 0;
          break;
        case 2:
          if (byte == C_RR((sequenceNumber + 1) % 2)) {
            state = 3; // Positive acknowledgment
          } else if (byte == C_REJ(sequenceNumber)) {
            state = 6; // Negative acknowledgment
          } else if (byte == FLAG) {
            state = 1;
          } else {
            state = 0;
          }
          break;
        case 3:
          if (byte == (A_RX ^ C_RR((sequenceNumber + 1) % 2)))
            state = 4;
          else if (byte == FLAG)
            state = 1;
          else
            state = 0;
          break;
        case 4:
          if (byte == FLAG) {
            // Received valid RR frame
            printf("llwrite: Received RR, data acknowledged\n");
            sequenceNumber = (sequenceNumber + 1) % 2;
            return bytesWritten;
          } else {
            state = 0;
          }
          break;
        case 6:
          if (byte == (A_RX ^ C_REJ(sequenceNumber)))
            state = 7;
          else if (byte == FLAG)
            state = 1;
          else
            state = 0;
          break;
        case 7:
          if (byte == FLAG) {
            // Received valid REJ frame
            printf("llwrite: Received REJ, resending frame\n");
            acknowledgmentReceived = 1; // Set flag to resend frame
            break;
          } else {
            state = 0;
          }
          break;
        default:
          state = 0;
          break;
        }
      }
      // Resend frame immediately
      continue; // Continue to resend the frame
    } else if (res == 0) {
      // Timeout occurred
      timeouts++;
      printf("llwrite: Timeout, resending frame (Attempt %d)\n", timeouts);
      if (timeouts >= connectionParams.nRetransmissions) {
        printf("llwrite: Failed to receive acknowledgment after %d timeouts\n",
               timeouts);
        return -1;
      }
      // Resend frame in next iteration
    } else {
      perror("llwrite: select error");
      return -1;
    }
  }

  // Failed to get acknowledgment after maximum timeouts
  printf("llwrite: Failed to receive acknowledgment after %d timeouts\n",
         timeouts);
  return -1;
}

/////////////////////////////////////////////
// LLREAD
/////////////////////////////////////////////
int llread(unsigned char *packet, unsigned char controlPacket) {
  static unsigned char expectedSequenceNumber = 0;
  unsigned char frame[MAX_FRAME_SIZE];
  int frameSize = 0;
  int res;
  int state = 0;

  printf("llread: Waiting for data frame\n");

  while (1) {
    fd_set readfds;
    struct timeval timeout;
    FD_ZERO(&readfds);
    FD_SET(fd, &readfds);
    timeout.tv_sec = connectionParams.timeout;
    timeout.tv_usec = 0;

    res = select(fd + 1, &readfds, NULL, NULL, &timeout);
    if (res > 0 && FD_ISSET(fd, &readfds)) {
      unsigned char byte;
      res = read(fd, &byte, 1);
      if (res < 0) {
        perror("llread: read error");
        return -1;
      } else if (res == 0) {
        continue;
      }

      printf("llread: Read byte 0x%02X, State %d\n", byte, state);

      if (frameSize >= MAX_FRAME_SIZE) {
        fprintf(stderr, "llread: Frame size exceeds buffer capacity\n");
        return -1;
      }

      // State machine to parse data frame
      switch (state) {
      case 0:
        if (byte == FLAG) {
          frameSize = 0;
          frame[frameSize++] = byte;
          state = 1;
        }
        break;
      case 1:
        if (byte != FLAG) {
          frame[frameSize++] = byte;
          state = 2;
        }
        break;
      case 2:
        frame[frameSize++] = byte;
        state = 3;
        break;
      case 3:
        frame[frameSize++] = byte;
        state = 4;
        break;
      case 4:
        frame[frameSize++] = byte;
        if (byte == FLAG) {
          // Frame received
          goto frame_received;
        }
        break;
      default:
        state = 0;
        frameSize = 0;
        break;
      }
    } else if (res == 0) {
      // Timeout occurred
      printf("llread: Timeout waiting for data frame\n");
      continue;
    } else {
      perror("llread: select error");
      return -1;
    }
  }

frame_received:

  printf("llread: Frame received, size %d bytes\n", frameSize);

  // Verify frame
  if (frameSize < 6) {
    // Frame too short
    printf("llread: Frame too short\n");
    return -1;
  }

  // Verify addresses and control fields
  if (frame[1] != A_TX) {
    // Invalid address
    printf("llread: Invalid address field\n");
    return -1;
  }

  unsigned char receivedSequenceNumber = (frame[2] >> 6) & 0x01;

  // Verify BCC1
  if (frame[3] != (frame[1] ^ frame[2])) {
    // BCC1 error
    printf("llread: BCC1 error\n");
    // Send REJ
    unsigned char rej[5] = {FLAG, A_RX, C_REJ(expectedSequenceNumber),
                            A_RX ^ C_REJ(expectedSequenceNumber), FLAG};
    int bytes_written = write(fd, rej, 5);
    if (bytes_written < 0) {
      perror("llread: BCC1 REJ write");
      return -1;
    }
    // Continue to wait for the correct frame
    return -1;
  }

  // Check if sequence number is expected
  if (receivedSequenceNumber != expectedSequenceNumber) {
    // Unexpected sequence number
    printf("llread: Unexpected sequence number\n");
    // Send RR with expected sequence number (duplicate acknowledgment)
    unsigned char rr[5] = {FLAG, A_RX, C_RR((expectedSequenceNumber + 1) % 2),
                           A_RX ^ C_RR((expectedSequenceNumber + 1) % 2), FLAG};
    int bytes_written = write(fd, rr, 5);
    if (bytes_written < 0) {
      perror("llread: Unexpected sequence number RR write");
      return -1;
    }
    // Discard the frame and continue waiting for the correct frame
    return -1;
  }

  // Remove byte stuffing and extract data
  int dataStartIndex = 4;
  int dataEndIndex = frameSize - 2; // Exclude BCC2 and FLAG
  unsigned char BCC2 = 0x00;
  int packetSize = 0;

  for (int i = dataStartIndex; i < dataEndIndex; i++) {
    unsigned char currentByte = frame[i];
    if (currentByte == 0x7D) {
      i++;
      currentByte = frame[i] ^ 0x20;
    }
    if (packetSize >= MAX_PAYLOAD_SIZE) {
      fprintf(stderr, "llread: Packet size exceeds buffer capacity\n");
      return -1;
    }

    packet[packetSize++] = currentByte;
    BCC2 ^= currentByte;
  }

  // Verify BCC2
  unsigned char receivedBCC2 = frame[dataEndIndex];
  if (receivedBCC2 == 0x7D) {
    // Byte stuffing in BCC2
    receivedBCC2 = frame[++dataEndIndex] ^ 0x20;
  }
  if (BCC2 != receivedBCC2) {
    // BCC2 error
    printf("llread: BCC2 error\n");
    // Send REJ
    unsigned char rej[5] = {FLAG, A_RX, C_REJ(expectedSequenceNumber),
                            A_RX ^ C_REJ(expectedSequenceNumber), FLAG};
    int bytes_written = write(fd, rej, 5);
    if (bytes_written < 0) {
      perror("llread: BCC2 REJ write");
      return -1;
    }
    // Continue to wait for the correct frame
    return -1;
  }

  // Send RR
  unsigned char rr[5] = {FLAG, A_RX, C_RR((expectedSequenceNumber + 1) % 2),
                         A_RX ^ C_RR((expectedSequenceNumber + 1) % 2), FLAG};
  int bytes_written = write(fd, rr, 5);
  if (bytes_written < 0) {
    perror("llread: RR write");
    return -1;
  }
  printf("llread: Data frame accepted, RR sent\n");
  expectedSequenceNumber = (expectedSequenceNumber + 1) % 2;

  return packetSize;
}

/////////////////////////////////////////////
// LLCLOSE
/////////////////////////////////////////////
int llclose(int showStatistics) {
  // Depending on the role, close the connection accordingly
  if (connectionParams.role == LlTx) {
    // Transmitter sends DISC and waits for DISC
    unsigned char disc[5] = {FLAG, A_TX, C_DISC, A_TX ^ C_DISC, FLAG};
    unsigned char byte;
    int state = 0;
    int attempts = 0;
    int res;

    while (attempts < connectionParams.nRetransmissions) {
      // Send DISC
      printf("Transmitter: Sending DISC frame\n");
      int bytes_written = write(fd, disc, 5);
      if (bytes_written < 0) {
        perror("llclose LlTx: DISC write");
        return -1;
      }

      // Wait for DISC
      fd_set readfds;
      struct timeval timeout;
      FD_ZERO(&readfds);
      FD_SET(fd, &readfds);
      timeout.tv_sec = connectionParams.timeout;
      timeout.tv_usec = 0;

      res = select(fd + 1, &readfds, NULL, NULL, &timeout);
      if (res > 0 && FD_ISSET(fd, &readfds)) {
        // Read response using state machine
        state = 0;
        printf("Transmitter: Waiting for DISC frame from receiver\n");
        while (1) {
          int read_res = read(fd, &byte, 1);
          if (read_res < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
              // No data available, continue
              continue;
            } else {
              perror("llclose LlTx: read");
              return -1;
            }
          } else if (read_res == 0) {
            // No data read, continue
            continue;
          }

          printf("Transmitter: Read byte 0x%02X, State %d\n", byte, state);

          // State machine to parse DISC frame
          switch (state) {
          case 0:
            if (byte == FLAG)
              state = 1;
            break;
          case 1:
            if (byte == A_RX)
              state = 2;
            else if (byte != FLAG)
              state = 0;
            break;
          case 2:
            if (byte == C_DISC)
              state = 3;
            else if (byte == FLAG)
              state = 1;
            else
              state = 0;
            break;
          case 3:
            if (byte == (A_RX ^ C_DISC))
              state = 4;
            else if (byte == FLAG)
              state = 1;
            else
              state = 0;
            break;
          case 4:
            if (byte == FLAG) {
              // Received valid DISC frame
              printf("Transmitter: Received DISC, sending UA\n");
              // Send UA
              unsigned char ua[5] = {FLAG, A_TX, C_UA, A_TX ^ C_UA, FLAG};
              bytes_written = write(fd, ua, 5);
              if (bytes_written != 5) {
                perror("llclose LlTx: UA write");
                return -1;
              }
              printf("Transmitter: UA sent, connection closed\n");
              goto close_connection;
            } else {
              state = 0;
            }
            break;
          default:
            state = 0;
            break;
          }
        }
      } else {
        // Timeout, resend DISC
        printf("Transmitter: Timeout, resending DISC frame (Attempt %d)\n",
               attempts + 1);
        attempts++;
      }
    }
  } else if (connectionParams.role == LlRx) {
    // Receiver waits for DISC and replies with DISC
    unsigned char disc[5] = {FLAG, A_RX, C_DISC, A_RX ^ C_DISC, FLAG};
    unsigned char byte;
    int state = 0;

    printf("Receiver: Waiting for DISC frame\n");

    while (1) {
      int res = read(fd, &byte, 1);
      if (res < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
          // No data available, continue
          continue;
        } else {
          perror("llclose LlRx: read");
          return -1;
        }
      } else if (res == 0) {
        // No data read, continue
        continue;
      }

      printf("Receiver: Read byte 0x%02X, State %d\n", byte, state);

      // State machine to parse DISC frame
      switch (state) {
      case 0:
        if (byte == FLAG)
          state = 1;
        break;
      case 1:
        if (byte == A_TX)
          state = 2;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 2:
        if (byte == C_DISC)
          state = 3;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 3:
        if (byte == (A_TX ^ C_DISC))
          state = 4;
        else if (byte == FLAG)
          state = 1;
        else
          state = 0;
        break;
      case 4:
        if (byte == FLAG) {
          // Received valid DISC frame, send DISC
          printf("Receiver: Received DISC, sending DISC\n");
          int bytes_written = write(fd, disc, 5);
          if (bytes_written < 0) {
            perror("llclose LlRx: DISC write");
            return -1;
          }
          // Wait for UA
          printf("Receiver: Waiting for UA frame\n");
          state = 0;
          while (1) {
            int read_res = read(fd, &byte, 1);
            if (read_res < 0) {
              if (errno == EAGAIN || errno == EWOULDBLOCK) {
                // No data available, continue
                continue;
              } else {
                perror("llclose LlRx: read");
                return -1;
              }
            } else if (read_res == 0) {
              // No data read, continue
              continue;
            }

            printf("Receiver: Read byte 0x%02X, State %d\n", byte, state);

            // State machine to parse UA frame
            switch (state) {
            case 0:
              if (byte == FLAG)
                state = 1;
              break;
            case 1:
              if (byte == A_TX)
                state = 2;
              else if (byte == FLAG)
                state = 1;
              else
                state = 0;
              break;
            case 2:
              if (byte == C_UA)
                state = 3;
              else if (byte == FLAG)
                state = 1;
              else
                state = 0;
              break;
            case 3:
              if (byte == (A_TX ^ C_UA))
                state = 4;
              else if (byte == FLAG)
                state = 1;
              else
                state = 0;
              break;
            case 4:
              if (byte == FLAG) {
                // Received valid UA frame
                printf("Receiver: Received UA, connection closed\n");
                goto close_connection;
              } else {
                state = 0;
              }
              break;
            default:
              state = 0;
              break;
            }
          }
        } else {
          state = 0;
        }
        break;
      default:
        state = 0;
        break;
      }
    }
  }

close_connection:

  // Restore the old port settings
  if (tcsetattr(fd, TCSANOW, &oldtio) == -1) {
    perror("tcsetattr");
    return -1;
  }

  closeSerialPort();

  if (showStatistics) {
    // Print statistics
    printf("Connection closed. Statistics:\n");
  }

  return 1;
}
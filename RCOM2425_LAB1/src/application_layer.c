// Application layer protocol implementation

#include "application_layer.h"
#include "link_layer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

// timeval structures for start and end times
struct timeval startTime, endTime;

// Function prototypes
unsigned char *getControlPacket(int controlField, const char *filename,
                                unsigned long fileSize, unsigned int *size);
unsigned char *getData(FILE *file, long int length);
unsigned char *getDataPacket(unsigned char sequence, unsigned char *data,
                             int dataSize, unsigned int *size);
unsigned char *parseControlPacket(unsigned char *packet, int size,
                                  unsigned long int *fileSize);
void parseDataPacket(const unsigned char *packet, const unsigned int packetSize,
                     unsigned char *buffer);

void applicationLayer(const char *serialPort, const char *role, int baudRate,
                      int nTries, int timeout, const char *filename) {
  LinkLayer linkLayer;
  strcpy(linkLayer.serialPort, serialPort);
  linkLayer.role = strcmp(role, "tx") == 0 ? LlTx : LlRx;
  linkLayer.baudRate = baudRate;
  linkLayer.nRetransmissions = nTries;
  linkLayer.timeout = timeout;

  if (llopen(linkLayer) < 0) {
    fprintf(stderr, "Failed to establish link layer connection\n");
    return;
  }

  // Get start time
  gettimeofday(&startTime, NULL);

  switch (linkLayer.role) {
  case LlTx: { // transmitter
    // Use the filename provided as a command-line argument
    // rb -> read mode, binary
    FILE *file = fopen(filename, "rb");
    if (file == NULL) {
      fprintf(stderr, "Failed to open file %s\n", filename);
      return;
    }
    printf("Opening file '%s' in read mode\n", filename);

    // Move the file pointer to the end of the file to determine the file size
    fseek(file, 0L, SEEK_END);
    long fileSize = ftell(file);
    // Reset the file pointer to the beginning of the file
    fseek(file, 0L, SEEK_SET);

    unsigned int controlPacketSize = 0;
    unsigned char *controlPacketStart =
        getControlPacket(2, filename, fileSize, &controlPacketSize);

    if (llwrite(0, controlPacketStart, controlPacketSize) < 0) {
      fprintf(stderr, "Failed to send control packet\n");
      return;
    }

    unsigned char sequence = 0;
    unsigned char *buffer = getData(file, fileSize);
    int maxDataSize =
        MAX_PAYLOAD_SIZE - 4; // Subtract header size (1+1+2 bytes)

    long remainingBytes = fileSize;
    unsigned char *bufferPtr = buffer;

    while (remainingBytes > 0) {
      int dataSize =
          (remainingBytes > maxDataSize) ? maxDataSize : remainingBytes;
      unsigned int packetSize = 0;
      unsigned char *packet =
          getDataPacket(sequence, bufferPtr, dataSize, &packetSize);
      if (llwrite(0, packet, packetSize) < 0) {
        fprintf(stderr, "Failed to send data packet\n");
        free(packet);
        free(buffer);
        fclose(file);
        return;
      }
      // Update the remaining bytes
      remainingBytes -= dataSize;
      // Move the buffer pointer forward
      bufferPtr += dataSize;
      // Increment sequence number, wrapping at 256
      sequence = (sequence + 1) % 256;
      free(packet);
    }

    unsigned char *controlPacketEnd =
        getControlPacket(3, filename, fileSize, &controlPacketSize);
    if (llwrite(0, controlPacketEnd, controlPacketSize) == -1) {
      printf("Exit: error in end packet\n");
      exit(-1);
    }

    llclose(1);
    free(controlPacketStart);
    free(controlPacketEnd);
    free(buffer);
    fclose(file);
    break;
  }

  case LlRx: { // receiver
    unsigned char *controlPacket = (unsigned char *)malloc(MAX_PAYLOAD_SIZE);
    if (controlPacket == NULL) {
      perror("Failed to allocate memory for controlPacket");
      return;
    }
    int controlPacketSize = -1;
    while ((controlPacketSize = llread(controlPacket, 0)) < 0)
      ;

    unsigned long int rxFileSize = 0;
    unsigned char *fileName =
        parseControlPacket(controlPacket, controlPacketSize, &rxFileSize);

    // Use the filename provided as a command-line argument
    // wb -> write mode, binary
    FILE *rxFile = fopen(filename, "wb");
    if (rxFile == NULL) {
      fprintf(stderr, "Failed to open file %s\n", filename);
      return;
    }

    printf("Opening file '%s' in write mode\n", filename);

    while (1) {
      unsigned char *dataPacket = (unsigned char *)malloc(MAX_PAYLOAD_SIZE);
      if (dataPacket == NULL) {
        perror("Failed to allocate memory for dataPacket");
        fclose(rxFile);
        return;
      }
      int dataPacketSize = llread(dataPacket, 0);
      if (dataPacketSize < 0) {
        free(dataPacket);
        continue;
      }

      if (dataPacket[0] == 3) { // Control END packet
        free(dataPacket);
        break;
      } else if (dataPacket[0] == 1) { // Data packet
        unsigned int dataSize = (dataPacket[2] << 8) | dataPacket[3];
        if (dataSize > dataPacketSize - 4) {
          fprintf(stderr, "applicationLayer: Data size exceeds packet size\n");
          free(dataPacket);
          continue;
        }
        unsigned char *buffer = (unsigned char *)malloc(dataSize);
        if (buffer == NULL) {
          perror("Failed to allocate memory for buffer");
          free(dataPacket);
          fclose(rxFile);
          return;
        }
        parseDataPacket(dataPacket, dataPacketSize, buffer);
        fwrite(buffer, sizeof(unsigned char), dataSize, rxFile);
        free(buffer);
      }
      free(dataPacket);
    }

    fclose(rxFile);
    free(controlPacket);
    free(fileName);
    // Get end time
    gettimeofday(&endTime, NULL);
    llclose(1);
    break;
  }

  default:
    exit(-1);
    break;
  }
  // Elapsed execution time  
  double elapsedTime = (endTime.tv_sec - startTime.tv_sec) +
                       (endTime.tv_usec - startTime.tv_usec) / 1e6;
  printf("Total execution time: %.3f seconds\n", elapsedTime);
  exit(0);
}

unsigned char *getControlPacket(int controlField, const char *filename,
                                unsigned long fileSize, unsigned int *size) {

  unsigned long tempFileSize = fileSize;
  int L1 = 0;
  while (tempFileSize > 0) {
    tempFileSize >>= 8;
    L1++;
  }

  const int L2 = strlen(filename);
  *size = 1 + 2 + L1 + 2 + L2;
  unsigned char *packet = (unsigned char *)malloc(*size);

  unsigned int pos = 0;
  packet[pos++] = controlField;
  packet[pos++] = 0;
  packet[pos++] = L1;

  for (unsigned char i = 0; i < L1; i++) {
    packet[2 + L1 - i] = fileSize & 0xFF;
    fileSize >>= 8;
  }
  pos += L1;
  packet[pos++] = 1;
  packet[pos++] = L2;
  memcpy(packet + pos, filename, L2);
  return packet;
}

unsigned char *getData(FILE *fd, long int fileLength) {
  unsigned char *content =
      (unsigned char *)malloc(sizeof(unsigned char) * fileLength);
  int read_content = fread(content, sizeof(unsigned char), fileLength, fd);
  if (read_content != fileLength) {
    fprintf(stderr, "Failed to read file\n");
    exit(-1);
  }
  return content;
}

unsigned char *getDataPacket(unsigned char sequence, unsigned char *data,
                             int dataSize, unsigned int *packetSize) {

  *packetSize = 1 + 1 + 2 + dataSize;
  unsigned char *packet = (unsigned char *)malloc(*packetSize);

  packet[0] = 1;
  packet[1] = sequence;
  packet[2] = dataSize >> 8 & 0xFF;
  packet[3] = dataSize & 0xFF;
  memcpy(packet + 4, data, dataSize);

  return packet;
}

unsigned char *parseControlPacket(unsigned char *packet, int size,
                                  unsigned long int *fileSize) {

  // File Size
  unsigned char fileSizeNBytes = packet[2];
  unsigned char fileSizeAux[fileSizeNBytes];
  memcpy(fileSizeAux, packet + 3, fileSizeNBytes);

  // Initialize output param fileSize to 0
  *fileSize = 0;
  for (unsigned int i = 0; i < fileSizeNBytes; i++) {
    *fileSize = (*fileSize << 8) | packet[3 + i];
  }

  // File Name
  unsigned char fileNameNBytes = packet[3 + fileSizeNBytes + 1];
  unsigned char *name =
      (unsigned char *)malloc(fileNameNBytes + 1); // +1 for null terminator
  if (name == NULL) {
    perror("Failed to allocate memory for file name");
    return NULL;
  }
  memcpy(name, packet + 3 + fileSizeNBytes + 2, fileNameNBytes);
  name[fileNameNBytes] = '\0'; // Add null terminator

  return name;
}
void parseDataPacket(const unsigned char *packet, const unsigned int packetSize,
                     unsigned char *buffer) {
  unsigned int dataSize = (packet[2] << 8) | packet[3];
  if (dataSize > packetSize - 4) {
    fprintf(stderr, "parseDataPacket: Data size exceeds packet size\n");
    return;
  }
  memcpy(buffer, packet + 4, dataSize);
}

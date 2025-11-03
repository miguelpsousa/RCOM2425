# RCOM Labs Repository

This repository contains two networking lab projects for the RCOM course in development of client-server applications using C, focusing on data communication protocols, sockets, and TCP/IP networking concepts.

## Lab 1: Data Link Layer Stop-and-Wait ARQ Protocol

### Description

Lab 1 involves the implementation of a data link layer protocol, specifically a **Stop-and-Wait Automatic Repeat reQuest (ARQ)** protocol. This protocol is designed to ensure reliable data transmission by implementing error detection and retransmission mechanisms.

### Key Features

- Implementation of Stop-and-Wait ARQ for reliable data transfer.
- Error handling and retransmission of lost or corrupted frames.
- Acknowledgment and timeout mechanisms to manage data packet flow.

### Learning Objectives

- Understand data link layer error control mechanisms.
- Implement and test ARQ protocols.
- Gain hands-on experience with fundamental concepts in reliable data transfer.

---

## Lab 2: Simple FTP Client Application

### Description

Lab 2 involves developing a simple FTP client application that downloads a single file from an FTP server, following the **File Transfer Protocol (FTP)** as described in [RFC 959](https://tools.ietf.org/html/rfc959). The application adheres to **URL syntax** from [RFC 1738](https://tools.ietf.org/html/rfc1738) and supports basic functionalities such as connecting to the server, logging in, and retrieving files.

### Project Requirements

- Implement FTP protocol with limited support:
  - Parse and handle FTP URLs in the format:

    ```
    ftp://[<user>:<password>@]<host>/<url-path>
    ```

  - Establish an FTP control connection to the server.
  - Initiate and manage a passive data connection for file transfer.
  - Successfully download a file from the server, saving it to the current working directory (CWD) or indicating failure and its cause.

### Steps and Tasks

1. **Experiments Using Telnet**:
   - Perform experiments with Telnet application to understand FTP commands.
   - Focus on interactions within Telnet for FTP, SMTP, POP, and HTTP protocols.

2. **Design and Specification**:
   - Define the design of a simple download application that:
     - Connects to the server and logs in.
     - Enters passive mode.
     - Downloads a file and saves it to the CWD.
     - Indicates the failure phase in case of unsuccessful downloads.

3. **Implementation**:
   - Implement the FTP client using C.
   - Reuse `clientTCP.c` for TCP connection handling and `getip.c` for IP address resolution.

### Challenging Programming Aspects

- DNS resolution and IP address retrieval using `gethostbyname`.
- Socket programming and control connection establishment.
- Passive mode data connection handling.
- Implementing the FTP client in alignment with RFC 959 and 1738 specifications.

### Learning Objectives

- Grasp the **client-server model** and its specifics in TCP/IP.
- Understand application protocols and URL structures.
- Study FTP in detail and its associated RFCs.
- Use sockets and manage TCP connections in C.
- Apply DNS resolution within a client program.

### Usage

After building the project binaries (`clienttcp` and `getip`), you can run the programs as follows:

```bash
# Run the clientTCP to download a file via FTP
make run_client

# Run getip to resolve a hostname or IP address
make run_getip HOSTNAME=<hostname or IP>

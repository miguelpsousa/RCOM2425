/**
 * Modified code to get the IP address from hostname or IP address input.
 */
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[]) {
  struct hostent *h;
  struct in_addr ip_addr;

  if (argc != 2) {
    fprintf(stderr, "Usage: %s <hostname or IP address>\n", argv[0]);
    exit(-1);
  }

  // Check if the input is a valid IP address
  if (inet_pton(AF_INET, argv[1], &ip_addr) == 1) {
    // The argument is a valid IP address
    h = gethostbyaddr(&ip_addr, sizeof(ip_addr), AF_INET);
    if (h == NULL) {
      herror("gethostbyaddr()");
      exit(-1);
    }
    printf("IP Address : %s\n", argv[1]);
    printf("Host name  : %s\n", h->h_name);
  } else {
    // Assume the argument is a hostname
    h = gethostbyname(argv[1]);
    if (h == NULL) {
      herror("gethostbyname()");
      exit(-1);
    }
    printf("Host name  : %s\n", h->h_name);
    printf("IP Address : %s\n", inet_ntoa(*((struct in_addr *)h->h_addr_list[0])));
  }

  return 0;
}

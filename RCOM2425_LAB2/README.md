EXP 1:

**_What are the ARP packets and what are they used for?_**

- ARP (Address Resolution Protocol) packets are used to map an IP address to a MAC (Media Access Control) address in a local network.
- ARP is essential for communication in a network because devices use IP addresses to identify destinations at the network layer but need MAC addresses to send frames at the link layer.
  
**_What are the MAC and IP addresses of ARP packets and why?_**

  IP Address: 172.16.40.254 (Tux44's IP address)
  IP Address: 172.16.40.1 (Tux43's IP address)

  MAC adress: 00:08:54:57:f5:e1 (Tux44's MAC address)
  MAC adress: 00:c0:df:08:92:cb (Tux43's MAC address)

**_What packets does the ping command generate?_**
- The ping command generates ICMP (Internet Control Message Protocol) packets.
  Specifically:
  - ICMP Echo Request: Sent by the source to check connectivity.
  - ICMP Echo Reply: Sent by the destination as a response.
  If the destination is reachable, there will be a series of Echo Request and Echo Reply packets.

**_What are the MAC and IP addresses of the ping packets?_**

- ICMP Echo Request
  Source MAC Address: The MAC address of Tux43 - 00:c0:df:08:92:cb .
  Destination MAC Address: The MAC address of Tux44 - 00:08:54:57:f5:e1.
  Source IP Address: The IP address of Tux43 - 172.16.40.1.
  Destination IP Address: The IP address of Tux44 - 172.16.40.254.

- ICMP Echo Reply
  Source MAC Address: The MAC address of Tux44 - 00:08:54:57:f5:e1.
  Destination MAC Address: The MAC address of Tux43 - 00:c0:df:08:92:cb.
  Source IP Address: The IP address of Tux44 - 172.16.40.254.
  Destination IP Address: The IP address of Tux43 - 172.16.40.1.

**_How to determine if a receiving Ethernet frame is ARP, IP, or ICMP?_**

  EtherType Field in Ethernet Frame:
  - ARP: EtherType is 0x0806.
  - IP (IPv4): EtherType is 0x0800.
  - IPv6: EtherType is 0x86DD.
  - For ICMP, look at the Protocol Field in the IP header:
    ICMP: Protocol Number is 1.

**_How to determine the length of a receiving frame?_**

The total length of an Ethernet frame can be determined by:

- Examining Frame Data:
  Ethernet frames typically have a Length/Type field that specifies the size of the payload.
- Using Packet Capture Tools:
  Tools like Wireshark display the total frame length, including headers and payload.
- Manually Calculating:
  . Add the lengths of the headers:
  . Ethernet Header: 14 bytes
  . Payload (depends on protocol): Variable
  . Frame Check Sequence (FCS): 4 bytes
  For example, an Ethernet frame with 46 bytes of data would be 14 + 46 + 4 = 64 bytes.

**_What is the loopback interface and why is it important?_**

The loopback interface is a virtual network interface used by a computer to communicate with itself.

  - IP Address: Typically 127.0.0.1 (IPv4) or ::1 (IPv6).
  - Purpose:
    . Test network stack functionality without requiring physical hardware.
    . Allow local applications to communicate as if they were on a network.
    . Debug and develop network applications locally.

  The loopback interface is critical for troubleshooting and ensuring that the networking software stack is functioning properly.

    
EXP 2:

_**How to configure bridge Y0?**_

1 - Creating a bridge (bridgeY0)
» /interface bridge add name=bridgeY0
» /interface bridge print

2 - Add port1 to bridgeY0
» /interface bridge port add bridge=bridgeY0 interface=ether1
» /interface bridge port print

3 - Show bridges and ports
» /interface bridge port print brief


_**How many broadcast domains are there? How can you conclude it from the logs?**_

**How many broadcast domains are there?**  
There is one broadcast domain in this network.  

**How can you conclude it from the logs?**  
The logs show MDNP packets (`255.255.255.255`) and ARP requests (`FF:FF:FF:FF:FF:FF`), which are broadcasted to all devices in the network, indicating a single broadcast domain. Additionally, there are no VLAN tags (`802.1Q`) present in the logs, meaning the network is not segmented. CDP traffic further confirms that all devices are operating within the same layer-2 broadcast domain.

EXP 3:

**What routes are there in the tuxes? What are their meaning?**
**What information does an entry of the forwarding table contain?**
**What ARP messages, and associated MAC addresses, are observed and why?**
**What ICMP packets are observed and why?**
**What are the IP and MAC addresses associated to ICMP packets and why?**

EXP 4:

_**How to configure a static route in a commercial router?**_

A static route can be added with the following command:
>> /ip route add dst-address=172.16.10.0/24 gateway=172.16.11.253
This adds a route to the destination network 172.16.10.0/24 via the next-hop gateway 172.16.11.253.


_**What are the paths followed by the packets, with and without ICMP redirect enabled, in the experiments carried out and why?**_

*With ICMP redirect enabled:*

- When tuxY2 sends packets to tuxY3, it initially routes them through Rc if Rc is configured as the gateway for 172.16.0.0/24.
Rc detects that the optimal path is through tuxY4 and sends an ICMP Redirect to tuxY2, instructing it to send packets directly to tuxY4.
Subsequent packets are sent directly from tuxY2 to tuxY4.

*Without ICMP redirect enabled:*

- tuxY2 continues to send packets to Rc, which forwards them to tuxY4. This creates an indirect path, increasing latency and potentially overloading Rc.

_**How to configure NAT in a commercial router?**_

1. Disable the default NAT rule (if necessary):

>> /ip firewall nat disable 0

This disables the default NAT rule, ensuring only the new, custom NAT rules are applied.

2. Add a NAT rule for masquerading traffic:

>> /ip firewall nat add chain=srcnat action=masquerade out-interface=ether1

. chain=srcnat: Specifies that the rule applies to source NAT (SNAT).
. action=masquerade: Dynamically translates private IPs to the router's public IP.
. out-interface=ether1: Indicates that NAT applies to traffic leaving through the ether1 interface.

_**What does NAT do?**_

NAT (Network Address Translation) translates private IP addresses within a local network to a public IP address for outgoing traffic and vice versa for incoming traffic. It allows multiple devices in a private network to share a single public IP address, conserving IPv4 addresses and improving security by hiding internal network details from external networks.

_**What happens when tuxY3 pings the FTP server with the NAT disabled? Why?**_

- What happens: Without NAT, tuxY3 cannot communicate with the FTP server (172.16.1.10) because the source IP address of the packets (e.g., 172.16.0.x) is not routable in the external network.
  
- Why: NAT is required to translate the source IP (private) to a public or routable IP that the external network (including the FTP server) can understand. Without this translation, the FTP server does not know how to send responses back to tuxY3.


EXP 5:

**How to configure the DNS service in a host?**
Open the DNS configuration file:

>> sudo nano /etc/resolv.conf

Add the DNS server entry:

>> nameserver 10.227.20.3

This sets the DNS server to services.netlab.fe.up.pt (10.227.20.3).

Save the file and exit.

Test the DNS configuration by pinging a hostname, such as:

>> ping ftp.netlab.fe.up.pt

If the DNS is configured correctly, the hostname will resolve to its IP address.


**What packets are exchanged by DNS and what information is transported**

Absolutely. Let's build an Ethernet receive-path driver in QEMU and use it to understand how Linux handles incoming network packets and deferred processing.

Since you already understand `request_irq()` and have successfully used the GPIO simulator, we can build on that knowledge.

There is one important distinction I want you to understand before coding.

## **1. How a real Ethernet driver receives packets**

When an Ethernet controller receives a packet, the general flow is:

**Ethernet hardware**

Packet arrives in the RX buffer

**Interrupt handler (Top Half)**

Acknowledge/mask the interrupt and schedule deferred processing

**Deferred processing**

Usually NAPI for packet reception; workqueues for suitable background tasks

**Linux network stack**

Ethernet protocol processing, IP, TCP/UDP

**Userspace application**

Receives data through a socket

### **Why NAPI instead of a workqueue?**

An important detail: production Ethernet drivers normally use **NAPI** for receive-packet processing.

NAPI is designed for high-throughput packet reception. It avoids generating one interrupt for every packet and instead processes packets in batches.

Workqueues are useful for deferred tasks that can sleep, such as device configuration, recovery operations, and other background work.

We will learn both, but first use a workqueue to understand deferred execution.

## **2. Our practical lab**

I suggest implementing an educational virtual Ethernet driver with the following architecture:

- Register a virtual network interface using `register_netdev()`.
- Create a workqueue using `alloc_workqueue()`.
- Simulate the arrival of an Ethernet packet.
- Schedule deferred processing using `schedule_work()`.
- Allocate an `sk_buff` using `alloc_skb()`.
- Populate an Ethernet frame.
- Pass the received packet into the Linux network stack using `netif_rx()`.
- Observe the packet at the network interface.

This will let us learn the real Linux networking APIs without needing a physical Ethernet controller.

Lab 2 — Workqueue-based packet reception

## **3. APIs we will learn**

| API                   | Purpose                           |
| --------------------- | --------------------------------- |
| `register_netdev()`   | Register network interface        |
| `alloc_workqueue()`   | Create workqueue                  |
| `INIT_WORK()`         | Initialize work item              |
| `schedule_work()`     | Schedule deferred execution       |
| `container_of()`      | Retrieve driver context           |
| `alloc_skb()`         | Allocate packet buffer            |
| `skb_put()`           | Add packet data                   |
| `eth_type_trans()`    | Set Ethernet protocol information |
| `netif_rx()`          | Submit packet to network stack    |
| `unregister_netdev()` | Remove network interface          |

## **4. Proposed project structure**

We'll create another driver in your existing project:

```
embedded-linux-project/
├── drivers/
│   ├── gpio_irq_demo/
│   │   ├── gpio_irq_demo.c
│   │   └── Makefile
│   │
│   └── virtual_eth/
│       ├── virtual_eth.c
│       └── Makefile
│
├── kernel/
├── rootfs/
└── images/
```

## **5. Our learning checkpoints**

1. Register a virtual Ethernet device (`ethX`).
2. Understand `struct net_device` and `struct sk_buff`.
3. Implement the workqueue.
4. Generate a simulated Ethernet frame.
5. Pass the frame into the Linux network stack.
6. Verify packet reception using a userspace application.
7. Understand how this design differs from a real Ethernet driver using IRQ and NAPI.


Great. Let's continue with the **Ethernet driver development in QEMU**, using the same ARM64 Linux 6.6 environment.

We'll build a small **software-based virtual Ethernet driver**. It won't control a physical Ethernet chip; instead, it will let us learn how Linux network drivers work, especially how a driver hands received packets to the network stack.

We'll do this incrementally:

1. Register a virtual network interface (`net_device`).
2. Understand `struct net_device` and `struct sk_buff`.
3. Add a workqueue to defer packet processing.
4. Generate a test Ethernet frame and inject it into the network stack.
5. Verify packet reception from userspace.
6. Compare this approach with the IRQ + NAPI model used by real Ethernet drivers.

One important distinction: **workqueues are useful for deferred work that may sleep; NAPI is the usual mechanism for processing batches of received packets efficiently.** We'll use a workqueue here as a learning exercise.

## **Checkpoint 1: Register a virtual Ethernet interface**

Our first goal is simple: load a kernel module and see a new network interface appear in Linux.

### **1. Create the driver source**

Create this directory on your Ubuntu host:

```
mkdir -p ~/embedded-linux-project/drivers/virtual_eth
cd ~/embedded-linux-project/drivers/virtual_eth
```

Create `virtual_eth.c`:

```

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/netdevice.h>
#include <linux/etherdevice.h>

#define DRIVER_NAME "virtual_eth"

static int virtual_eth_open(struct net_device *dev)
{
    netif_start_queue(dev);

    pr_info("virtual_eth: interface opened\n");
    return 0;
}

static int virtual_eth_stop(struct net_device *dev)
{
    netif_stop_queue(dev);

    pr_info("virtual_eth: interface stopped\n");
    return 0;
}

static netdev_tx_t virtual_eth_start_xmit(
    struct sk_buff *skb,
    struct net_device *dev)
{
    /* We will implement packet handling later. */
    dev_kfree_skb(skb);

    return NETDEV_TX_OK;
}

static const struct net_device_ops virtual_eth_ops = {
    .ndo_open       = virtual_eth_open,
    .ndo_stop       = virtual_eth_stop,
    .ndo_start_xmit = virtual_eth_start_xmit,
};

static struct net_device *virtual_dev;

static int __init virtual_eth_init(void)
{
    int ret;

    virtual_dev = alloc_netdev(
        0,
        "veth%d",
        NET_NAME_UNKNOWN,
        ether_setup
    );

    if (!virtual_dev)
        return -ENOMEM;

    virtual_dev->netdev_ops = &virtual_eth_ops;

    eth_hw_addr_random(virtual_dev);

    ret = register_netdev(virtual_dev);
    if (ret) {
        pr_err("virtual_eth: register_netdev failed\n");
        free_netdev(virtual_dev);
        return ret;
    }

    pr_info("virtual_eth: registered interface %s\n",
            virtual_dev->name);

    return 0;
}

static void __exit virtual_eth_exit(void)
{
    unregister_netdev(virtual_dev);
    free_netdev(virtual_dev);

    pr_info("virtual_eth: driver unloaded\n");
}

module_init(virtual_eth_init);
module_exit(virtual_eth_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Embedded Linux Learning");
MODULE_DESCRIPTION("Educational virtual Ethernet driver");

```

### **2. Understand the important parts**

| Function / structure | Purpose                                                  |
| -------------------- | -------------------------------------------------------- |
| `alloc_netdev()`     | Allocates a Linux network device                         |
| `ether_setup`        | Initializes Ethernet-specific defaults                   |
| `net_device_ops`     | Defines operations provided by our driver                |
| `register_netdev()`  | Registers the interface with the Linux network subsystem |
| `ndo_open()`         | Called when the interface is brought up                  |
| `ndo_stop()`         | Called when the interface is brought down                |
| `ndo_start_xmit()`   | Called when the network stack wants to transmit a packet |

A useful distinction: `ndo_start_xmit()` is the **transmit path**, not the receive path. For now, we simply free transmitted packets. We'll implement receive processing in a later checkpoint.

### **3. Create the Makefile**

Create a `Makefile` in the same directory:

```
obj-m += virtual_eth.o

KDIR := $(HOME)/embedded-linux-project/kernel/linux-6.6
ARCH := arm64
CROSS_COMPILE := aarch64-linux-gnu-

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
```

Make sure the indentation before `$(MAKE)` is a tab.

Build it:

```
make
```

You should get:

```
virtual_eth.ko
```

### **4. Copy the module into your QEMU root filesystem**

On your host:

```
cp virtual_eth.ko \
  ~/embedded-linux-project/rootfs/root/
```

Regenerate the initramfs:

```
cd ~/embedded-linux-project/rootfs

sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

Boot QEMU using your existing command.

### **5. Test inside QEMU**

Load the driver:

```
insmod /root/virtual_eth.ko
```

Check the kernel log:

```
dmesg | tail
```

List network interfaces:

```
ls /sys/class/net
```

You should see a new interface, typically:

```
lo
veth0
```

You can also inspect:

```
cat /proc/net/dev
```

Bring the interface up if the `ip` command is available:

```
ip link set veth0 up
ip link show veth0
```

Finally, unload the driver:

```
rmmod virtual_eth
```

The `veth0` interface should disappear.

**Your checkpoint:** Build and load this module, then confirm that `veth0` appears in `/sys/class/net`.

Once that works, we'll look inside `struct net_device` and `struct sk_buff`, then add the workqueue-based receive path.

**Let's start with Checkpoint 1: registering our virtual Ethernet device.** We'll build it incrementally, just as we did with the GPIO interrupt driver, and won't move to packet processing until the network interface is working.


Excellent! That confirms our module successfully registered a network interface with the Linux networking subsystem.

Now let's understand two important structures before adding packet handling:

- `struct net_device`: represents the network interface itself (`veth0`).
- `struct sk_buff`: represents an individual network packet as it moves through the Linux networking stack.

## **Checkpoint 2: Understand&#x20;**`net_device`**&#x20;and&#x20;**`sk_buff`

### **1.&#x20;**`struct net_device`

Think of `struct net_device` as the Linux kernel's representation of a network interface.

Our driver allocated it using:

```
virtual_dev = alloc_netdev(
    0,
    "veth%d",
    NET_NAME_UNKNOWN,
    ether_setup
);
```

The kernel fills in many fields, while our driver configures fields and callbacks relevant to its device.

Some important fields:

| Field        | Meaning                           |
| ------------ | --------------------------------- |
| `name`       | Interface name, e.g. `veth0`      |
| `dev_addr`   | Interface MAC address             |
| `mtu`        | Maximum transmission unit         |
| `netdev_ops` | Driver's operation callbacks      |
| `flags`      | Interface flags, such as `IFF_UP` |
| `stats`      | Network statistics                |

For example, inside the driver:

```
pr_info("Interface: %s\n", virtual_dev->name);
pr_info("MTU: %d\n", virtual_dev->mtu);
```

### **2.&#x20;**`struct sk_buff`

This is one of the most important Linux networking structures.

Whenever Linux processes a network packet, it commonly represents that packet using an `sk_buff`, often called an *skb*.

Conceptually:

**An Ethernet packet**

**Ethernet**

Header

**IP packet**

Payload

Conceptual packet layout

**Linux representation**

**struct sk_buff**

- `head` – start of allocated packet buffer
- `data` – start of current packet data
- `tail` – end of valid packet data
- `end` – end of allocated buffer
- `len` – packet data length
- `dev` – associated network device
- `protocol` – packet protocol

The `sk_buff` structure contains metadata and pointers describing the packet buffer. It is not itself the packet's raw bytes.

### **3. Where does the driver use&#x20;**`sk_buff`**?**

In our current driver, look at this callback:

```
static netdev_tx_t virtual_eth_start_xmit(
    struct sk_buff *skb,
    struct net_device *dev)
{
    dev_kfree_skb(skb);

    return NETDEV_TX_OK;
}
```

Linux calls this function when it wants our network driver to transmit a packet.

- `skb` contains the packet.
- `dev` identifies the network interface.
- `dev_kfree_skb()` releases the packet because our toy driver doesn't transmit it anywhere.

For receiving packets, we'll create or obtain an skb and pass it to the networking stack using `netif_rx()`.

## **Checkpoint 3: Introduce a workqueue**

Now let's introduce deferred processing.

Imagine a hardware Ethernet controller receives a packet and generates an interrupt. The interrupt handler should do only minimal work. It can schedule further processing to happen later in a workqueue.

Our virtual driver has no real hardware interrupt, so we'll simulate a packet-arrival event using a sysfs attribute. Writing `1` to that attribute will schedule our workqueue.

The flow will be:

**Userspace**

`echo 1 > inject_packet`

**Sysfs store callback**

`queue_work()`

**Workqueue thread**

`rx_work_handler()`

**Packet processing**

We'll create an `sk_buff` here in the next step.

### **1. Add workqueue support**

In `virtual_eth.c`, add:

```
#include <linux/workqueue.h>
```

Add these global variables:

```
static struct workqueue_struct *rx_wq;
static struct work_struct rx_work;
```

Implement the workqueue callback:

```
static void rx_work_handler(struct work_struct *work)
{
    pr_info("virtual_eth: workqueue handler executed\n");

    /*
     * Later:
     * 1. Allocate an sk_buff
     * 2. Construct an Ethernet frame
     * 3. Pass it to the Linux network stack
     */
}
```

### **2. Add a sysfs trigger**

Add this callback:

```
static ssize_t inject_packet_store(
    struct device *dev,
    struct device_attribute *attr,
    const char *buf,
    size_t count)
{
    if (buf[0] == '1') {
        queue_work(rx_wq, &rx_work);
    }

    return count;
}

static DEVICE_ATTR_WO(inject_packet);
```

This creates a sysfs attribute named `inject_packet`.

### **3. Modify driver initialization**

Inside `virtual_eth_init()`, after successful `register_netdev()`, add:

```
rx_wq = alloc_workqueue(
    "virtual_eth_wq",
    WQ_UNBOUND,
    0
);

if (!rx_wq) {
    unregister_netdev(virtual_dev);
    free_netdev(virtual_dev);
    return -ENOMEM;
}

INIT_WORK(&rx_work, rx_work_handler);

ret = device_create_file(
    &virtual_dev->dev,
    &dev_attr_inject_packet
);

if (ret) {
    destroy_workqueue(rx_wq);
    unregister_netdev(virtual_dev);
    free_netdev(virtual_dev);
    return ret;
}
```

### **4. Modify driver cleanup**

Inside `virtual_eth_exit()`, use this order:

```
device_remove_file(
    &virtual_dev->dev,
    &dev_attr_inject_packet
);

destroy_workqueue(rx_wq);

unregister_netdev(virtual_dev);
free_netdev(virtual_dev);
```

`destroy_workqueue()` waits for pending work to finish before destroying the queue. This prevents the module from being unloaded while its work handler is still executing.

### **5. Build and test**

Rebuild and copy the module into your root filesystem as before. Regenerate the initramfs and boot QEMU.

Inside QEMU:

```
insmod /root/virtual_eth.ko

ls /sys/class/net/veth0/
```

You should find:

```
inject_packet
```

Trigger the workqueue:

```
echo 1 > /sys/class/net/veth0/inject_packet
```

Check:

```
dmesg | tail
```

Expected message:

```
virtual_eth: workqueue handler executed
```



Checkpoint goal

&#x20;The workqueue callback executes when userspace triggers it.



Once this works, we'll implement the interesting part: allocating an `sk_buff`, constructing an Ethernet frame, and handing it to Linux using `netif_rx()`.

`virtual_eth.c` is itself a **Linux kernel device driver**, and we are building it as a **loadable kernel module** (`.ko`).

These terms describe two different things:

- **Device driver:** The software that implements the interface between the Linux kernel and a device (or, in our case, a virtual network device).
- **Kernel module:** A mechanism for loading and unloading kernel code dynamically, without rebuilding the entire kernel.

In our example:

**Linux kernel networking subsystem**

Network stack

**virtual_eth.ko**

Device driver implemented as a module

Implements net_device_ops, packet handling, workqueue, etc.

**Virtual Ethernet interface: veth0**

### **Is it a driver on top of another driver?**

No. Our `virtual_eth` driver is not currently built on top of another Ethernet driver.

It directly registers its own network interface using:

```
register_netdev(virtual_dev);
```

The Linux networking subsystem then communicates with our driver through callbacks such as:

```
.ndo_open       = virtual_eth_open,
.ndo_stop       = virtual_eth_stop,
.ndo_start_xmit = virtual_eth_start_xmit,
```

### **One important distinction**

Linux drivers can be implemented in different ways:

1. **Built-in driver:** Compiled directly into the Linux kernel.
2. **Loadable kernel module:** Compiled separately and loaded using `insmod`.
3. **Driver using another subsystem or framework:** For example, a network driver uses the Linux networking subsystem, while a USB device driver uses the USB subsystem.

Our example is category 2 and uses the networking subsystem.

So, when you execute:

```
insmod virtual_eth.ko
```

you are loading a device driver dynamically into the Linux kernel.


Perfect! That means our workqueue mechanism is working correctly.

Now let's implement the actual **Ethernet packet reception path**.

## **Checkpoint 4: Create an Ethernet packet and pass it to Linux**

Our goal is to create a synthetic Ethernet frame inside the workqueue handler and pass it to the Linux network stack using `netif_rx()`.

The flow will be:

Userspace writes `1` to `inject_packet`

Workqueue handler executes

Allocate and populate `sk_buff`

`eth_type_trans()` identifies Ethernet protocol

`netif_rx()` submits packet to Linux networking stack

### **1. Add packet reception code**

In `virtual_eth.c`, add:

```
#include <linux/if_ether.h>
#include <linux/ip.h>
```

Replace your existing `rx_work_handler()` with:

```
static void rx_work_handler(struct work_struct *work)
{
    struct sk_buff *skb;
    unsigned char *data;
    unsigned char dest_mac[ETH_ALEN];
    unsigned char src_mac[ETH_ALEN];
    unsigned short ethertype = htons(0x88B5);

    /*
     * Allocate an Ethernet frame:
     * Ethernet header (14 bytes) + payload (20 bytes)
     */
    skb = netdev_alloc_skb(virtual_dev, ETH_HLEN + 20);

    if (!skb) {
        pr_err("virtual_eth: skb allocation failed\n");
        return;
    }

    /* Reserve space for Ethernet header and payload */
    skb_reserve(skb, ETH_HLEN);

    /* Allocate payload space */
    data = skb_put(skb, 20);

    /* Fill payload with test data */
    memcpy(data, "Hello from virtual_eth!", 20);

    /* Prepare Ethernet addresses */
    ether_addr_copy(dest_mac, virtual_dev->dev_addr);
    eth_random_addr(src_mac);

    /* Add Ethernet header */
    skb_push(skb, ETH_HLEN);

    eth_header(skb, virtual_dev, ntohs(ethertype),
               dest_mac, src_mac, skb->len - ETH_HLEN);

    /* Set packet metadata */
    skb->dev = virtual_dev;

    skb->protocol = eth_type_trans(skb, virtual_dev);

    pr_info("virtual_eth: injecting packet, length=%u\n",
            skb->len);

    /* Pass packet to Linux networking stack */
    netif_rx(skb);
}
```

One correction before you build: the `eth_header()` call above is not the best way to construct this test frame. Let's use an explicit Ethernet header instead, which makes the packet layout easier to understand and avoids depending on header-generation details.

Use this complete replacement for the handler:

```
static void rx_work_handler(struct work_struct *work)
{
    struct sk_buff *skb;
    struct ethhdr *eth;
    unsigned char *payload;
    const char message[] = "Hello from virtual_eth!";
    unsigned int payload_len = sizeof(message) - 1;

    skb = netdev_alloc_skb(
        virtual_dev,
        ETH_HLEN + payload_len
    );

    if (!skb) {
        pr_err("virtual_eth: skb allocation failed\n");
        return;
    }

    /* Reserve space for the Ethernet header */
    skb_reserve(skb, ETH_HLEN);

    /* Add payload */
    payload = skb_put(skb, payload_len);
    memcpy(payload, message, payload_len);

    /* Make room for Ethernet header */
    skb_push(skb, ETH_HLEN);

    eth = (struct ethhdr *)skb->data;

    /* Destination: our virtual interface */
    ether_addr_copy(eth->h_dest, virtual_dev->dev_addr);

    /* Source: locally administered test MAC */
    eth_random_addr(eth->h_source);

    /* Experimental EtherType */
    eth->h_proto = htons(0x88B5);

    skb->dev = virtual_dev;

    /*
     * Identify Ethernet protocol and move skb->data
     * past the Ethernet header.
     */
    skb->protocol = eth_type_trans(skb, virtual_dev);

    pr_info("virtual_eth: injecting RX packet, len=%u\n",
            skb->len);

    netif_rx(skb);
}
```

### **2. Understand the important functions**

| Function             | Purpose                                                  |
| -------------------- | -------------------------------------------------------- |
| `netdev_alloc_skb()` | Allocates an skb associated with our network device      |
| `skb_reserve()`      | Reserves space at the beginning of the buffer            |
| `skb_put()`          | Adds data at the end of the packet                       |
| `skb_push()`         | Adds space at the beginning of the packet                |
| `eth_type_trans()`   | Processes Ethernet header and determines packet protocol |
| `netif_rx()`         | Submits the received packet to the networking stack      |

Notice something interesting:

Before calling `eth_type_trans()`, `skb->data` points to the Ethernet header.

After calling it, `skb->data` points to the payload. The Ethernet header remains in the buffer, but the network stack now has the appropriate packet metadata.

Our experimental EtherType is `0x88B5`, which is used here as a custom protocol identifier.

### **3. Build and test**

Rebuild the module:

```
make
```

Copy it into the root filesystem, regenerate your initramfs, and boot QEMU again.

Inside QEMU:

```
insmod /root/virtual_eth.ko
ip link set veth0 up
```

Trigger packet reception:

```
echo 1 > /sys/class/net/veth0/inject_packet
```

Check the kernel log:

```
dmesg | tail
```

You should see:

```
virtual_eth: injecting RX packet, len=...
```

You may also inspect the interface statistics:

```
cat /proc/net/dev
```

The receive packet count for `veth0` should increase.

**Important:** This test submits a custom-EtherType packet to Linux. It is not an IP packet, so you won't be able to ping with it. In the next step, we'll capture this packet from userspace using a raw packet socket and inspect its Ethernet header and payload.

Let me know once the receive packet counter increases.


**for me the receive counter is 0 but drop counter is increased to 1. why is that?**

That is a useful observation. It tells us that the packet is being rejected somewhere in the receive path rather than successfully delivered.

There is an important detail in our test driver: **we are injecting a custom Ethernet protocol (**`0x88B5`**), but we haven't created a userspace packet socket to receive it.**

Linux can discard a packet if there is no suitable consumer for it. However, let's not assume that is the exact reason yet—we should inspect the packet and the network statistics.

Also, one correction to the earlier explanation: `netif_rx()` submitting an skb does not guarantee that the packet will be delivered to a socket. It only hands it to the networking receive path.

There are actually **two separate things happening** here.

### **1. Why is the RX packet counter zero?**

Our driver never increments the receive statistics.

`netif_rx(skb)` submits the packet to the Linux networking subsystem, but it does not automatically update our virtual driver's `rx_packets` counter.

For this educational driver, add the following before calling `netif_rx()`:

```
unsigned int packet_len = skb->len;

virtual_dev->stats.rx_packets++;
virtual_dev->stats.rx_bytes += packet_len;

netif_rx(skb);
```

This is a simple approach for our example. Production drivers generally maintain statistics through their own statistics implementation.

### **2. Why is the drop counter increasing?**

Look at this line in our code:

```
eth->h_proto = htons(0x88B5);
```

We are using a custom Ethernet protocol, `0x88B5`.

Linux receives the packet, but we haven't registered a protocol handler for this EtherType. Consequently, the networking stack has no normal protocol consumer for it and may discard it.

We can verify this by creating a raw packet socket in userspace. An `AF_PACKET` socket can capture Ethernet frames, including custom EtherTypes.

### **3. Let's verify packet reception properly**

Rather than changing the Ethernet protocol to IPv4, I suggest keeping `0x88B5` and writing a small userspace packet-capture program.

The program will:

1. Create an `AF_PACKET` socket.
2. Bind it to `veth0`.
3. Listen for incoming Ethernet frames.
4. Print the Ethernet source MAC, destination MAC, EtherType and payload.

This will let us observe the packet independently of the normal IP networking stack.

Great. Since `ip` is available, we can test this properly with an `AF_PACKET` raw socket.

We'll keep EtherType `0x88B5`. The goal is to capture the Ethernet frame directly, without requiring Linux to understand it as an IP packet.

One important distinction: a packet can be counted as received by the driver but subsequently dropped by the networking stack. We'll observe both stages separately.

## **1. Create the packet capture application**

On your Ubuntu host, create `packet_capture.c`:

```

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <linux/if_packet.h>
#include <linux/if_ether.h>

int main(void)
{
    int sock;
    struct sockaddr_ll addr;
    struct ifreq ifr;
    unsigned char buffer[2048];

    /* Create a raw packet socket */
    sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));

    if (sock < 0) {
        perror("socket");
        return 1;
    }

    /* Find the interface index for veth0 */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, "veth0", IFNAMSIZ - 1);

    if (ioctl(sock, SIOCGIFINDEX, &ifr) < 0) {
        perror("SIOCGIFINDEX");
        close(sock);
        return 1;
    }

    /* Bind socket to veth0 */
    memset(&addr, 0, sizeof(addr));
    addr.sll_family = AF_PACKET;
    addr.sll_protocol = htons(ETH_P_ALL);
    addr.sll_ifindex = ifr.ifr_ifindex;

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(sock);
        return 1;
    }

    printf("Listening for Ethernet packets on veth0...\n");

    while (1) {
        int len = recv(sock, buffer, sizeof(buffer), 0);

        if (len < 0) {
            perror("recv");
            break;
        }

        if (len < ETH_HLEN)
            continue;

        struct ethhdr *eth = (struct ethhdr *)buffer;

        printf("\nReceived Ethernet frame!\n");

        printf("Length: %d\n", len);

        printf("Destination MAC: "
               "%02X:%02X:%02X:%02X:%02X:%02X\n",
               eth->h_dest[0], eth->h_dest[1],
               eth->h_dest[2], eth->h_dest[3],
               eth->h_dest[4], eth->h_dest[5]);

        printf("Source MAC: "
               "%02X:%02X:%02X:%02X:%02X:%02X\n",
               eth->h_source[0], eth->h_source[1],
               eth->h_source[2], eth->h_source[3],
               eth->h_source[4], eth->h_source[5]);

        printf("EtherType: 0x%04X\n", ntohs(eth->h_proto));

        printf("Payload: %.*s\n",
               len - ETH_HLEN,
               (char *)(buffer + ETH_HLEN));
    }

    close(sock);
    return 0;
}

```

## **2. Cross-compile for ARM64**

On your Ubuntu host:

```
aarch64-linux-gnu-gcc \
    -static \
    packet_capture.c \
    -o packet_capture
```

Copy it into your root filesystem:

```
cp packet_capture ~/embedded-linux-project/rootfs/root/
```

Regenerate your initramfs as before and boot QEMU.

## **3. Test inside QEMU**

First, load your driver and bring up the interface:

```
insmod /root/virtual_eth.ko
ip link set veth0 up
```

Start the capture application:

```
/root/packet_capture &
```

You should see:

```
Listening for Ethernet packets on veth0...
```

Now trigger packet injection:

```
echo 1 > /sys/class/net/veth0/inject_packet
```

Expected result

You should see something similar to:

```
Received Ethernet frame!

Length: 37
Destination MAC: XX:XX:XX:XX:XX:XX
Source MAC: XX:XX:XX:XX:XX:XX
EtherType: 0x88B5
Payload: Hello from virtual_eth!
```

## **4. One improvement to our driver statistics**

In the workqueue handler, replace the final `netif_rx(skb)` section with:

```
unsigned int packet_len = skb->len;

int ret = netif_rx(skb);

if (ret == NET_RX_DROP) {
    virtual_dev->stats.rx_dropped++;
} else {
    virtual_dev->stats.rx_packets++;
    virtual_dev->stats.rx_bytes += packet_len;
}
```

This distinguishes packets accepted by the receive backlog from packets dropped immediately by `netif_rx()`. It does not guarantee delivery to the application; a later protocol-processing stage can still discard a packet.

**What I want you to observe:** Does the raw socket receive the `0x88B5` packet even though Linux has no normal protocol handler for it?

This is an important concept in Linux networking: packet sockets can observe Ethernet frames independently of the normal IP protocol processing path.


Excellent! That means we've successfully implemented a complete simulated Ethernet receive path.

Let's recap what you've built:

Receive path working

1. **Userspace triggers packet injection**

   `echo 1 > inject_packet`
2. **Workqueue executes**

   `rx_work_handler()` runs in process context.
3. **Driver creates an Ethernet frame**

   Allocates an `sk_buff`, fills the Ethernet header and payload.
4. **Driver submits the packet**

   `eth_type_trans()` identifies the protocol, and `netif_rx()` hands the packet to Linux.
5. **Userspace receives the frame**

   Your `AF_PACKET` raw socket reads the Ethernet header and payload.

## **What you've learned**

You have now worked with several important Linux networking APIs:

| API                        | Purpose                              |
| -------------------------- | ------------------------------------ |
| `alloc_netdev()`           | Allocate a network interface         |
| `register_netdev()`        | Register the interface               |
| `netdev_alloc_skb()`       | Allocate a packet buffer             |
| `skb_put()` / `skb_push()` | Manipulate packet buffer boundaries  |
| `eth_type_trans()`         | Process Ethernet header              |
| `netif_rx()`               | Submit received packet               |
| `AF_PACKET`                | Capture Ethernet frames in userspace |
| `alloc_workqueue()`        | Create a workqueue                   |

## **Next: How real Ethernet drivers work**

There is an important difference between our educational driver and a real Ethernet driver.

**Our current simulated driver**

Userspace trigger

Workqueue

`netif_rx()`

**Typical real Ethernet driver**

Ethernet hardware receives packet using DMA

Hardware generates interrupt

IRQ handler schedules NAPI polling

NAPI processes batches of packets

`netif_receive_skb()` / network stack

I recommend our next lab should be **Linux NAPI and Ethernet RX processing**. We'll implement a simulated NAPI polling mechanism in our virtual driver and understand why real Ethernet drivers generally use NAPI instead of scheduling a workqueue for every received packet.


**what is the difference between this sample program packet_capture.c and  program which receives TCP packet? what special function or arguments i have to pass to receive raw packet?**

The main difference is **at which layer of the Linux networking stack you want to receive packets**.

Your `packet_capture.c` program receives Ethernet frames directly. A normal TCP server receives TCP data after Linux has processed the Ethernet, IP and TCP headers.

Let's compare them.

## **1. Raw packet socket vs TCP socket**

**Raw packet socket (**`AF_PACKET`**)**

Ethernet frame

Ethernet header + IP header + TCP header + payload

`AF_PACKET` socket

Your application receives the Ethernet frame

**Normal TCP socket (**`AF_INET`**,&#x20;**`SOCK_STREAM`**)**

Ethernet frame

Ethernet processing → IP processing → TCP processing

TCP socket

Your application receives TCP payload only

For example, suppose an Ethernet frame contains:

| Field                    | Example             |
| ------------------------ | ------------------- |
| Ethernet destination MAC | `02:00:00:00:00:02` |
| Ethernet source MAC      | `02:00:00:00:00:01` |
| EtherType                | `0x0800` (IPv4)     |
| IP protocol              | `6` (TCP)           |
| TCP destination port     | `8080`              |
| TCP payload              | `Hello Linux`       |

With `AF_PACKET`, your application can inspect all these headers.

With a normal TCP socket, your application simply receives:

```
Hello Linux
```

Linux has already handled the Ethernet, IP and TCP headers.

## **2. What special function makes it a raw packet socket?**

This is the important line from your `packet_capture.c`:

```
sock = socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL));
```

Let's break down the arguments.

### **Argument 1:&#x20;**`AF_PACKET`

This selects the Linux packet socket family.

It allows applications to communicate at the link layer, receiving or transmitting packets associated with network interfaces.

### **Argument 2:&#x20;**`SOCK_RAW`

This tells Linux that you want the link-layer header included in the packet data.

For example, you receive:

```
[ Ethernet header ][ IP header ][ TCP header ][ Payload ]
```

There is also `SOCK_DGRAM` for packet sockets. It provides a cooked packet interface without the physical link-layer header in the received data.

### **Argument 3:&#x20;**`htons(ETH_P_ALL)`

This selects which Ethernet protocols you want to receive.

`ETH_P_ALL` means all Ethernet protocols.

Some examples:

| Constant     | Protocol               |
| ------------ | ---------------------- |
| `ETH_P_ALL`  | All Ethernet protocols |
| `ETH_P_IP`   | IPv4                   |
| `ETH_P_IPV6` | IPv6                   |
| `ETH_P_ARP`  | ARP                    |

For example:

```
socket(AF_PACKET, SOCK_RAW, htons(ETH_P_IP));
```

This receives IPv4 Ethernet frames, including IPv4 packets carrying TCP or UDP.

## **3. How does a normal TCP server look?**

A normal TCP server uses a completely different socket interface:

```
int server_fd = socket(AF_INET, SOCK_STREAM, 0);
```

Here:

- `AF_INET`: IPv4 socket family.
- `SOCK_STREAM`: TCP byte stream.
- `0`: Select the default protocol for this socket type, which is TCP.

Then you typically call:

```
bind(server_fd, ...);
listen(server_fd, 5);

int client_fd = accept(server_fd, NULL, NULL);

char buffer[1024];

int len = recv(client_fd, buffer, sizeof(buffer), 0);
```

Notice that you don't need to parse Ethernet, IP or TCP headers. The kernel handles all of that.

## **4. Can you receive only TCP packets using&#x20;**`AF_PACKET`**?**

Absolutely. You can continue using your raw packet capture application, but inspect the Ethernet and IP headers yourself.

For example:

```
struct ethhdr *eth = (struct ethhdr *)buffer;

if (ntohs(eth->h_proto) == ETH_P_IP) {

    struct iphdr *ip =
        (struct iphdr *)(buffer + ETH_HLEN);

    if (ip->protocol == IPPROTO_TCP) {
        printf("TCP packet received!\n");
    }
}
```

You can then locate the TCP header using the IP header length:

```
struct tcphdr *tcp =
    (struct tcphdr *)(
        (unsigned char *)ip + ip->ihl * 4
    );

printf("Source port: %u\n", ntohs(tcp->source));
printf("Destination port: %u\n", ntohs(tcp->dest));
```

This is simplified parsing code; a production packet parser must validate packet lengths and header offsets before accessing them.

## **5. One interesting connection to our Ethernet driver**

Remember our driver currently generates:

```
eth->h_proto = htons(0x88B5);
```

That's why our custom packet is visible through `AF_PACKET`, but isn't handled as an IP or TCP packet.

If we want to experiment with TCP reception, we need to generate a valid Ethernet + IPv4 + TCP packet, with appropriate addresses, lengths and checksums, and then inject it into the networking stack.

**My recommendation:** Before moving to NAPI, let's do one small experiment: modify our virtual Ethernet driver to generate a valid IPv4 packet and observe it using `AF_PACKET`. Then we can compare raw packet reception with normal TCP socket reception. This will connect the Ethernet driver work directly to the TCP/IP stack.


Let's do it. We'll modify our existing `virtual_eth` driver to generate a **valid IPv4 packet inside an Ethernet frame**, then capture it using your existing `packet_capture.c` application.

We'll keep this experiment simple:

- Ethernet destination: MAC address of `veth0`.
- Ethernet source: a generated test MAC address.
- EtherType: `0x0800` (IPv4).
- Source IP: `192.168.10.1`.
- Destination IP: `192.168.10.2`.
- IP protocol: `253` (experimental, not TCP or UDP).
- Payload: `Hello IPv4 from virtual_eth!`

Why protocol 253? It lets us test IPv4 reception without needing to construct a TCP or UDP header yet.

Our packet will follow this structure:

**Ethernet header — 14 bytes**

Destination MAC · Source MAC · EtherType 0x0800

**IPv4 header — 20 bytes**

Source IP · Destination IP · Protocol 253 · Checksum

**Payload**

`Hello IPv4 from virtual_eth!`

## **1. Modify the Ethernet driver**

Open `virtual_eth.c`.

Add these headers:

```
#include <linux/ip.h>
#include <net/ip.h>
#include <linux/inet.h>
```

Replace your existing `rx_work_handler()` with:

```

static void rx_work_handler(struct work_struct *work)
{
    struct sk_buff *skb;
    struct ethhdr *eth;
    struct iphdr *iph;
    unsigned char *payload;

    const char message[] = "Hello IPv4 from virtual_eth!";
    unsigned int payload_len = sizeof(message) - 1;
    unsigned int ip_len = sizeof(struct iphdr) + payload_len;
    unsigned int frame_len = ETH_HLEN + ip_len;

    /* Allocate the complete Ethernet frame */
    skb = netdev_alloc_skb(virtual_dev, frame_len);

    if (!skb) {
        pr_err("virtual_eth: skb allocation failed\n");
        return;
    }

    /* Reserve space for Ethernet header */
    skb_reserve(skb, ETH_HLEN);

    /* Allocate IPv4 header + payload */
    iph = (struct iphdr *)skb_put(skb, ip_len);

    memset(iph, 0, sizeof(struct iphdr));

    /* Configure IPv4 header */
    iph->version  = 4;
    iph->ihl      = 5;
    iph->tos      = 0;
    iph->tot_len  = htons(ip_len);
    iph->id       = htons(1);
    iph->frag_off = htons(IP_DF);
    iph->ttl      = 64;
    iph->protocol = 253;

    iph->saddr = htonl(0xC0A80A01); /* 192.168.10.1 */
    iph->daddr = htonl(0xC0A80A02); /* 192.168.10.2 */

    /* Calculate IPv4 header checksum */
    ip_send_check(iph);

    /* Copy payload after IPv4 header */
    payload = (unsigned char *)(iph + 1);
    memcpy(payload, message, payload_len);

    /* Add Ethernet header */
    skb_push(skb, ETH_HLEN);

    eth = (struct ethhdr *)skb->data;

    /* Destination MAC: our virtual interface */
    ether_addr_copy(eth->h_dest, virtual_dev->dev_addr);

    /* Source MAC: random test address */
    eth_random_addr(eth->h_source);

    /* EtherType: IPv4 */
    eth->h_proto = htons(ETH_P_IP);

    /* Associate packet with our network device */
    skb->dev = virtual_dev;
    skb->ip_summed = CHECKSUM_NONE;

    /* Process Ethernet header */
    skb->protocol = eth_type_trans(skb, virtual_dev);

    pr_info("virtual_eth: injecting IPv4 packet\n");

    /* Submit packet to Linux networking stack */
    {
        unsigned int packet_len = frame_len;
        int ret = netif_rx(skb);

        if (ret == NET_RX_DROP) {
            virtual_dev->stats.rx_dropped++;
        } else {
            virtual_dev->stats.rx_packets++;
            virtual_dev->stats.rx_bytes += packet_len;
        }
    }
}

```

### **2. Understand the IPv4 header**

The most important part is:

```
iph->version  = 4;
iph->ihl      = 5;
iph->tot_len  = htons(ip_len);
iph->ttl      = 64;
iph->protocol = 253;
```

Here is what these fields mean:

| Field      | Value        | Meaning                          |
| ---------- | ------------ | -------------------------------- |
| `version`  | 4            | IPv4                             |
| `ihl`      | 5            | Header length = 5 × 4 = 20 bytes |
| `tot_len`  | Variable     | IPv4 header + payload            |
| `id`       | 1            | Identification field             |
| `frag_off` | `IP_DF`      | Don't fragment                   |
| `ttl`      | 64           | Time to live                     |
| `protocol` | 253          | Experimental protocol            |
| `saddr`    | 192.168.10.1 | Source IP                        |
| `daddr`    | 192.168.10.2 | Destination IP                   |

Notice this line:

```
ip_send_check(iph);
```

This calculates the IPv4 header checksum. Without a correct checksum, the IPv4 stack would reject the packet.

Also notice:

```
eth->h_proto = htons(ETH_P_IP);
```

This tells Linux that the Ethernet payload contains an IPv4 packet.

## **3. Update packet_capture.c**

Your existing program already receives the Ethernet frame. Let's modify it to recognize IPv4 and print the IP header information.

Add:

```
#include <linux/ip.h>
```

Replace the existing packet-printing section inside your `while` loop with:

```
struct ethhdr *eth = (struct ethhdr *)buffer;

printf("\nReceived Ethernet frame!\n");
printf("Frame length: %d\n", len);

printf("EtherType: 0x%04X\n",
       ntohs(eth->h_proto));

if (ntohs(eth->h_proto) == ETH_P_IP) {

    struct iphdr *ip =
        (struct iphdr *)(buffer + ETH_HLEN);

    printf("IPv4 packet detected!\n");

    struct in_addr src;
    struct in_addr dst;

    src.s_addr = ip->saddr;
    dst.s_addr = ip->daddr;

    printf("Source IP: %s\n", inet_ntoa(src));
    printf("Destination IP: %s\n", inet_ntoa(dst));

    printf("IP version: %d\n", ip->version);
    printf("IP header length: %d bytes\n", ip->ihl * 4);
    printf("IP total length: %d\n", ntohs(ip->tot_len));
    printf("TTL: %d\n", ip->ttl);
    printf("IP protocol: %d\n", ip->protocol);

    printf("Payload: %.*s\n",
           ntohs(ip->tot_len) - ip->ihl * 4,
           (char *)ip + ip->ihl * 4);
}
```

This is sufficient for our known test frame. A general-purpose packet parser must validate the received length and IP header length before accessing these fields.

## **4. Build and test**

On your Ubuntu host:

```
make
```

Cross-compile the capture program again:

```
aarch64-linux-gnu-gcc -static packet_capture.c -o packet_capture
```

Copy both binaries into your root filesystem and regenerate the initramfs.

Boot QEMU and run:

```
insmod /root/virtual_eth.ko

ip link set veth0 up

/root/packet_capture &
```

Trigger packet reception:

```
echo 1 > /sys/class/net/veth0/inject_packet
```

## **5. Expected output**

Expected packet capture

```
Received Ethernet frame!
Frame length: 57
EtherType: 0x0800

IPv4 packet detected!
Source IP: 192.168.10.1
Destination IP: 192.168.10.2
IP version: 4
IP header length: 20 bytes
IP total length: 43
TTL: 64
IP protocol: 253
Payload: Hello IPv4 from virtual_eth!
```

Frame length is 14 + 20 + 29 = 63 bytes for this exact payload. The illustrative 57 and 43 values above are not the expected lengths.

For the actual message above, the correct lengths are:

- Payload: 29 bytes
- IPv4 header: 20 bytes
- IPv4 total length: 49 bytes
- Ethernet frame: 14 + 49 = 63 bytes

## **6. An important observation**

We are still using protocol number `253`, not TCP (`6`) or UDP (`17`).

That means:

- Ethernet recognizes the frame as IPv4.
- IPv4 recognizes the IP header.
- Your `AF_PACKET` socket can capture the complete Ethernet frame.
- Linux does not have a normal transport-layer handler for protocol 253.

This is intentional. First, let's verify the IPv4 layer independently.

**Your next checkpoint:** Run this experiment and confirm that your capture application displays `192.168.10.1`, `192.168.10.2`, protocol `253`, and the correct payload. After that, we'll move to generating an actual TCP packet and compare raw packet capture with a normal TCP socket.


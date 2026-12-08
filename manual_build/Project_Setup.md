**Project 1: Building an ARM64 Embedded Linux System from Scratch using QEMU**.

We'll approach this as a practical embedded Linux engineering project, not just a theoretical tutorial.

Since you already have experience with embedded C, STM32, FreeRTOS, and networking, I'll explain the Linux-specific concepts while we build the system.

Our final goal is to boot our own ARM64 Linux system on your Linux PC, open a shell, execute applications, and eventually load our own kernel module.

# **Project 1 – ARM64 Embedded Linux using QEMU**

## **1. What are we going to build?**

**Linux PC (x86-64)**

Your development environment

**QEMU Emulator**

Emulates an ARM64 virtual machine

**ARM64 Linux Kernel**

Kernel that we compile ourselves

**Root Filesystem (initramfs)**

BusyBox, shell and basic Linux utilities

**Our Embedded Linux System**

A working ARM64 Linux shell

One important detail: initially, we will boot the kernel directly using QEMU. Later, we'll introduce U-Boot to understand the complete bootloader-to-kernel process.

## **2. Step 1 – Prepare your Linux PC**

First, let's prepare the development environment.

I'm assuming you are using Ubuntu 22.04 or 24.04. If you're using another distribution, tell me.

### **2.1 Install the required packages**

Open a terminal and execute:

```
sudo apt update

sudo apt install -y \
    build-essential \
    git \
    wget \
    curl \
    bc \
    bison \
    flex \
    libssl-dev \
    libelf-dev \
    libncurses-dev \
    gcc-aarch64-linux-gnu \
    binutils-aarch64-linux-gnu \
    qemu-system-arm \
    qemu-utils \
    device-tree-compiler \
    u-boot-tools \
    gdb-multiarch \
    cpio \
    rsync
```

A few explanations:

| Package                 | Purpose                              |
| ----------------------- | ------------------------------------ |
| `gcc-aarch64-linux-gnu` | Cross-compiler for ARM64             |
| `qemu-system-arm`       | ARM system emulator                  |
| `device-tree-compiler`  | Compiles and decompiles Device Tree  |
| `libncurses-dev`        | Required for Linux kernel menuconfig |
| `libssl-dev`            | Kernel cryptographic support         |
| `gdb-multiarch`         | Debug ARM64 programs and kernel      |

### **2.2 Verify the installation**

Execute:

```
qemu-system-aarch64 --version
```

Then:

```
aarch64-linux-gnu-gcc --version
```

And:

```
qemu-system-aarch64 -machine help
```

You should see a machine called `virt`.

We will use this virtual ARM64 platform throughout the project. It is specifically designed for virtualized ARM systems rather than replicating a particular physical development board.&#x20;

[image](https://www.google.com/s2/favicons?domain=https://github.com\&sz=32)

GitHub+1



## **3. Step 2 – Create the project directory**

Let's keep everything organized.

```
mkdir -p ~/embedded-linux-project
cd ~/embedded-linux-project

mkdir kernel
mkdir rootfs
mkdir images
mkdir tools
```

Our directory structure will eventually look like this:

```
embedded-linux-project/
│
├── kernel/
│   └── linux/
│
├── rootfs/
│   └── busybox/
│
├── images/
│   ├── Image
│   └── rootfs.cpio.gz
│
└── tools/
    └── scripts/
```

## **4. Step 3 – Understand the ARM64 cross-compilation process**

Before compiling the kernel, let's understand one important concept.

Your PC probably has an x86-64 processor.

But our target system is ARM64.

Therefore, we cannot simply use the normal GCC compiler to generate ARM64 binaries.

We need a cross-compiler.

For example:

```
gcc main.c -o main
```

This generates an executable for your PC architecture.

Whereas:

```
aarch64-linux-gnu-gcc main.c -o main
```

generates an ARM64 executable.

Let's verify this.

Create a small program:

```
#include <stdio.h>

int main(void)
{
    printf("Hello from ARM64 Linux!\n");
    return 0;
}
```

Save it as `hello.c`.

Compile it:

```
aarch64-linux-gnu-gcc hello.c -o hello
```

Inspect the executable:

```
file hello
```

You should see something similar to:

```
ELF 64-bit LSB pie executable,
ARM aarch64
```

This is an ARM64 executable, even though you compiled it on an x86-64 PC.

This is the fundamental concept behind embedded Linux cross-compilation.

## **5. Your first checkpoint**

Before proceeding to kernel compilation, I want to verify that your environment is ready.

Run these commands and share their output:

```
uname -m

qemu-system-aarch64 --version

aarch64-linux-gnu-gcc --version

qemu-system-aarch64 -machine help | grep virt
```


Step 4 – Download the Linux kernel source
We'll use the official Linux kernel source from kernel.org.
4.1 Download the kernel
For our first build, let's use Linux kernel 6.6 LTS. It is a good stable baseline for learning.

Execute:
cd ~/embedded-linux-project/kernel

wget https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-6.6.tar.xz


Extract it:
tar -xf linux-6.6.tar.xz


Enter the source directory:
cd linux-6.6


You should now have the complete Linux kernel source code.
4.2 Understand the kernel source structure
Have a look at the directory:
ls


Some important directories:
Directory	Purpose
arch/	Architecture-specific code (ARM64, x86, etc.)
drivers/	Linux device drivers
kernel/	Core kernel functionality
mm/	Memory management
fs/	Filesystem implementations
net/	Networking stack
init/	Kernel initialization
ipc/	Inter-process communication
include/	Kernel header files

For example, ARM64-specific code is located in:
arch/arm64/


This is where you'll find ARM64 boot code, configuration and architecture-specific implementation.
5. Step 5 – Configure the ARM64 kernel
Now comes an important step.

Linux supports many different hardware platforms. We need to configure the kernel for our QEMU virtual ARM64 machine.

First, define the target architecture and compiler:
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-


Now execute:
make defconfig


What does this do?

It generates a default kernel configuration for ARM64.

The configuration is stored in:
.config


You can inspect it:
grep CONFIG_ARM64 .config


You should see:
CONFIG_ARM64=y


You can also inspect the configuration interactively:
make menuconfig


This opens a menu where you can enable or disable kernel features.

For now, don't change anything.
6. Step 6 – Compile the Linux kernel
Let's compile it:
make -j$(nproc)


This might take some time depending on your PC.

After compilation, check whether the kernel image exists:
ls -lh arch/arm64/boot/Image


Inspect its architecture:
file arch/arm64/boot/Image


The output should identify it as an ARM64 Linux kernel image.

Also check:
file vmlinux


Unlike Image, vmlinux is the uncompressed ELF kernel executable, which will be particularly useful later when we debug the kernel using GDB.

The QEMU ARM64 virt platform supports direct Linux kernel boot, and QEMU passes its generated Device Tree to the kernel. 



Perfect! Our ARM64 Linux kernel has been successfully compiled. Now let's move to the next important component: **the root filesystem (rootfs).**

This is where embedded Linux becomes particularly interesting.

# **Step 7 – Build the root filesystem using BusyBox**

## **1. First, understand what a root filesystem is**

So far, we have compiled the Linux kernel. But the kernel alone is not a complete Linux operating system.

Once the kernel starts, it needs to execute the first user-space process, traditionally `/sbin/init` (PID 1).

Where does this executable come from?

It comes from the **root filesystem**.

A root filesystem contains the programs, libraries, configuration files, and directories required by Linux user space.

For example:

```
/
├── bin/
├── sbin/
├── etc/
├── dev/
├── proc/
├── sys/
├── usr/
├── var/
└── root/
```

Think about the distinction:

- Linux kernel: manages CPU scheduling, memory, drivers, networking, etc.
- Root filesystem: contains the programs and utilities that users and services execute.

In embedded Linux, we often use BusyBox to provide many basic Linux utilities in a small executable.

## **2. What is BusyBox?**

[linux - BusyBox file upload \[POST\] with bash script - Stack Overflow](https://images.openai.com/static-rsc-4/uaBwoXvTXdUX3BUtaGEE4lkakeX0bHComYaHsjK6ErvczxJ58dBngUtxk-FAR-OejJrwc3rJkHhmx5O0iLdS7RDA37duApKIFLZXKfMmpyBQ5h6aK2fuAPhlA2PyjClJQMHXotIa72i7NDWmcWQCKonYjHEshX4R_lc5zK5giFI?purpose=inline)

[stackoverflow.com](https://stackoverflow.com/questions/43904993/busybox-file-upload-post-with-bash-script?utm_source=chatgpt.com)

BusyBox

BusyBox combines many common Linux commands into a single executable.

For example:

- `ls`
- `cat`
- `mkdir`
- `mount`
- `ps`
- `ifconfig`
- `sh`
- `init`

Instead of installing separate binaries for each command, BusyBox provides these utilities through one executable and symbolic links.

This is why BusyBox is widely used in embedded Linux systems.

## **3. Download BusyBox source**

Let's keep BusyBox separate from the kernel source.

Open another terminal or navigate to your project directory:

```
cd ~/embedded-linux-project
```

Download BusyBox:

```
cd tools

wget https://busybox.net/downloads/busybox-1.36.1.tar.bz2
```

Extract it:

```
tar -xf busybox-1.36.1.tar.bz2
cd busybox-1.36.1
```

## **4. Configure BusyBox for ARM64**

Remember that our host PC is x86-64, but our target is ARM64.

Therefore, we must cross-compile BusyBox just as we did with the Linux kernel.

Set the environment variables:

```
export ARCH=arm64
export CROSS_COMPILE=aarch64-linux-gnu-
```

Generate the default configuration:

```
make defconfig
```

Now open the configuration menu:

```
make menuconfig
```

Navigate to:

```
Settings
    --->
    Build static binary (no shared libraries)
```

Enable this option.

Why static linking?

Normally, a dynamically linked executable requires shared libraries such as `libc.so` at runtime.

We want to keep our initial root filesystem simple. A statically linked BusyBox executable contains the necessary linked library code, so we don't need to copy an ARM64 shared library collection into our root filesystem yet.

Save the configuration and exit.

## **5. Compile BusyBox**

Execute:

```
make -j$(nproc)
```

This generates the BusyBox executable.

Check its architecture:

```
file busybox
```

You should see something similar to:

```
ELF 64-bit LSB executable, ARM aarch64, ...
```

If you see `x86-64`, something is wrong with the cross-compilation configuration.

## **6. Install BusyBox into our root filesystem**

Now we need to install BusyBox into the root filesystem directory.

Create the directory:

```
mkdir -p ~/embedded-linux-project/rootfs
```

Install BusyBox:

```
make CONFIG_PREFIX=~/embedded-linux-project/rootfs install
```

Have a look at the generated files:

```
cd ~/embedded-linux-project/rootfs

ls -la
```

You should see directories such as:

```
bin/
sbin/
usr/
linuxrc
```

Inside `bin`, you should find the BusyBox executable and symbolic links for its utilities.

For example:

```
ls -l bin/
```

You should find links such as:

```
sh -> busybox
ls -> busybox
cat -> busybox
mkdir -> busybox
```

This means all these commands use the same BusyBox executable.

## **7. Prepare the root filesystem directories**

Linux expects certain directories to exist.

Create them:

```
cd ~/embedded-linux-project/rootfs

mkdir -p dev proc sys etc tmp root
mkdir -p usr/bin usr/sbin usr/lib
mkdir -p var
```

Let's briefly understand these directories:

| Directory | Purpose                               |
| --------- | ------------------------------------- |
| `/dev`    | Device files                          |
| `/proc`   | Process and kernel information        |
| `/sys`    | Kernel and device information         |
| `/etc`    | System configuration                  |
| `/tmp`    | Temporary files                       |
| `/root`   | Root user's home directory            |
| `/usr`    | User-space applications and libraries |

## **8. Create our first init script**

This is an important step.

When the Linux kernel finishes initializing, it needs to start the first user-space process.

We will provide a script called `/init`.

Create it:

```
nano init
```

Add the following:

```
#!/bin/sh

echo "================================="
echo "Welcome to our Embedded Linux!"
echo "================================="

echo "Mounting virtual filesystems..."

mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev

echo "System initialization completed."

exec /bin/sh
```

Save the file.

Make it executable:

```
chmod +x init
```

**What is happening here?**

1. The kernel executes `/init` as its first user-space process.
2. We mount `/proc` to expose process and kernel information.
3. We mount `/sys` to expose kernel device information.
4. We mount `/dev` to expose device nodes.
5. We start the BusyBox shell.

Notice the `exec /bin/sh`.

This replaces the init script process with the shell rather than creating an additional child process.

For this first experiment, our shell will become PID 1.

## **9. Create device nodes**

We need at least a console device for our initial system.

Execute:

```
sudo mknod -m 600 dev/console c 5 1
sudo mknod -m 666 dev/null c 1 3
```

These are special device files:

- `/dev/console`: system console.
- `/dev/null`: discards written data.

If you get an error saying the device already exists, inspect it before proceeding.

## **10. Create the initramfs archive**

Now comes another important embedded Linux concept: **initramfs**.

An initramfs is a compressed archive containing the initial root filesystem. The Linux kernel can unpack it into memory and use it as its initial root filesystem.

Let's create one.

From the root filesystem directory:

```
cd ~/embedded-linux-project/rootfs
```

Execute:

```
sudo sh -c 'find . -print0 | cpio --null -ov --format=newc | gzip -9 > ../images/rootfs.cpio.gz'
```

Check the generated archive:

```
ls -lh ~/embedded-linux-project/images/
```

You should now have:

```
rootfs.cpio.gz
```

## **11. Checkpoint – What we have achieved**

**Our ARM64 Linux components**

Built

Linux ARM64 kernel (`Image`)

Kernel ELF executable (`vmlinux`)

ARM64 BusyBox executable

Root filesystem directories

Initial `/init` script

Compressed initramfs archive

Your project directory should now look approximately like this:

```
embedded-linux-project/
│
├── kernel/
│   └── linux-6.6/
│       ├── vmlinux
│       └── arch/arm64/boot/
│           ├── Image
│           └── Image.gz
│
├── rootfs/
│   ├── bin/
│   ├── sbin/
│   ├── etc/
│   ├── dev/
│   ├── proc/
│   ├── sys/
│   └── init
│
├── images/
│   └── rootfs.cpio.gz
│
└── tools/
    └── busybox-1.36.1/
```


# **Step 8 – Boot Linux using QEMU**

## **1. Understand what we're about to do**

We have two main components:

1. `Image` – our compiled Linux kernel.
2. `rootfs.cpio.gz` – our initial root filesystem.

QEMU will emulate an ARM64 virtual machine and load both components.

The boot sequence will look like this:

**QEMU ARM64 virt machine**

**Linux kernel starts**

**Kernel unpacks initramfs**

**Kernel executes /init**

**BusyBox shell**

# **/ #**

## **2. Start QEMU**

Open a terminal and execute:

```
cd ~/embedded-linux-project
```

Now run:

```
qemu-system-aarch64 \
    -machine virt \
    -cpu cortex-a57 \
    -m 1024 \
    -smp 2 \
    -nographic \
    -kernel kernel/linux-6.6/arch/arm64/boot/Image \
    -initrd images/rootfs.cpio.gz \
    -append "console=ttyAMA0 rdinit=/init"
```

Let's understand the parameters:

| Parameter         | Meaning                               |
| ----------------- | ------------------------------------- |
| `-machine virt`   | Emulates an ARM virtual platform      |
| `-cpu cortex-a57` | Emulates an ARM Cortex-A57 CPU        |
| `-m 1024`         | Allocates 1 GB RAM                    |
| `-smp 2`          | Configures two CPU cores              |
| `-nographic`      | Uses your terminal as the console     |
| `-kernel`         | Specifies our Linux kernel            |
| `-initrd`         | Specifies our root filesystem archive |
| `console=ttyAMA0` | Configures the serial console         |
| `rdinit=/init`    | Tells the kernel to execute `/init`   |

## **3. What should you see?**

If everything works, you should see Linux boot messages similar to:

```
Booting Linux on physical CPU 0x0000000000 [0x410fd034]
Linux version 6.6.0 ...

CPU: ...
Memory: ...

Run /init as init process

=================================
Welcome to our Embedded Linux!
=================================

Mounting virtual filesystems...
System initialization completed.

/ #
```



Our goal

&#x20;Get to the `/ #` prompt.



You are now interacting with a Linux shell running on an emulated ARM64 processor!

## **4. Experiment inside your embedded Linux system**

Once you reach the shell, try these commands.

**Check the CPU architecture:**

```
uname -m
```

Expected:

```
aarch64
```

**Check the kernel version:**

```
uname -a
```

**Check available memory:**

```
cat /proc/meminfo
```

**Check running processes:**

```
ps
```

**Check mounted filesystems:**

```
mount
```

**Check CPU information:**

```
cat /proc/cpuinfo
```

These are actual Linux commands running inside our ARM64 environment.

To exit QEMU, press `Ctrl+A`, followed by `X`.

## **5. If something goes wrong**

A few common issues:

| Problem                               | Possible reason                                    |
| ------------------------------------- | -------------------------------------------------- |
| `Kernel panic: No working init found` | `/init` missing or not executable                  |
| `VFS: Unable to mount root fs`        | Initramfs not loaded correctly                     |
| No console output                     | Serial console configuration issue                 |
| `Failed to execute /init`             | Incorrect executable architecture or missing shell |
| Cannot mount `/dev`                   | `CONFIG_DEVTMPFS` may be disabled                  |

If you encounter a kernel panic, share the complete error output rather than changing random kernel settings.

## **6. What I want you to do next**

First, boot QEMU and see whether you reach the shell.

Then execute these three commands:

```
uname -m
uname -r
cat /proc/cpuinfo
```



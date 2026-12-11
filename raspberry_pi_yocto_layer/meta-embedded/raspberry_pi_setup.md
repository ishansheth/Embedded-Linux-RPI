# 1. Get the required BSP layer
  Yocto needs a board support package (BSP) layer to provide the Raspberry Pi boot firmware, kernel configuration, device trees and board-specific settings. The layer we need is meta-raspberrypi. It supports both 32-bit and 64-bit Raspberry Pi 3 configurations.**
 ```
  cd ~/yocto_project/layers
  git clone -b master https://git.yoctoproject.org/meta-raspberrypi
```
# 2. Create a new build directory for raspberry pi
   ```
   source openembedded-core/oe-init-build-env build-rpi3
   ```
# 3. Add raspberry pi layer
   ```
   bitbake-layers add-layer ../meta-raspberrypi
   ```
   Check if the layer was added in the build
   ```
   bitbake-layers show-layers
   ```
# 4. Configure raspberry pi 3
   - Open local.conf file
     ```
     nano conf/local.conf
     ```
   - Set the machine
     ```
     MACHINE = "raspberrypi3-64"
     ```
  - Allow empty root password. For this add this line at the end.
    ```
    EXTRA_IMAGE_FEATURES += "allow-empty-password empty-root-password"
    ```
    
  - you can configure raspberry pi related download, cache and temp directory if you want
    ```
    DL_DIR = "/mnt/disks/extra-disk/yocto-build/downloads"

    SSTATE_DIR = "/mnt/disks/extra-disk/yocto-build/sstate-cache"

    TMPDIR = "/mnt/disks/extra-disk/yocto-build/tmp-rpi3"
    ```
    
# 5. Build the minimal image
```
    bitbake core-image-minimal
```

# 6. Flash the SD Card
  - Create a seperate forlder <rpi_image>
  - In this folder copy _core-image-minimal-raspberrypi3-64.rootfs-20261205092116.wic.bz2_ and associated wic.bmap file _core-image-minimal-raspberrypi3-64.rootfs-20261205092116.wic.bmap_
    These files are inside _tmp-rpi3/deploy/images/raspberrypi3-64_
  - Insert sd card. Check the mount points using "lsblk" command. It will show two partitions of sd card /dev/sdb1 and /dev/sdb2. Thats a root and boot partitions 
  - Unmount the partitions:
    ```
    sudo umount /dev/sdb1
    sudo umount /dev/sdb2
    ```
  - Use bmaptool to flash the SD card
    ```
      sudo bmaptool copy core-image-minimal-raspberrypi3-64.rootfs-20261205092116.wic.bz2 /dev/sdb
    ```
# 7. Boot the yocto image
  - Insert the SD card into rpi and switch on. you should see console in the monitor after inserting HDMI cable
  - Insert ethernet cable and check the ip address of the board
    ```
    ip addr show eth0
    ```
    e.g. 192.168.0.241
    
# 8. SSH configuration
  - Add this line in conf/local.conf
    EXTRA_IMAGE_FEATURES += "ssh-server-openssh"
  - Create a new folder inside layers folder called "meta-embedded". This is a new layer for yocto. In that create "conf" folder
    ```
    cd ~/yocto_project/layers
    mkdir -p meta-embedded/conf
    ```

    Add "layer.conf" inside "meta-embedded/conf" and add below content.
    ```
      # Add this layer to the layer search path
      BBPATH .= ":${LAYERDIR}"
    
      # Search for recipes in this layer
      BBFILES += "${LAYERDIR}/recipes-*/*/*.bb"
      BBFILES += "${LAYERDIR}/recipes-*/*/*.bbappend"

      # Define this layer's collection name
      BBFILE_COLLECTIONS += "meta-embedded"

      # Define the pattern for this layer's recipes
      BBFILE_PATTERN_meta-embedded = "^${LAYERDIR}/"

      # Set layer priority
      BBFILE_PRIORITY_meta-embedded = "6"
      # Compatible Yocto releases
      LAYERSERIES_COMPAT_meta-embedded = "blacksail"

    ```

    Add this layer in bitbake
    ```
    bitbake-layers add-layer ../meta-embedded
    ```

    Check all the layers with command:
    ```
    bitbake-layers show-layers
    ```
    
  - For SSH we will add new user called "developer" with password. This user will be able to run "sudo" command. For this we will create a new recipe .bb file
    ```
    cd ~/yocto_project/layers
    mkdir -p meta-embedded/recipes-core/images
    nano meta-embedded/recipes-core/images/embedded-linux-image.bb
    ```
  - Create a password hash for the developer with command
    ```
    openssl passwd -6
    ```
    It will generate output
    $6$randomsalt$...
    
  - Add these lines in embedded-linux-image.bb file
    ```
    inherit extrausers

    EXTRA_USERS_PARAMS = "\
      useradd -m -s /bin/sh developer; \
      usermod -p '<YOUR_PASSWORD_HASH>' developer; \
    "
    ```
    *Important: When you replace password hash, insert backslash "\\" as escape character before "$" sign.*
  - The image build recipe will be like this
 
    ```
    SUMMARY = "Custom Embedded Linux learning image"
    DESCRIPTION = "Embedded Linux image with custom applications"
    require recipes-core/images/core-image-minimal.bb
    inherit extrauser
    EXTRA_USER_PARAMS = "\

        useradd -m -s /bin/sh developer; \
        usermod -a -G sudo developer; \
        usermod -p  developer; \

    "
    ```
  - To enable sudo command with developer, create a file "meta-embedded/recipes-core/sudo/sudo_%.bbappend"

    Add this content in the bbappend file
    
    ```
    do_install:append() {
    sed -i 's/^# *%sudo[[:space:]]*ALL=(ALL:ALL)[[:space:]]*ALL/%sudo ALL=(ALL:ALL) ALL/' ${D}${sysconfdir}/sudoers
    }
    ```
    
  - Check if ssh available in image
    ```
    bitbake-layers show-recipes openssh
    ```
    This will show:
    ```
    === Matching recipes: ===
    openssh:
      meta                 10.5p1
    ```
  - Build embedded-linux-image
    ```
    bitbake embedded-linux-image
    ```
  - Flash the image in SD card and login with:
    
    ssh developer@192.168.0.241
  - Verify

    ```
    groups
    sudo whoami
    ```
    It should show output of sudo whoami

    root

  - Things to verify for the ssh and login with ssh:
    
    ```systemctl status sshd.socket```

    This should show "active" with listening on port 22. 

    Check :
    ```passwd -S developer```

    you should see :

    developer P ...

    The important status values are:
       P – password is set.
       L – account is locked.
       NP – no password is set.

    Check:
    
    ```grep '^developer:' /etc/shadow```

    This will contain the hash which should match the hash inside embedded-linux-image.bb file hash
    

obj-m += adxl345.o

all:
	$(MAKE) -C $(KERNEL_SRC) O=$(O) M=$(CURDIR) modules

modules_install:
	$(MAKE) -C $(KERNEL_SRC) O=$(O) M=$(CURDIR) modules_install

clean:
	$(MAKE) -C $(KERNEL_SRC) O=$(O) M=$(CURDIR) clean


ifneq ($(KERNELRELEASE),)

obj-m += gpio_driver.o

else

all:
	$(MAKE) -C $(KERNEL_SRC) O=$(O) M=$(PWD) modules

modules_install:
	${MAKE} -C ${KERNEL_SRC} O=${O} M=${PWD} modules_install

clean:
	$(MAKE) -C $(KERNEL_SRC) O=$(O) M=$(PWD) clean

endif

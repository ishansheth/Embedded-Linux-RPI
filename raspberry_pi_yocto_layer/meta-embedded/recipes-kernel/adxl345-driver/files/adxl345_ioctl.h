#ifndef ADXL345_IOCTL
#define ADXL345_IOCTL
#include <linux/ioctl.h>
#include <linux/types.h>

#define ADXL345_IOC_MAGIC 'a'

#define ADXL345_IOC_GET_DEVICE_ID _IOR(ADXL345_IOC_MAGIC, 1, __u8)

#define ADXL345_IOC_SET_RANGE _IOW(ADXL345_IOC_MAGIC, 2, __u8)

#define ADXL345_IOC_GET_RANGE _IOR(ADXL345_IOC_MAGIC, 3, __u8)

#endif


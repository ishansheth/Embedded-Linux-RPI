#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include "adxl345_ioctl.h"

struct adxl345_accel
{
	int16_t x;
	int16_t y;
	int16_t z;
};

int main()
{
	int fd;
	struct adxl345_accel accel_data;
	fd = open("/dev/adxl345", O_RDONLY);

	if(fd < 0)
	{
		perror("Failed to open ADXL345\n");
		return 1;
	}

	while(1)
	{
		uint8_t dev_id;
		ssize_t bytes = read(fd, &accel_data, sizeof(accel_data));
		if(bytes < 0)
		{
			perror("Failed to read sensor data");
			break;
		}

		if(bytes == 0)
		{
			printf("End of device data\n");
			break;
		}

		if(bytes != sizeof(accel_data))
		{
			fprintf(stderr, "Incomplete sensor data\n");
			break;
		}

		printf("X:%d Y:%d, Z:%d \n", accel_data.x, accel_data.y, accel_data.z);

		int result = ioctl(fd, ADXL345_IOC_GET_DEVICE_ID, &dev_id);
		if(result < 0)
		{
			fprintf(stderr, "IOCTL to get DEVICE_ID failed\n");
			close(fd);
			break;
		}
		printf("Device id: 0x%02X\n", dev_id);
		usleep(500000);
	}

	close(fd);
	return 0;
}

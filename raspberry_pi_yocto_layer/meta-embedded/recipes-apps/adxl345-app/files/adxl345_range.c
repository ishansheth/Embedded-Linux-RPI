#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

#include "adxl345_ioctl.h"

int main(int argc, char** argv)
{
	if(argc < 2)
	{
		fprintf(stderr, "Not enough arguments\n");
		return 1;
	}

	int fd = open("/dev/adxl345", O_RDONLY);

	if(fd < 0)
	{
		fprintf(stderr, "Can not open ADXL345 device file\n");
		return 1;
	}

	char c = argv[1][0];
	if(c == '1')
	{
		uint8_t range = 0x01;
		printf("Setting range 2G\n");
		int result = ioctl(fd, ADXL345_IOC_SET_RANGE, &range);
		if(result < 0)
		{
			fprintf(stderr, "IOCTL to set the range 2G failed\n");
			return 1;
		}
	}
	else if(c == '2')
	{
		uint8_t range;
		printf("Getting the range from ADXL345\n");
		int result = ioctl(fd, ADXL345_IOC_GET_RANGE, &range);
		if(result < 0)
		{
			fprintf(stderr, "IOCTL to get the range failed\n");
			return 1;
		}

		printf("Range value from ADXL345 is: %u\n", range);
	}

	return 0;
}

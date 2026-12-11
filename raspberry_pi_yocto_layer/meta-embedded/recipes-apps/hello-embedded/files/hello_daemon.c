#include <stdio.h>
#include <signal.h>
#include <unistd.h>

static volatile sig_atomic_t running = 1;

static void signal_handler(int signum)
{
	running = 0;
}



int main()
{
	struct sigaction sa = {0};
	sa.sa_handler = signal_handler;
	sigemptyset(&sa.sa_mask);

	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);

	printf("Hello embedded started: %d\n", getpid());
	fflush(stdout);

	unsigned int counter = 0;

	while(running)
	{
		sleep(5);

		if(running)
		{
			printf("Daemon heartbeat: %u\n",++counter);
			fflush(stdout);
		}
	}

	printf("Shutdown signal received: Exiting gracefully.\n");
	fflush(stdout);
	return 0;

}

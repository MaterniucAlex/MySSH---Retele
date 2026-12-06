#include <stdio.h>
#include <stdlib.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#define PORT 1234
int checkup(int condition, const char *message)
{
	if (condition)
	{
		printf("%s\n", message);
		exit(-1);
	}
	return 0;
}

int main(int argc, char **argv)
{
	int sd = socket(AF_INET, SOCK_STREAM, 0);
	checkup(sd == -1, "> Socket init failed");

	struct sockaddr_in address = {0};
	address.sin_port = htons(PORT);
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

	checkup(connect(sd, (struct sockaddr *)&address, sizeof address) == -1, "> Connection failed");

	char buffer[256];
	scanf("%[^\n]", buffer);
	write(sd, buffer, sizeof buffer);

	read(sd, buffer, sizeof buffer);
	printf("%s\n", buffer);

	close(sd);
	return 0;
}

#include <errno.h>
#include <signal.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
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

static void reap_children(int sig)
{
	int saved = errno;
	while (waitpid(-1, NULL, WNOHANG) > 0);
	errno = saved;
}

int main(int argc, char **argv)
{
	struct sigaction sa;
	sa.sa_handler = reap_children;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_RESTART;
	sigaction(SIGCHLD, &sa, NULL);

	int sd = socket(AF_INET, SOCK_STREAM, 0);
	checkup(sd == -1, "> Socket init failed");

	int on = 1;
	setsockopt(sd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);

	struct sockaddr_in server = {0};
	server.sin_family = AF_INET;
	server.sin_addr.s_addr = htonl(INADDR_ANY);
	server.sin_port = htons(PORT);

	checkup(bind(sd, (struct sockaddr*)&server, sizeof server) == -1, "> Binding failed");

	//3 = failed connections
	printf("Listening for connections\n");
	checkup(listen(sd, 3) == -1, "> Listening failed");
	while (1) {
		int client = accept(sd, NULL, NULL);
		checkup(client == -1, "> Accept error");
		printf("Connection found\n");

		if (fork() == 0)
		{
			close(sd);

			char buffer[256];
			read(client, buffer, sizeof buffer);
			printf("(Client) > %s\n", buffer);

			strcpy(buffer, "> Message received\n");
			write(client, buffer, sizeof buffer);

			close(client);
			return 0;
		}
		close(client);
	} 

	printf("Closing server\n");
	close(sd);
	return 0;
}

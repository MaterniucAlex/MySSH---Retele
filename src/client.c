#include <arpa/inet.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_CMD 1024 // must match server
#define CHUNK 4096   // must match server

int checkup(int condition, const char *message)
{
	if (condition)
	{
		fprintf(stderr, "%s\n", message);
		perror("Error");
		exit(-1);
	}
	return 0;
}

static int read_all(int fd, void *buf, size_t n)
{
	char *p = buf;
	while (n)
	{
		ssize_t r = read(fd, p, n);
		if (r == -1 && errno == EINTR)
			continue;
		if (r <= 0)
			return 0;
		p += r;
		n -= r;
	}
	return 1;
}

static int write_all(int fd, const char *buf, size_t n)
{
	while (n)
	{
		ssize_t w = send(fd, buf, n, MSG_NOSIGNAL);
		if (w == -1 && errno == EINTR)
			continue;
		if (w <= 0)
			return 0;
		buf += w;
		n -= w;
	}
	return 1;
}

static int send_frame(int fd, const void *data, uint32_t len)
{
	char msg[4 + CHUNK];
	uint32_t n = htonl(len);
	memcpy(msg, &n, 4);
	memcpy(msg + 4, data, len);
	return write_all(fd, msg, 4 + len);
}

static int recv_frame(int fd, char *buf, uint32_t max, uint32_t *len)
{
	if (!read_all(fd, len, 4))
		return 0;
	*len = ntohl(*len);
	return *len <= max && read_all(fd, buf, *len);
}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		printf("Usage: client [ip] [port]\n");
		return 0;
	}

	const int PORT = atoi(argv[2]);
	checkup(PORT < 1 || PORT > 65535, "> Bad port");

	int sd = socket(AF_INET, SOCK_STREAM, 0);
	checkup(sd == -1, "> Socket init failed");

	struct sockaddr_in address = {0};
	address.sin_port = htons(PORT);
	address.sin_family = AF_INET;
	checkup(inet_pton(AF_INET, argv[1], &address.sin_addr) != 1, "> Bad IP");

	checkup(connect(sd, (struct sockaddr *)&address, sizeof address) == -1, "> Connection failed");

	char line[MAX_CMD + 1], out[CHUNK];
	uint32_t len;
	for (;;)
	{
		printf("> ");
		fflush(stdout);
		if (!fgets(line, sizeof line, stdin)) // EOF (ctrl-D)
			break;

		// No newline and not EOF = line didn't fit; drop the rest so it isn't run as a second command.
		if (!strchr(line, '\n') && !feof(stdin))
		{
			int c;
			while ((c = getchar()) != '\n' && c != EOF);
			puts("Command too long");
			continue;
		}
		line[strcspn(line, "\n")] = 0;

		if (!send_frame(sd, line, strlen(line)))
		{
			puts("Connection closed");
			return 1;
		}
		if (!strcmp(line, "exit"))
			break;

		do
		{
			if (!recv_frame(sd, out, CHUNK, &len))
			{
				puts("Connection closed");
				return 1;
			}
			fwrite(out, 1, len, stdout);
			fflush(stdout);
		} while (len);
	}

	close(sd);
	return 0;
}

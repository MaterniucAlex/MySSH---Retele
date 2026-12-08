#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>

#define PORT 1234
#define MAX_CMD 1024 // longest command line the client may send
#define CHUNK 4096   // largest frame payload, both directions

// Wire format, both directions: [uint32 length, network order][payload].
// Server replies with any number of frames, then a zero-length frame = "done".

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

// MSG_NOSIGNAL: a dead client gives EPIPE instead of killing us with SIGPIPE.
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

//static = blocam acces ul la aceasta functie din alte fisiere
static int recv_frame(int fd, char *buf, uint32_t max, uint32_t *len)
{
	if (!read_all(fd, len, 4))
		return 0;
	*len = ntohl(*len);
	return *len <= max && read_all(fd, buf, *len);
}

static int say(int client, const char *s)
{
	return send_frame(client, s, strlen(s));
}

static int cd(int client, const char *dir)
{
	dir += strspn(dir, " ");
	if (!*dir)
		dir = getenv("HOME") ? getenv("HOME") : "/";
	if (chdir(dir) == 0)
		return 1;
	char msg[128];
	snprintf(msg, sizeof msg, "cd: %s: %s\n", dir, strerror(errno));
	return say(client, msg);
}

// Returns 0 only if the client socket died.
static int run(int client, const char *line)
{
	int p[2], ok = 1;
	if (pipe(p) == -1)
		return say(client, "server: pipe failed\n");

	pid_t pid = fork();
	if (pid == -1)
	{
		close(p[0]);
		close(p[1]);
		return say(client, "server: fork failed\n");
	}
	if (pid == 0)
	{
		int null = open("/dev/null", O_RDONLY | O_CLOEXEC);
		if (null != -1)
			dup2(null, STDIN_FILENO); // commands must not read the server's terminal
		dup2(p[1], STDOUT_FILENO);
		dup2(p[1], STDERR_FILENO);
		close(client);
		close(p[0]);
		close(p[1]);
		execl("/bin/sh", "sh", "-c", line, (char *)0);
		_exit(127);
	}
	close(p[1]);

	// shortcut: a background job that keeps the pipe open blocks this read until it exits; upgrade with select/poll + timeout.
	char buf[CHUNK];
	ssize_t n;
	while ((n = read(p[0], buf, sizeof buf)) != 0)
	{
		if (n == -1 && errno == EINTR)
			continue;
		if (n == -1 || !send_frame(client, buf, n))
		{
			ok = 0;
			kill(pid, SIGKILL);
			break;
		}
	}
	close(p[0]);
	waitpid(pid, NULL, 0);
	return ok;
}

static void session(int client)
{
	char line[MAX_CMD + 1];
	uint32_t len;
	while (recv_frame(client, line, MAX_CMD, &len))
	{
		line[len] = 0;
		if (!strcmp(line, "exit"))
			break;
		int is_cd = !strncmp(line, "cd", 2) && (line[2] == 0 || line[2] == ' ');
		int ok = is_cd ? cd(client, line + 2) : run(client, line);
		if (!ok || !send_frame(client, "", 0))
			break;
	}
}

static void reap_children(int sig)
{
	int saved = errno;
	while (waitpid(-1, NULL, WNOHANG) > 0);
	errno = saved;
}

int main(int argc, char **argv)
{
	struct sigaction sa = {0};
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

	struct ifaddrs *ifa_list, *ifa;
	checkup(getifaddrs(&ifa_list) == -1, "> getifaddrs");
	printf("Server addresses:\n");

	for (ifa = ifa_list; ifa; ifa = ifa->ifa_next)
	{
		if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET)
			continue;
		if (ifa->ifa_flags & IFF_LOOPBACK)
			continue;
		char ip[INET_ADDRSTRLEN];
		struct sockaddr_in *sin = (struct sockaddr_in *)ifa->ifa_addr;
		inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof ip);
		printf("  %s: %s:%d\n", ifa->ifa_name, ip, PORT);
	}
	freeifaddrs(ifa_list);

	// 3 = max pending (not yet accepted) connections
	printf("Listening for connections\n");
	checkup(listen(sd, 3) == -1, "> Listening failed");

	while (1) {
		int client = accept(sd, NULL, NULL);
		if (client == -1)
		{
			perror("accept"); // transient errors must not kill the server
			continue;
		}
		printf("Connection found\n");

		pid_t pid = fork();
		if (pid == 0)
		{
			close(sd);
			signal(SIGCHLD, SIG_DFL); // session waitpid()s its own command; the reaper would steal it
			session(client);
			close(client);
			_exit(0);
		}
		if (pid == -1)
			perror("fork");
		close(client);
	}
}

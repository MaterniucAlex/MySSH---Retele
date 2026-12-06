serverName := server
clientName := client
serverSrc := src/server.c
clientSrc := src/client.c
libs := -lm

all:
	@mkdir -p build/
	@gcc -o build/${serverName} ${serverSrc} -I include -L lib ${libs}
	@gcc -o build/${clientName} ${clientSrc} -I include -L lib ${libs}
clean:
	rm build/${clientName} build/${serverName}

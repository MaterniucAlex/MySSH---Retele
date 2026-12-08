serverName := server
clientName := client
serverSrc := src/server.c
clientSrc := src/client.c
libs := -lm -lc

all:
	@mkdir -p build/
	@gcc -o build/${serverName} ${serverSrc} -I include -L lib ${libs} -Wall
	@gcc -o build/${clientName} ${clientSrc} -I include -L lib ${libs} -Wall
windows:
	@mkdir -p build/
	@x86_64-w64-mingw32-gcc -o build/${serverName} ${serverSrc} -I include -L lib ${libs} -Wall
clean:
	rm build/${clientName} build/${serverName}

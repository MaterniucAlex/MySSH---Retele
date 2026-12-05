appName := app
srcFiles := src/main.c
libs := -lm

all:
	@mkdir -p build/
	@gcc -o build/${appName} ${srcFiles} -I include -L lib ${libs} \
	&& build/${appName} \
	&& rm build/${appName}
	

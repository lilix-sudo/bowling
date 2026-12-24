NWLINK = npx --yes -- nwlink@0.0.19
CC = arm-none-eabi-gcc
CFLAGS = -std=c99 -Os -Wall $(shell $(NWLINK) eadk-cflags-device)
LDFLAGS = -Wl,--relocatable -nostartfiles --specs=nosys.specs

output/bowling.nwa: output/main.o output/icon.o
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -o $@

output/main.o: src/main.c
	@mkdir -p output
	$(CC) $(CFLAGS) -c $< -o $@

output/icon.o: src/icon.png
	@mkdir -p output
	$(NWLINK) png-icon-o $< $@

clean:
	rm -rf output

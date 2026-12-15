CC ?= cc
BUILD ?= build
CPPFLAGS += -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -Isrc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror
LDLIBS += -lncurses -ltinfo -lcrypto
.PHONY: all test test-operator clean
all: $(BUILD)/lprip $(BUILD)/test-protocol
$(BUILD):
	mkdir -p "$@"
$(BUILD)/lprip: src/lprip.c src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/lprip.c src/protocol.c -o "$@" $(LDFLAGS) $(LDLIBS)
$(BUILD)/test-protocol: tests/test_protocol.c src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_protocol.c src/protocol.c -o "$@" $(LDFLAGS)
test: all
	$(BUILD)/test-protocol
	python3 tests/separation.py "$(abspath $(BUILD)/lprip)"
test-operator: all
	python3 tests/operator_controls.py "$(abspath $(BUILD)/lprip)"
clean:
	rm -f "$(BUILD)/lprip" "$(BUILD)/test-protocol"

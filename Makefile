CC ?= cc
BUILD ?= build
CPPFLAGS += -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -Isrc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror
LDLIBS += -lncurses -ltinfo -lcrypto
.PHONY: all test test-operator test-native clean
all: $(BUILD)/lprip $(BUILD)/lpnative $(BUILD)/test-protocol $(BUILD)/test-native
$(BUILD):
	mkdir -p "$@"
$(BUILD)/lprip: src/lprip.c src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/lprip.c src/protocol.c -o "$@" $(LDFLAGS) $(LDLIBS)
$(BUILD)/test-protocol: tests/test_protocol.c src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_protocol.c src/protocol.c -o "$@" $(LDFLAGS)
$(BUILD)/lpnative: src/lpnative.c src/native.c src/native.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/lpnative.c src/native.c -o "$@" $(LDFLAGS) -lcrypto
$(BUILD)/test-native: tests/test_native.c src/native.c src/native.h src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_native.c src/native.c src/protocol.c -o "$@" $(LDFLAGS)
test: all
	$(BUILD)/test-protocol
	python3 tests/separation.py "$(abspath $(BUILD)/lprip)"
test-operator: all
	python3 tests/operator_controls.py "$(abspath $(BUILD)/lprip)"
test-native: all
	$(BUILD)/test-native
	python3 tests/native_sidecar.py "$(abspath $(BUILD)/lprip)" "$(abspath $(BUILD)/lpnative)"
clean:
	rm -f "$(BUILD)/lprip" "$(BUILD)/lpnative" "$(BUILD)/test-protocol" "$(BUILD)/test-native"

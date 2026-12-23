CC ?= cc
BUILD ?= build
CPPFLAGS += -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -Isrc
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Werror
LDLIBS += -lncurses -ltinfo -lcrypto
.PHONY: all test test-operator test-native test-managed test-plain test-framed-eoj test-history test-pdf-helper clean
all: $(BUILD)/lprip $(BUILD)/lpnative $(BUILD)/test-protocol $(BUILD)/test-native $(BUILD)/test-plain
$(BUILD):
	mkdir -p "$@"
$(BUILD)/lprip: src/lprip.c src/protocol.c src/protocol.h src/service.c src/service.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/lprip.c src/protocol.c src/service.c -o "$@" $(LDFLAGS) $(LDLIBS)
$(BUILD)/test-protocol: tests/test_protocol.c src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_protocol.c src/protocol.c -o "$@" $(LDFLAGS)
$(BUILD)/lpnative: src/lpnative.c src/native.c src/native.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) src/lpnative.c src/native.c -o "$@" $(LDFLAGS) -lcrypto
$(BUILD)/test-native: tests/test_native.c src/native.c src/native.h src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_native.c src/native.c src/protocol.c -o "$@" $(LDFLAGS)
$(BUILD)/test-plain: tests/test_plain.c src/native.c src/native.h src/protocol.c src/protocol.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_plain.c src/native.c src/protocol.c -o "$@" $(LDFLAGS)
test: all
	$(BUILD)/test-protocol
	python3 tests/separation.py "$(abspath $(BUILD)/lprip)"
test-operator: all
	python3 tests/operator_controls.py "$(abspath $(BUILD)/lprip)"
test-native: all
	$(BUILD)/test-native
	python3 tests/native_sidecar.py "$(abspath $(BUILD)/lprip)" "$(abspath $(BUILD)/lpnative)"
test-managed: all
	python3 tests/managed_native.py "$(abspath $(BUILD)/lprip)" "$(abspath $(BUILD)/lpnative)"
test-plain: all
	$(BUILD)/test-plain
	python3 tests/plain_native.py "$(abspath $(BUILD)/lprip)" "$(abspath $(BUILD)/lpnative)"
test-framed-eoj: all
	python3 tests/framed_eoj.py "$(abspath $(BUILD)/lprip)" "$(abspath $(BUILD)/lpnative)"
test-history: all
	python3 tests/history_sort.py "$(abspath $(BUILD)/lprip)"
test-pdf-helper:
	python3 tests/pdf_helper.py "$(abspath deployment/cvtpdf.sh)"
clean:
	rm -f "$(BUILD)/lprip" "$(BUILD)/lpnative" "$(BUILD)/test-protocol" "$(BUILD)/test-native" "$(BUILD)/test-plain"

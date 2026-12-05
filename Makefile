CC ?= cc
HOSTAP_SRC ?= /opt/radius-lab/src/wpa_supplicant-2.12
BUILD ?= build
CFLAGS ?= -O2 -g
WARN = -std=gnu11 -Wall -Wextra -Werror
CPPFLAGS += -Isrc/common -Isrc/switch -Isrc/radius -Isrc/supplicant
HOSTAP_CPP = -D_DEFAULT_SOURCE -DCONFIG_CTRL_IFACE -DCONFIG_CTRL_IFACE_UNIX \
             -I$(HOSTAP_SRC)/src/common -I$(HOSTAP_SRC)/src/utils
NET_CPP = $(shell pkg-config --cflags libmnl libnftnl)
NET_LIB = $(shell pkg-config --libs libmnl libnftnl)
APP = src/common/app.c
CONTROL = src/common/control.c $(BUILD)/wpa_ctrl.o $(BUILD)/os_unix.o
BIN = $(BUILD)/supplicant $(BUILD)/switch_controller $(BUILD)/radius_controller

.PHONY: all test
all: $(BIN)

$(BUILD):
	mkdir -p $@

$(BUILD)/wpa_ctrl.o: $(HOSTAP_SRC)/src/common/wpa_ctrl.c | $(BUILD)
	$(CC) $(HOSTAP_CPP) $(CFLAGS) -std=gnu11 -c $< -o $@

$(BUILD)/os_unix.o: $(HOSTAP_SRC)/src/utils/os_unix.c | $(BUILD)
	$(CC) $(HOSTAP_CPP) $(CFLAGS) -std=gnu11 -c $< -o $@

$(BUILD)/supplicant: $(APP) $(CONTROL) src/supplicant/main.c src/supplicant/probe.c $(wildcard src/common/*.h src/supplicant/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(HOSTAP_CPP) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c %.o,$^) -o $@

$(BUILD)/switch_controller: $(APP) $(CONTROL) src/switch/main.c src/switch/observer.c src/switch/nas.c src/switch/policy.c src/switch/datapath_nft.c src/switch/links.c $(wildcard src/common/*.h src/switch/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(HOSTAP_CPP) $(NET_CPP) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c %.o,$^) $(NET_LIB) -pthread -o $@

$(BUILD)/radius_controller: $(APP) src/radius/main.c src/radius/results.c $(wildcard src/common/*.h src/radius/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) -o $@

$(BUILD)/unit: $(APP) src/switch/policy.c src/switch/observer.c src/switch/nas.c src/radius/results.c tests/step10/unit.c $(wildcard src/common/*.h src/switch/*.h src/radius/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) -pthread -o $@

$(BUILD)/link_events: src/switch/links.c tests/step10/link_events.c src/switch/datapath.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(NET_CPP) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) $(NET_LIB) -o $@

test: $(BUILD)/unit $(BUILD)/link_events test-recheck
	$(BUILD)/unit
	$(BUILD)/link_events

$(BUILD)/kernel_lease: $(APP) src/switch/datapath_nft.c src/switch/links.c tests/step10/kernel_lease.c $(wildcard src/common/*.h src/switch/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(NET_CPP) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) $(NET_LIB) -o $@

$(BUILD)/recheck: src/radius/recheck.c src/radius/recheck.h tests/phase5/recheck.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) -o $@

.PHONY: test-recheck
test-recheck: $(BUILD)/recheck $(BUILD)/recheck_admission
	$(BUILD)/recheck
	$(BUILD)/recheck_admission

$(BUILD)/recheck_admission: src/radius/recheck.c src/radius/recheck_ledger.c src/switch/recheck_lease.c tests/phase5/recheck_admission.c $(wildcard src/radius/recheck*.h src/switch/recheck*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(LDFLAGS) $(filter %.c,$^) -o $@

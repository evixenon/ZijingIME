CXXFLAGS ?= -O2 -Wall -Wextra
ifeq ($(shell pkg-config --atleast-version=5.0.14 Fcitx5Core && echo yes),)
$(error Fcitx5Core >= 5.0.14 development files and pkg-config are required)
endif
BUILD ?= build
LIBDIR ?= $(shell pkg-config --variable=libdir Fcitx5Core)/fcitx5
DATADIR ?= $(shell pkg-config --variable=prefix Fcitx5Core)/share/fcitx5
FCITX_FLAGS := $(shell pkg-config --cflags --libs Fcitx5Core)
CORE = ../src/core
SOURCES = zijing.cpp $(CORE)/code_table.cpp $(CORE)/input_state.cpp

.PHONY: install uninstall check
$(BUILD)/libzijing.so: $(SOURCES) $(wildcard $(CORE)/*.h)
	mkdir -p $(BUILD)
	$(CXX) -std=c++20 $(CPPFLAGS) $(CXXFLAGS) -fPIC -shared -I$(CORE) $(SOURCES) $(LDFLAGS) -Wl,-z,defs $(FCITX_FLAGS) -o $@

install: $(BUILD)/libzijing.so
	install -Dm755 $< $(DESTDIR)$(LIBDIR)/libzijing.so
	install -Dm644 addon.conf $(DESTDIR)$(DATADIR)/addon/zijing.conf
	install -Dm644 inputmethod.conf $(DESTDIR)$(DATADIR)/inputmethod/zijing.conf

uninstall:
	rm -f $(DESTDIR)$(LIBDIR)/libzijing.so $(DESTDIR)$(DATADIR)/addon/zijing.conf $(DESTDIR)$(DATADIR)/inputmethod/zijing.conf

$(BUILD)/test-linux: ../tests/linux.cpp
	mkdir -p $(BUILD)
	$(CXX) -std=c++20 $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG $< $(LDFLAGS) $(FCITX_FLAGS) -o $@

check: $(BUILD)/test-linux $(BUILD)/libzijing.so
	@set -e; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	$(MAKE) install DESTDIR="$$tmp"; \
	HOME="$$tmp" XDG_DATA_HOME="$$tmp/data" XDG_CACHE_HOME="$$tmp/cache" XDG_CONFIG_HOME="$$tmp/config" \
	FCITX_ADDON_DIRS="$$tmp$(LIBDIR)" FCITX_DATA_DIRS="$$tmp$(DATADIR)" \
	$(BUILD)/test-linux --disable=all --enable=zijing

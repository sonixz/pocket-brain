# Pocket Brain host build: core library, unit tests and the pbcard tool.
# Nothing here talks to the device.

CXX      ?= g++
CXXSTD   := -std=c++17
WARN     := -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion \
            -Wnon-virtual-dtor -Wold-style-cast -Wcast-align -Wnull-dereference \
            -Wdouble-promotion -Wformat=2 -Werror
CXXFLAGS ?= -O2 -g
INCLUDES := -Ilib/pb_core/include -Ilib/pb_mcp/include -Ilib/pb_memory/include -Ilib/pb_memory/host \
            -Ilib/pb_ui/include -Ilib/pb_portal/include -isystem third_party/ArduinoJson
BUILD    := build/host
# mbedTLS (same library and version as ESP-IDF) for pb_tls and pbsim, fetched
# and checked by tools/fetch-mbedtls.sh. Override MBEDTLS_DIR to share a copy.
MBEDTLS_DIR ?= build/third_party
MBEDTLS  := $(MBEDTLS_DIR)/mbedtls-3.6.6
MBEDTLS_LIBS := $(MBEDTLS)/library/libmbedtls.a $(MBEDTLS)/library/libmbedx509.a \
                $(MBEDTLS)/library/libmbedcrypto.a
TLS_INC  := -Ilib/pb_tls/include -isystem $(MBEDTLS)/include
CLANG_FORMAT ?= clang-format

CORE_SRC := $(wildcard lib/pb_core/src/*.cpp)
MCP_SRC  := $(wildcard lib/pb_mcp/src/*.cpp)
MEM_SRC  := $(wildcard lib/pb_memory/src/*.cpp) lib/pb_memory/host/folder_note_store.cpp
TLS_SRC  := $(wildcard lib/pb_tls/src/*.cpp)
UI_SRC   := $(wildcard lib/pb_ui/src/*.cpp)
PORTAL_SRC := $(wildcard lib/pb_portal/src/*.cpp)
# The Pocket Habit profile judge and engine (Loop 026): a host prototype, not in the firmware.
PROFILE_SRC := $(wildcard lib/pb_profile/src/*.cpp)
PROFILE_INC := -Ilib/pb_profile/include
PROFILE_CONTRACT := contracts/pocket-habit-profile/1
PRESETS_CONTRACT := contracts/pocket-habit-presets/1
SHOTS_SRC := $(wildcard tools/pbshots/*.cpp)
HEADERS  := $(wildcard lib/pb_core/include/pb/*.hpp lib/pb_mcp/include/pb/mcp/*.hpp \
            lib/pb_memory/include/pb/memory/*.hpp lib/pb_memory/host/*.hpp lib/pb_memory/src/*.hpp \
            lib/pb_tls/include/pb/tls/*.hpp lib/pb_ui/include/pb/ui/*.hpp lib/pb_ui/src/*.hpp \
            lib/pb_portal/include/pb/portal/*.hpp lib/pb_portal/src/*.hpp \
            lib/pb_profile/include/pb/profile/*.hpp)
SOURCES  := $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(TLS_SRC) $(UI_SRC) $(PORTAL_SRC) $(PROFILE_SRC) $(HEADERS) test/host/test_main.cpp \
            test/host/test_mcp.cpp test/host/test_memory.cpp test/host/test_tls.cpp test/host/test_ui.cpp \
            test/host/test_portal.cpp test/host/test_profile.cpp test/host/test_hal_note_store.cpp \
            test/host/fake_hal/HalStorage.h test/host/fake_hal/util/TaskWatchdog.h \
            tools/pbprofile/pbprofile.cpp tools/pbcard/pbcard.cpp tools/pbsim/pbsim.cpp tools/pbsim/tls_stream.cpp \
            tools/pbsim/tls_stream.hpp tools/pbbench/pbbench.cpp $(SHOTS_SRC) \
            $(wildcard tools/pbshots/*.hpp) src/main.cpp
# The reader's source tree, for its fonts (tools/pbshots only). firmware/build.sh makes it.
CROSSPOINT_DIR ?= build/crosspoint

.PHONY: all test e2e sim bench shots brand site tidy lint format format-check scan clean \
        hub hub-test hub-lint hub-format hub-format-check

all: $(BUILD)/test_core $(BUILD)/test_mcp $(BUILD)/test_memory $(BUILD)/test_tls $(BUILD)/test_ui \
     $(BUILD)/test_portal $(BUILD)/test_profile $(BUILD)/test_hal_note_store $(BUILD)/pbcard $(BUILD)/pbprofile \
     $(BUILD)/pbsim

$(MBEDTLS_LIBS) &:
	bash tools/fetch-mbedtls.sh $(MBEDTLS_DIR)

$(BUILD)/test_core: $(CORE_SRC) test/host/test_main.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) test/host/test_main.cpp -o $@

$(BUILD)/test_mcp: $(CORE_SRC) $(MCP_SRC) test/host/test_mcp.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) $(MCP_SRC) test/host/test_mcp.cpp -o $@

$(BUILD)/test_memory: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) test/host/test_memory.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) test/host/test_memory.cpp -o $@

# The portal's page as the firmware carries it (Loop 022): the committed gzip file,
# checked against the page, and the two policy hashes, as a source file. The firmware
# build makes the same file with the same tool.
PORTAL_PAGE     := lib/pb_portal/web/portal.html
PORTAL_PAGE_SRC := $(BUILD)/gen/portal_page_data.cpp
$(PORTAL_PAGE_SRC): $(PORTAL_PAGE) $(PORTAL_PAGE).gz tools/pbportal/embed_page.py
	@mkdir -p $(BUILD)/gen
	python3 -I tools/pbportal/embed_page.py source $(PORTAL_PAGE) $(PORTAL_PAGE).gz $@

# After changing the page: write its gzip file again, then commit both.
.PHONY: portal-gzip
portal-gzip:
	python3 -I tools/pbportal/embed_page.py gzip $(PORTAL_PAGE) $(PORTAL_PAGE).gz

# The web portal (Loop 014): login, session, request guard, note check, routes,
# and the contract exchanges of test/fixtures/portal-api.
$(BUILD)/test_portal: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PORTAL_SRC) $(PORTAL_PAGE_SRC) test/host/test_portal.cpp $(HEADERS) \
                      $(wildcard test/fixtures/portal-api/*.json)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PORTAL_SRC) $(PORTAL_PAGE_SRC) test/host/test_portal.cpp -o $@

$(BUILD)/test_ui: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(UI_SRC) test/host/test_ui.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(UI_SRC) test/host/test_ui.cpp -o $@

$(BUILD)/test_tls: $(CORE_SRC) $(MCP_SRC) $(TLS_SRC) test/host/test_tls.cpp $(HEADERS) $(MBEDTLS_LIBS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) $(TLS_INC) \
	  $(CORE_SRC) $(MCP_SRC) $(TLS_SRC) test/host/test_tls.cpp $(MBEDTLS_LIBS) -o $@

$(BUILD)/pbsim: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(TLS_SRC) $(PORTAL_SRC) $(PORTAL_PAGE_SRC) tools/pbsim/pbsim.cpp tools/pbsim/tls_stream.cpp \
                tools/pbsim/tls_stream.hpp $(HEADERS) $(MBEDTLS_LIBS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) $(INCLUDES) $(TLS_INC) $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(TLS_SRC) \
	  $(PORTAL_SRC) $(PORTAL_PAGE_SRC) tools/pbsim/pbsim.cpp tools/pbsim/tls_stream.cpp $(MBEDTLS_LIBS) -o $@

# Index benchmark on synthetic notes (no sanitizers: it measures time).
$(BUILD)/pbbench: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) tools/pbbench/pbbench.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) -O2 $(INCLUDES) $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) tools/pbbench/pbbench.cpp -o $@

# Every Pocket Habit screen as a PNG, drawn with the reader's own fonts (GPLv3 tool:
# it compiles CrossPoint's font tables, so it needs the reader's source tree and zlib).
$(BUILD)/pbshots: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(UI_SRC) $(SHOTS_SRC) $(HEADERS) \
                  $(wildcard tools/pbshots/*.hpp)
	@test -d $(CROSSPOINT_DIR)/lib/EpdFont/builtinFonts || \
	  { echo "pbshots: no reader source in $(CROSSPOINT_DIR) (run firmware/build.sh, or set CROSSPOINT_DIR)"; exit 1; }
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) $(INCLUDES) -isystem $(CROSSPOINT_DIR)/lib/EpdFont \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(UI_SRC) $(SHOTS_SRC) -lz -o $@

shots: $(BUILD)/pbshots
	$(abspath $(BUILD)/pbshots) build/pbshots

# The brand images in docs/brand/: the mark, the demo screens (drawn by pbshots) and the two
# composed images (drawn by a headless browser, set CHROME). See docs/brand.md.
brand: $(BUILD)/pbshots
	PBSHOTS=$(abspath $(BUILD)/pbshots) bash tools/brand/build.sh

# The project site in build/site: landing page, simulator, brand images, devlog. See docs/site.md.
site:
	bash tools/site/build.sh build/site

bench: $(BUILD)/pbbench
	$(abspath $(BUILD))/pbbench 1000 150
	$(abspath $(BUILD))/pbbench 1000 300

# The firmware's own note store (GPL overlay, Loop 022), compiled for the host against a
# stand-in for the card that can cut the power (test/host/fake_hal). It shows the store's
# logic, power cuts included; SdFat and a real card are not in it.
HAL_STORE_SRC := firmware/overlay/src/pocketbrain/HalNoteStore.cpp
$(BUILD)/test_hal_note_store: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PORTAL_SRC) $(HAL_STORE_SRC) \
                              firmware/overlay/src/pocketbrain/HalNoteStore.h test/host/test_hal_note_store.cpp \
                              test/host/fake_hal/HalStorage.h test/host/fake_hal/util/TaskWatchdog.h $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) \
	  -Itest/host/fake_hal -Ifirmware/overlay/src/pocketbrain \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PORTAL_SRC) $(HAL_STORE_SRC) test/host/test_hal_note_store.cpp -o $@

# The Pocket Habit profile (Loop 026): the judge of pocket-habit-profile/1 and the engine
# that computes a day from a profile and a history. See docs/pocket-habit-engine.md.
$(BUILD)/test_profile: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PROFILE_SRC) test/host/test_profile.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) $(PROFILE_INC) \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PROFILE_SRC) test/host/test_profile.cpp -o $@

$(BUILD)/pbprofile: $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PROFILE_SRC) tools/pbprofile/pbprofile.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) -fsanitize=address,undefined $(INCLUDES) $(PROFILE_INC) \
	  $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(PROFILE_SRC) tools/pbprofile/pbprofile.cpp -o $@

$(BUILD)/pbcard: $(CORE_SRC) tools/pbcard/pbcard.cpp $(HEADERS)
	@mkdir -p $(BUILD)
	$(CXX) $(CXXSTD) $(WARN) $(CXXFLAGS) $(INCLUDES) $(CORE_SRC) tools/pbcard/pbcard.cpp -o $@

test: $(BUILD)/test_core $(BUILD)/test_mcp $(BUILD)/test_memory $(BUILD)/test_tls $(BUILD)/test_ui \
      $(BUILD)/test_portal $(BUILD)/test_profile $(BUILD)/test_hal_note_store $(BUILD)/pbcard $(BUILD)/pbprofile
	$(abspath $(BUILD))/test_core
	$(abspath $(BUILD))/test_mcp
	$(abspath $(BUILD))/test_memory
	$(abspath $(BUILD))/test_tls
	$(abspath $(BUILD))/test_ui
	$(abspath $(BUILD))/test_portal test/fixtures/portal-api test/fixtures/exchange $(PORTAL_PAGE)
	$(abspath $(BUILD))/test_hal_note_store
	$(abspath $(BUILD))/test_profile $(PROFILE_CONTRACT) contracts/reader-mcp/1
	$(abspath $(BUILD))/pbprofile contract $(PROFILE_CONTRACT)
	python3 -I tools/pbprofile/check_schema.py $(PROFILE_CONTRACT)
	@if [ -d $(PRESETS_CONTRACT) ]; then $(abspath $(BUILD))/pbprofile presets $(PRESETS_CONTRACT); \
	 else echo "pbprofile: $(PRESETS_CONTRACT) is not in this tree: the presets of Loop 028 were NOT run"; fi
	bash tools/check-log-secrets.sh
	python3 -I test/tools/test_flashimg.py
	python3 -I test/tools/test_pbexchange.py
	python3 -I test/tools/test_embed_page.py
	python3 -I test/tools/test_reader_mcp_contract.py
	python3 -I test/tools/test_check_schema.py
	bash test/web/run.sh
	$(abspath $(BUILD))/pbcard check test/fixtures/card-good
	! $(abspath $(BUILD))/pbcard check test/fixtures/card-bad > /dev/null

# Lint = strict compile of every translation unit with all warnings as errors.
lint: $(MBEDTLS_LIBS)
	$(CXX) $(CXXSTD) $(WARN) -fsyntax-only $(INCLUDES) $(TLS_INC) $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(TLS_SRC) \
	  $(UI_SRC) $(PORTAL_SRC) test/host/test_main.cpp test/host/test_mcp.cpp test/host/test_memory.cpp \
	  test/host/test_tls.cpp test/host/test_ui.cpp test/host/test_portal.cpp tools/pbcard/pbcard.cpp tools/pbsim/pbsim.cpp tools/pbsim/tls_stream.cpp \
	  tools/pbbench/pbbench.cpp
	$(CXX) $(CXXSTD) $(WARN) -fsyntax-only $(INCLUDES) $(PROFILE_INC) $(PROFILE_SRC) test/host/test_profile.cpp \
	  tools/pbprofile/pbprofile.cpp
	$(CXX) $(CXXSTD) $(WARN) -fsyntax-only $(INCLUDES) -Itest/host/fake_hal -Ifirmware/overlay/src/pocketbrain \
	  $(HAL_STORE_SRC) test/host/test_hal_note_store.cpp

# Static analysis (clang-tidy 19, config in .clang-tidy) of Pocket Brain's own code.
CLANG_TIDY ?= clang-tidy
TIDY_SRC := $(CORE_SRC) $(MCP_SRC) $(MEM_SRC) $(TLS_SRC) $(UI_SRC) $(PORTAL_SRC) tools/pbsim/pbsim.cpp tools/pbsim/tls_stream.cpp \
            tools/pbcard/pbcard.cpp tools/pbbench/pbbench.cpp
tidy: $(MBEDTLS_LIBS)
	$(CLANG_TIDY) --quiet $(TIDY_SRC) -- $(CXXSTD) $(INCLUDES) $(TLS_INC)
	$(CLANG_TIDY) --quiet $(PROFILE_SRC) tools/pbprofile/pbprofile.cpp -- $(CXXSTD) $(INCLUDES) $(PROFILE_INC)

# End-to-end: real HTTP requests (curl) against the running simulator.
e2e: $(BUILD)/pbsim
	bash test/e2e/pbsim_e2e.sh $(BUILD)/pbsim
	bash test/e2e/portal_e2e.sh $(BUILD)/pbsim
	bash test/e2e/reader_mcp_contract.sh $(BUILD)/pbsim

# Optional: the web portal in a real browser (headless Chromium through the
# Playwright Python module, which this repository does not install). Not run by CI.
PYTHON ?= python3
.PHONY: portal-probe
portal-probe: $(BUILD)/pbsim
	$(PYTHON) test/e2e/portal_browser_probe.py $(BUILD)/pbsim

# Optional too: the portal's own page driven in that browser, as a person would
# (sign in, edit, conflict, trash, Pocket Habit correction, export, import).
# PB_PAGE_SHOTS=<folder> keeps pictures of each screen.
.PHONY: portal-page
portal-page: $(BUILD)/pbsim
	$(PYTHON) test/e2e/portal_page_test.py $(BUILD)/pbsim

# The same test with the page as the firmware carries it: the browser unpacks the gzip
# bytes itself and runs the script only if the policy's hashes are the right ones.
.PHONY: portal-page-firmware
portal-page-firmware: $(BUILD)/pbsim
	PB_PORTAL_PAGE=@firmware $(PYTHON) test/e2e/portal_page_test.py $(BUILD)/pbsim

# Run the simulator interactively (https://127.0.0.1:8765, data in build/pbsim/).
# SIM_ARGS adds options, for example SIM_ARGS="--portal-page lib/pb_portal/web/portal.html"
# to serve the portal's page: type `portal` in the simulator to get a sign-in code.
SIM_ARGS ?=
sim: $(BUILD)/pbsim
	@mkdir -p build/pbsim
	$(abspath $(BUILD))/pbsim --card build/pbsim/card --state build/pbsim/tokens.json $(SIM_ARGS)

format:
	$(CLANG_FORMAT) -i $(SOURCES)

format-check:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)

# Public-safety scan of tracked files: secrets and hardware identifiers.
scan:
	bash tools/scan-public.sh

# Pocket Hub, the Desktop Hub (hub/, Python standard library only; see hub/README.md).
# Lint and format need ruff and mypy: pip install ruff==0.8.6 mypy==1.14.1
PYTHON ?= python3
RUFF   ?= ruff
MYPY   ?= mypy

hub:
	cd hub && $(PYTHON) -m pocket_hub serve

hub-test:
	cd hub && $(PYTHON) -m unittest discover -s tests -t .

hub-lint:
	cd hub && $(RUFF) check . && $(MYPY)

hub-format:
	cd hub && $(RUFF) format .

hub-format-check:
	cd hub && $(RUFF) format --check .

clean:
	rm -rf build

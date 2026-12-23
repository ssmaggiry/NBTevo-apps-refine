# Host checks (Linux/macOS, no QNX needed). The ARM build is build_taxi.sh.
#   make test        unit tests + resource consistency + target-flag syntax check of plugin and worker
#   make layout      regenerate manifests/ from art/ (add AREA="1104 420 52 10" to change the screen rectangle)
CC ?= cc
CXX ?= c++
PYTHON ?= python3
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Werror
AREA ?= 1104 420 52 10
.PHONY: test check-plugin check-worker layout clean

build:
	mkdir -p build

build/taxi_sim: tests/taxi_sim.c src/common/taxi_meter.c src/common/taxi_meter.h | build
	$(CC) $(CFLAGS) -Isrc/common $(filter %.c,$^) -lm -o $@

build/test-taxi-meter: tests/test_taxi_meter.c src/common/taxi_meter.c src/common/taxi_ride.c src/common/taxi_meter.h | build
	$(CC) $(CFLAGS) -Isrc/common $(filter %.c,$^) -lm -o $@

build/test-taxi-log: tests/test_taxi_log.c src/common/taxi_log.c src/common/taxi_log.h | build
	$(CC) $(CFLAGS) -Isrc/common $(filter %.c,$^) -o $@

build/test-taxi-update: tests/test_taxi_update.c src/common/taxi_update.c src/common/taxi_log.c src/common/taxi_update.h | build
	$(CC) $(CFLAGS) -DTAXI_UPDATE_TESTING -Isrc/common $(filter %.c,$^) -o $@

build/test-most-watch: tests/test_most_watch.c src/common/most/most_watch.c src/common/most/most_watch.h | build
	$(CC) $(CFLAGS) -Isrc/common -Isrc/common/most tests/test_most_watch.c src/common/most/most_watch.c src/common/most/dsi_client.c src/common/most/dsi_bind.c -ldl -lpthread -o $@

build/test-taxi-child: tests/test_taxi_child.c src/common/taxi_child.h | build
	$(CC) $(CFLAGS) -Isrc/common tests/test_taxi_child.c -o $@

build/test-diag-link: tests/test_diag_link.c src/common/diag_link.c src/common/diag_link.h src/common/gauge_core.c | build
	$(CC) -std=c99 -include stddef.h -O2 -Wall -Wextra -Werror -Isrc/common $(filter %.c,$^) -lm -o $@

# Plugin with the target's language flags (C++98, no exceptions).
check-plugin: src/plugins/taxi_deck.cpp
	$(CXX) -std=gnu++98 -Wall -Wextra -Werror -fno-exceptions -fsyntax-only -Isdk -Isrc/common -Isrc/ipc $<

check-worker:
	for f in src/workers/taxi_worker.c src/common/gauge_core.c src/common/taxi_log.c src/common/taxi_update.c src/common/diag_link.c src/common/most/*.c; do \
	  $(CC) -std=c99 -include stddef.h -Wall -Wextra -Werror -fsyntax-only -Isrc/common -Isrc/ipc -Isrc/workers $$f || exit 1; done

test: build/taxi-worker-host build/test-diag-link build/test-most-watch build/test-taxi-child build/test-taxi-meter build/test-taxi-log build/test-taxi-update build/taxi_sim check-plugin check-worker
	./build/test-taxi-meter
	./build/test-taxi-log
	./build/test-taxi-update
	./build/test-taxi-child
	./build/test-most-watch
	./build/test-diag-link
	$(PYTHON) -B tests/test_taxi_resources.py
	$(PYTHON) -B tests/test_taxi_worker.py build/taxi-worker-host

build/taxi-worker-host: src/workers/taxi_worker.c src/common/diag_link.c src/common/gauge_core.c src/common/diag_link.h src/ipc/taxi_frame.h
	@mkdir -p build
	$(CC) -std=c99 -include stddef.h -O2 -Wall -Wextra -Werror -Isrc/common -Isrc/ipc -Isrc/workers src/workers/taxi_worker.c \
	  src/common/gauge_core.c src/common/diag_link.c src/common/most/*.c -lm -ldl -lpthread -o $@

layout: build/taxi_sim
	$(PYTHON) ../tools/build_taxi_layout.py --art ../art/TaxiMeter_ALL_Images.orig.zip --sim build/taxi_sim \
	  --out manifests --area $(AREA) --layout wide --preview ../preview

preview:
	$(PYTHON) ../tools/make_preview.py

clean:
	rm -rf build out

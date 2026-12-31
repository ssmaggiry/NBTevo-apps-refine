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

build/test-taxi-meter: tests/test_taxi_meter.c src/common/taxi_meter.c src/common/taxi_ride.c src/common/taxi_city.c src/common/taxi_meter.h src/common/taxi_city.bin | build
	$(CC) $(CFLAGS) -Isrc/common $(filter %.c,$^) -lm -o $@

build/test-taxi-log: tests/test_taxi_log.c src/common/taxi_log.c src/common/taxi_log.h | build
	$(CC) $(CFLAGS) -Isrc/common $(filter %.c,$^) -o $@

build/test-taxi-update: tests/test_taxi_update.c src/common/taxi_update.c src/common/taxi_log.c src/common/taxi_update.h | build
	$(CC) $(CFLAGS) -DTAXI_UPDATE_TESTING -Isrc/common $(filter %.c,$^) -o $@

# the whole plugin with a stand-in framework; its data folder is a relative path, so it runs in a folder of its own
build/test-taxi-cds: tests/test_taxi_cds.cpp src/plugins/taxi_deck.cpp src/common/taxi_meter.h src/common/taxi_time.h | build
	for f in taxi_meter taxi_ride taxi_log taxi_update taxi_city; do \
	  $(CC) -std=c99 -include stddef.h -O1 '-DTAXI_DATA_DIR="data"' -Isrc/common -c src/common/$$f.c -o build/cds-$$f.o || exit 1; done
	$(CXX) -std=gnu++98 -O1 -fno-exceptions '-DTAXI_DATA_DIR="data"' -Isdk -Isrc/common $< build/cds-*.o -rdynamic -ldl -lpthread -lm -o $@

# Plugin with the target's language flags (C++98, no exceptions).
check-plugin: src/plugins/taxi_deck.cpp
	$(CXX) -std=gnu++98 -Wall -Wextra -Werror -fno-exceptions -fsyntax-only -Isdk -Isrc/common $<

check-worker:
	for f in src/workers/retired_worker.c src/common/taxi_*.c; do \
	  $(CC) -std=c99 -include stddef.h -Wall -Wextra -Werror -fsyntax-only -Isrc/common $$f || exit 1; done

test: build/test-taxi-cds build/test-taxi-meter build/test-taxi-log build/test-taxi-update build/taxi_sim check-plugin check-worker
	./build/test-taxi-meter
	./build/test-taxi-log
	./build/test-taxi-update
	rm -rf build/cds-run && mkdir build/cds-run && cd build/cds-run && ../test-taxi-cds
	$(PYTHON) -B tests/test_taxi_resources.py

layout: build/taxi_sim
	$(PYTHON) ../tools/build_taxi_layout.py --art ../art/TaxiMeter_ALL_Images.orig.zip --sim build/taxi_sim \
	  --out manifests --area $(AREA) --layout wide --preview ../preview

preview:
	$(PYTHON) ../tools/make_preview.py

clean:
	rm -rf build out

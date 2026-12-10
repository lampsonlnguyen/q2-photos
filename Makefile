Q2_CC ?= clang
Q2_LD ?= ld.lld
SYSROOT ?= $(HOME)/.cache/q2/sysroot
CARD = dist/.photos
Q2_FLAGS = --target=mipsel-linux-gnu --sysroot=$(SYSROOT) -nostdinc -isystem $(shell $(Q2_CC) -print-resource-dir)/include -isystem $(SYSROOT)/usr/include/mipsel-linux-gnu -isystem $(SYSROOT)/usr/include -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -Oz -std=gnu11 -Wall -Wextra
Q2_LINK = -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv --build-id=none -s
LIBS = $(SYSROOT)/lib/libc.so.6 $(SYSROOT)/lib/libgcc_s.so.1 $(SYSROOT)/lib/ld-linux-mipsn8.so.1
all: dist/q2-photos.zip dist/qphotos-testing.zip
build/font-generated.h: tools/font.py
	python3 tools/font.py
build/q2-faces.h: tools/q2_faces.py
	python3 tools/q2_faces.py
build/photos.o: build/font-generated.h build/q2-faces.h src/metadata.h src/qoi.h src/look.h src/chrome.h src/present.h src/flow-thumb.h src/gif-timing.h src/native-pages.h
build/photos-standalone.o: src/photos.c build/font-generated.h build/q2-faces.h src/metadata.h src/qoi.h src/look.h src/chrome.h src/present.h src/flow-thumb.h src/gif-timing.h src/native-pages.h
	mkdir -p build
	$(Q2_CC) $(Q2_FLAGS) -DQPHOTOS_STANDALONE -Ibuild -c $< -o $@
build/q2-qphotos: build/photos-standalone.o build/crt-q2.o
	$(Q2_LD) $(Q2_LINK) -o $@ $^ $(LIBS)
dist/qphotos-testing.zip: dist/q2-photos.zip build/q2-qphotos tools/package-standalone.py
	python3 tools/package-standalone.py
standalone: dist/qphotos-testing.zip
build/%.o: src/%.c
	mkdir -p build
	$(Q2_CC) $(Q2_FLAGS) -Ibuild -c $< -o $@
$(CARD)/q2-photos: build/photos.o build/crt-q2.o
	mkdir -p $(CARD)
	$(Q2_LD) $(Q2_LINK) -o $@ $^ $(LIBS)
$(CARD)/run: run
	mkdir -p $(CARD)
	cp $< $@
	chmod 755 $@
$(CARD)/q2app: q2app
	mkdir -p $(CARD)
	cp $< $@
$(CARD)/art.stamp: tools/icons.py
	python3 tools/icons.py
	touch $@
$(CARD)/FONT-LICENSE: build/q2-faces.h
	mkdir -p $(CARD)
	cp /usr/share/doc/fonts-dejavu-core/copyright $@
	cp build/q2-faces/GUST-FONT-LICENSE.txt $(CARD)/
	cp build/q2-faces/LIBERATION-LICENSE.txt $(CARD)/
$(CARD)/LICENSE: LICENSE
	mkdir -p $(CARD)
	cp $< $@
$(CARD)/webp-decode: src/webp-decode.c tools/build-webp-q2.sh src/crt-q2.c src/metadata.h
	SYSROOT="$(SYSROOT)" bash tools/build-webp-q2.sh
$(CARD)/heif-first: src/heif-first.c src/crt-heic.c src/heic-compat.c tools/build-heic-q2.sh
	Q2_SYSROOT="$(SYSROOT)" bash tools/build-heic-q2.sh
dist/q2-photos.zip: $(CARD)/q2-photos $(CARD)/q2app $(CARD)/run $(CARD)/art.stamp $(CARD)/LICENSE $(CARD)/FONT-LICENSE $(CARD)/webp-decode $(CARD)/heif-first
	cd dist && rm -f q2-photos.zip && zip -q q2-photos.zip .photos/q2-photos .photos/q2app .photos/run .photos/icon.png .photos/icon-40.png .photos/pane.png .photos/LICENSE .photos/FONT-LICENSE .photos/GUST-FONT-LICENSE.txt .photos/LIBERATION-LICENSE.txt .photos/webp-decode .photos/LICENSE-webp .photos/PATENTS-webp .photos/heif-first .photos/LICENSE-libheif .photos/LICENSE-libde265
build/photos-host: src/photos.c src/qoi.h src/metadata.h src/look.h src/chrome.h src/present.h src/flow-thumb.h src/gif-timing.h src/native-pages.h build/font-generated.h build/q2-faces.h
	mkdir -p build
	$(CC) -Ibuild -DHOST -O2 -std=gnu11 -Wall -Wextra -o $@ $<
build/heif-first-host: src/heif-first.c
	mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $< $$(pkg-config --cflags --libs libheif)
heif-q2: $(CARD)/heif-first
build/ui-test: tests/ui.c src/photos.c src/qoi.h src/metadata.h src/look.h src/chrome.h src/present.h src/flow-thumb.h src/gif-timing.h src/native-pages.h build/font-generated.h build/q2-faces.h
	mkdir -p build
	$(CC) -Ibuild -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -o $@ $<
build/webp-decode-host: src/webp-decode.c src/metadata.h
	mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $< -lwebpdemux -lwebp
build/render-test: tests/render.c src/photos.c src/qoi.h src/metadata.h src/look.h src/chrome.h src/present.h src/flow-thumb.h src/gif-timing.h src/native-pages.h build/font-generated.h build/q2-faces.h
	mkdir -p build
	$(CC) -Ibuild -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -o $@ $<
render-check: build/render-test
	mkdir -p build/rendered
	./build/render-test build/rendered
	python3 -c 'from PIL import Image; from pathlib import Path; [(Image.open(p).save(p.with_suffix(".png")), p.unlink()) for p in Path("build/rendered").glob("*.ppm")]'
build/present-test: tests/present.c src/present.h
	mkdir -p build
	$(CC) -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -o $@ $<
check: build/photos-host build/ui-test build/webp-decode-host build/present-test
	./build/present-test
	./build/ui-test
	python3 tests/native.py
	python3 tests/smoke.py
	python3 tests/cache_raw.py
	python3 tests/animation.py
	python3 tests/metadata.py
	python3 tests/qoi.py
clean:
	rm -rf build dist
.PHONY: all check clean heif-q2 standalone

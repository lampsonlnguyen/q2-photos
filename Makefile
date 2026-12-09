Q2_CC ?= clang
Q2_LD ?= ld.lld
SYSROOT ?= $(HOME)/.cache/q2/sysroot
CARD = dist/.qphotos
Q2_FLAGS = --target=mipsel-linux-gnu --sysroot=$(SYSROOT) -isystem $(SYSROOT)/usr/include/mipsel-linux-gnu -march=mips32r2 -mabi=32 -mfp64 -mnan=2008 -mabs=2008 -Oz -std=gnu11 -Wall -Wextra
Q2_LINK = -m elf32ltsmip -e __start --dynamic-linker /lib/ld-linux-mipsn8.so.1 --image-base=0x400000 -z noexecstack --hash-style=sysv --build-id=none -s
LIBS = $(SYSROOT)/lib/libc.so.6 $(SYSROOT)/lib/libgcc_s.so.1 $(SYSROOT)/lib/ld-linux-mipsn8.so.1
all: dist/q2-photos.zip
build/font-generated.h: tools/font.py
	python3 tools/font.py
build/photos.o: build/font-generated.h src/metadata.h
build/%.o: src/%.c
	mkdir -p build
	$(Q2_CC) $(Q2_FLAGS) -Ibuild -c $< -o $@
$(CARD)/q2-qphotos: build/photos.o build/crt-q2.o
	mkdir -p $(CARD)
	$(Q2_LD) $(Q2_LINK) -o $@ $^ $(LIBS)
$(CARD)/q2app: q2app
	mkdir -p $(CARD)
	cp $< $@
$(CARD)/art.stamp: tools/icons.py
	python3 tools/icons.py
	touch $@
$(CARD)/FONT-LICENSE:
	mkdir -p $(CARD)
	cp /usr/share/doc/fonts-dejavu-core/copyright $@
$(CARD)/LICENSE: LICENSE
	mkdir -p $(CARD)
	cp $< $@
$(CARD)/webp-decode: src/webp-decode.c tools/build-webp-q2.sh src/crt-q2.c src/metadata.h
	SYSROOT="$(SYSROOT)" bash tools/build-webp-q2.sh
dist/q2-photos.zip: $(CARD)/q2-qphotos $(CARD)/q2app $(CARD)/art.stamp $(CARD)/LICENSE $(CARD)/FONT-LICENSE $(CARD)/webp-decode
	cd dist && rm -f q2-photos.zip && zip -q q2-photos.zip .qphotos/q2-qphotos .qphotos/q2app .qphotos/icon.png .qphotos/icon-40.png .qphotos/pane.png .qphotos/LICENSE .qphotos/FONT-LICENSE .qphotos/webp-decode .qphotos/LICENSE-webp .qphotos/PATENTS-webp
build/photos-host: src/photos.c src/metadata.h build/font-generated.h
	mkdir -p build
	$(CC) -Ibuild -DHOST -O2 -std=gnu11 -Wall -Wextra -o $@ $<
build/heif-first-host: src/heif-first.c
	mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $< $$(pkg-config --cflags --libs libheif)
# Optional Q2 helper: point these at a compatible MIPS NaN2008 libheif and dependencies.
build/heif-first.o: src/heif-first.c
	mkdir -p build
	$(Q2_CC) $(HEIF_CFLAGS) -c $< -o $@
heif-q2: build/heif-first.o build/crt-q2.o
	mkdir -p $(CARD)
	$(Q2_LD) $(Q2_LINK) -o $(CARD)/heif-first $^ $(HEIF_LIBS) $(LIBS)
build/ui-test: tests/ui.c src/photos.c src/metadata.h build/font-generated.h
	mkdir -p build
	$(CC) -Ibuild -O1 -g -std=gnu11 -Wall -Wextra -fsanitize=address,undefined -o $@ $<
build/webp-decode-host: src/webp-decode.c src/metadata.h
	mkdir -p build
	$(CC) -O2 -Wall -Wextra -o $@ $< -lwebpdemux -lwebp
check: build/photos-host build/ui-test build/webp-decode-host
	./build/ui-test
	python3 tests/smoke.py
	python3 tests/cache_raw.py
	python3 tests/animation.py
	python3 tests/metadata.py
clean:
	rm -rf build dist
.PHONY: all check clean heif-q2

# MX Bike for the Amiga
#
#   make            build build/MXBike (needs m68k-amigaos-gcc, see README)
#   make docker     the same, inside the amigadev/crosstools Docker image
#   make test       physics tests on this computer (any C compiler)
#   make preview    render a frame on this computer to build/preview.ppm
#   make adf        build build/MXBike.adf (needs xdftool: pip install amitools)

# Physics substeps per 1/120 s tick. 8 is what the Win/Mac versions use;
# 4 halves the physics cost and rides almost the same (see make test).
SUBSTEPS ?= 8

CC       = m68k-amigaos-gcc
CFLAGS   = -O2 -m68040 -mhard-float -fno-math-errno -fomit-frame-pointer -noixemul -Wall -Wno-pointer-sign \
           -DSUBSTEPS=$(SUBSTEPS)
LDFLAGS  = -noixemul -s
HOSTCC  ?= cc

SRC  = src/amiga_main.c src/game.c src/render.c src/hud.c src/physics.c src/track.c \
       src/c2p.c src/engine_data.c
CORE = src/game.c src/render.c src/hud.c src/physics.c src/track.c

DOCKER_IMAGE = amigadev/crosstools:m68k-amigaos

all: build/MXBike

build/MXBike: $(SRC) src/*.h Makefile
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDFLAGS)

docker:
	docker run --rm -v "$(CURDIR)":/work -w /work $(DOCKER_IMAGE) make build/MXBike SUBSTEPS=$(SUBSTEPS)

test: build/host_test
	build/host_test data/tracks/*.json

build/host_test: tests/host_test.c src/physics.c src/track.c src/*.h
	@mkdir -p build
	$(HOSTCC) -O2 -Wall -o $@ tests/host_test.c src/physics.c src/track.c -lm

preview: build/render_preview
	build/render_preview data/tracks/01_meadow_loop.json build/preview.ppm 14

build/render_preview: tests/render_preview.c $(CORE) src/*.h
	@mkdir -p build
	$(HOSTCC) -O2 -Wall -o $@ tests/render_preview.c $(CORE) -lm

# A Workbench disk with the program, its icon and the track. It also boots
# straight into the game on an Amiga with no hard drive.
adf: build/MXBike
	rm -f build/MXBike.adf
	xdftool build/MXBike.adf format "MX Bike" ffs
	xdftool build/MXBike.adf boot install
	xdftool build/MXBike.adf write build/MXBike MXBike
	xdftool build/MXBike.adf write dist/MXBike.info MXBike.info
	xdftool build/MXBike.adf write dist/Disk.info Disk.info
	xdftool build/MXBike.adf makedir tracks
	xdftool build/MXBike.adf write data/tracks/01_meadow_loop.json tracks/01_meadow_loop.json
	xdftool build/MXBike.adf makedir s
	xdftool build/MXBike.adf write dist/startup-sequence s/startup-sequence
	xdftool build/MXBike.adf list

clean:
	rm -rf build

.PHONY: all docker test preview adf clean

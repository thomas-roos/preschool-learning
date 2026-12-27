# make, make run, make check, make install. Give prefix= to make and to make install.
prefix ?= /usr/local
bindir ?= $(prefix)/bin
datadir ?= $(prefix)/share
PKG_CONFIG ?= pkg-config
FONT ?= /usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf
CFLAGS ?= -O2 -g
PKGS = sdl2 SDL2_image SDL2_mixer SDL2_ttf

preschool: src/preschool.c Makefile
	$(CC) -std=gnu11 -Wall -Wextra $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< \
		-DDATADIR='"$(datadir)/preschool"' -DFONT='"$(FONT)"' \
		$$($(PKG_CONFIG) --cflags --libs $(PKGS)) -lm

# In a window, with the content of this folder
run: preschool
	./preschool -d data -w

check: preschool
	./preschool -d data -t

install: preschool
	install -Dm 0755 preschool $(DESTDIR)$(bindir)/preschool
	for d in art fx img paint de/audio en/audio; do install -d $(DESTDIR)$(datadir)/preschool/$$d || exit 1; done
	install -m 0644 data/art/*.svg $(DESTDIR)$(datadir)/preschool/art/
	install -m 0644 data/dots.txt data/paint.txt $(DESTDIR)$(datadir)/preschool/
	install -m 0644 data/paint/*.png $(DESTDIR)$(datadir)/preschool/paint/
	install -m 0644 data/fx/*.ogg $(DESTDIR)$(datadir)/preschool/fx/
	for l in de en; do \
		install -m 0644 data/$$l/items.txt $(DESTDIR)$(datadir)/preschool/$$l/ && \
		install -m 0644 data/$$l/audio/*.ogg $(DESTDIR)$(datadir)/preschool/$$l/audio/ || exit 1; \
	done
	install -m 0644 data/img/*.png $(DESTDIR)$(datadir)/preschool/img/

clean:
	rm -f preschool

CHECK_FLAGS = -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined
# The same with checks for memory errors
check-memory:
	$(MAKE) -B CFLAGS="$(CHECK_FLAGS)" preschool
	ASAN_OPTIONS=detect_leaks=0 ./preschool -d data -t; status=$$?; rm -f preschool; exit $$status

.PHONY: run check check-memory install clean

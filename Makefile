# make, make run, make check, make install. Give prefix= to make and to make install.
prefix ?= /usr/local
bindir ?= $(prefix)/bin
datadir ?= $(prefix)/share
PKG_CONFIG ?= pkg-config
FONT ?= /usr/share/fonts/liberation-sans-fonts/LiberationSans-Bold.ttf
CFLAGS ?= -O2 -g
PKGS = sdl2 SDL2_image SDL2_mixer SDL2_ttf

vorschule: src/vorschule.c Makefile
	$(CC) -std=gnu11 -Wall -Wextra $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< \
		-DDATADIR='"$(datadir)/vorschule"' -DFONT='"$(FONT)"' \
		$$($(PKG_CONFIG) --cflags --libs $(PKGS)) -lm

# In a window, with the content of this folder
run: vorschule
	./vorschule -d data -w

check: vorschule
	./vorschule -d data -t

install: vorschule
	install -Dm 0755 vorschule $(DESTDIR)$(bindir)/vorschule
	for d in art fx img de/audio en/audio; do install -d $(DESTDIR)$(datadir)/vorschule/$$d || exit 1; done
	install -m 0644 data/art/*.svg $(DESTDIR)$(datadir)/vorschule/art/
	install -m 0644 data/fx/*.ogg $(DESTDIR)$(datadir)/vorschule/fx/
	for l in de en; do \
		install -m 0644 data/$$l/items.txt $(DESTDIR)$(datadir)/vorschule/$$l/ && \
		install -m 0644 data/$$l/audio/*.ogg $(DESTDIR)$(datadir)/vorschule/$$l/audio/ || exit 1; \
	done
	install -m 0644 data/img/*.png $(DESTDIR)$(datadir)/vorschule/img/

clean:
	rm -f vorschule

CHECK_FLAGS = -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined
# The same with checks for memory errors
check-memory:
	$(MAKE) -B CFLAGS="$(CHECK_FLAGS)" vorschule
	ASAN_OPTIONS=detect_leaks=0 ./vorschule -d data -t; status=$$?; rm -f vorschule; exit $$status

.PHONY: run check check-memory install clean

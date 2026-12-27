// SPDX-License-Identifier: MIT
/*
 * Learning missions for children before school who cannot read yet.
 *
 * Everything is spoken and works with the mouse alone. The pictures are in DATADIR (img,
 * art), the things and their texts in a folder for each language (de/items.txt, de/audio). It only draws when something changes, so it
 * runs without a 3D driver on an old PC.
 */
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "SDL.h"
#include "SDL_image.h"
#include "SDL_mixer.h"
#include "SDL_ttf.h"

#ifndef DATADIR
#define DATADIR "/usr/share/preschool"
#endif
#ifndef FONT
#define FONT "/usr/share/fonts/ttf/LiberationSans-Bold.ttf"
#endif

#define MAX_ITEMS 128
#define MAX_CARDS 4
#define MAX_ROW 8
#define MAX_SPEECH 12
#define MAX_TEXTURES 256
#define TASKS 5			/* per mission */
#define PATH_POINTS 100
#define SILENT_MS 700		/* length of a text without a sound card */
#define HOVER_MS 300
#define NEXT_MS 900		/* at least this long until the next task */

enum kind { COUNT, MORE, PATTERN, ODD, SHADOW, RHYME, SOUND, SYLLABLE, TRACE, KINDS };
static const char *const kind_name[KINDS] = {
	"count", "more", "pattern", "odd", "shadow", "rhyme", "sound", "syllable", "trace",
};

enum scene { MENU, TASK, DONE };

struct item {
	char name[32], sound[8], rhyme[16], group[16];
	int syllables;
	bool countable;
};

/* A card to choose: a picture, a picture several times, or a number */
struct card {
	int item;		/* -1: a number */
	int count;
	bool wrong;		/* was chosen and is not right */
	SDL_Rect at;
};

struct task {
	enum kind kind;
	char prompt[64];
	int target;		/* the item in question, or -1 */
	int amount;		/* COUNT: how many */
	int row[MAX_ROW], nrow;	/* PATTERN: the row so far */
	struct card card[MAX_CARDS];
	int ncards, right;
	SDL_FPoint path[PATH_POINTS];	/* TRACE: from 0 to 1 */
	int reached;
};

static struct item items[MAX_ITEMS];
static int nitems;

static const char *const languages[] = {"de", "en"};
#define LANGUAGES ((int)SDL_arraysize(languages))
static int language;

static SDL_Renderer *ren;
static TTF_Font *font;
static int width, height;
static const char *datadir = DATADIR;

static enum scene scene;
static struct task task;
static int task_nr;		/* 0 to TASKS - 1 */
static bool bones[TASKS];	/* right at the first try */
static bool solved, mistake;
static bool used[MAX_ITEMS];	/* targets of this mission */
static int points;
static char *own_dir;		/* for the points and the language */
static Uint32 now, solved_at, scene_at;
static int mouse_x, mouse_y;
static bool dirty = true, quit;

/* Speech: texts wait in a queue. Each can highlight a card while it is spoken. */
static struct { char clip[64]; int card; } speech[MAX_SPEECH];
static int nspeech;
static bool speaking, audio;
static Uint32 speech_at;
static Mix_Chunk *speech_chunk, *effect_chunk;
static int hover = -1, hover_said = -1;
static Uint32 hover_at;

/* ---- content ---- */

static int read_items(void)
{
	char path[512], line[256];
	int nr = 0, errors = 0;
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s/items.txt", datadir, languages[language]);
	f = fopen(path, "r");
	if (!f) {
		perror(path);
		return 1;
	}
	nitems = 0;
	while (fgets(line, sizeof(line), f)) {
		struct item *it = &items[nitems];
		char plural[32];

		nr++;
		if (line[0] == '#' || line[0] == '\n')
			continue;
		if (nitems == MAX_ITEMS ||
		    sscanf(line, "%31[^|]|%*[^|]|%*[^|]|%d|%7[^|]|%15[^|]|%15[^|]|%31[^\n]", it->name,
			   &it->syllables, it->sound, it->rhyme, it->group, plural) != 6 ||
		    it->syllables < 1 || it->syllables > 4) {
			fprintf(stderr, "%s:%d: not valid\n", path, nr);
			errors++;
			continue;
		}
		it->countable = strcmp(plural, "-") != 0;
		nitems++;
	}
	fclose(f);
	return errors;
}

static bool find_language(const char *name)
{
	for (int i = 0; i < LANGUAGES; i++) {
		if (!strncmp(name, languages[i], 2)) {
			language = i;
			return true;
		}
	}
	return false;
}

/* One word from a file of our own */
static bool load(const char *name, char word[16])
{
	char path[512];
	bool ok;
	FILE *f;

	if (!own_dir)
		return false;
	snprintf(path, sizeof(path), "%s%s", own_dir, name);
	f = fopen(path, "r");
	if (!f)
		return false;
	ok = fscanf(f, "%15s", word) == 1;
	fclose(f);
	return ok;
}

/* The USB stick can be pulled out at any time: never leave half a file */
static void save(const char *name, const char *word)
{
	char path[512], tmp[520];
	FILE *f;
	bool ok;

	if (!own_dir)
		return;
	snprintf(path, sizeof(path), "%s%s", own_dir, name);
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	f = fopen(tmp, "w");
	if (!f) {
		perror(tmp);
		return;
	}
	ok = fprintf(f, "%s\n", word) > 0 && fflush(f) == 0 && fsync(fileno(f)) == 0;
	ok = fclose(f) == 0 && ok;
	if (!ok || rename(tmp, path) != 0)
		perror(path);
}

static void save_points(void)
{
	char word[16];

	snprintf(word, sizeof(word), "%d", points);
	save("points", word);
}

/* ---- sound ---- */

static Mix_Chunk *load_clip(const char *name)
{
	char path[512];
	Mix_Chunk *c;

	snprintf(path, sizeof(path), "%s/%s.ogg", datadir, name);
	c = Mix_LoadWAV(path);
	if (!c)
		fprintf(stderr, "%s: %s\n", path, Mix_GetError());
	return c;
}

static void effect(const char *name)
{
	if (!audio)
		return;
	Mix_HaltChannel(1);
	Mix_FreeChunk(effect_chunk);
	effect_chunk = load_clip(name);
	if (effect_chunk)
		Mix_PlayChannel(1, effect_chunk, 0);
}

static void be_quiet(void)
{
	if (audio)
		Mix_HaltChannel(0);
	nspeech = 0;
	speaking = false;
	dirty = true;
}

static void say_card(int card, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void say_card(int card, const char *format, ...)
{
	va_list ap;

	if (nspeech == MAX_SPEECH)
		return;
	va_start(ap, format);
	vsnprintf(speech[nspeech].clip, sizeof(speech[0].clip), format, ap);
	va_end(ap);
	speech[nspeech++].card = card;
}
#define say(...) say_card(-1, __VA_ARGS__)

/* Starts the next text when the last one has ended */
static void run_speech(void)
{
	if (speaking) {
		if (speech_chunk ? Mix_Playing(0) : now - speech_at < SILENT_MS)
			return;
		speaking = false;
		memmove(speech, speech + 1, --nspeech * sizeof(speech[0]));
		dirty = true;
	}
	if (!nspeech)
		return;
	if (audio) {
		char name[80];

		snprintf(name, sizeof(name), "%s/audio/%s", languages[language], speech[0].clip);
		Mix_FreeChunk(speech_chunk);
		speech_chunk = load_clip(name);
		if (speech_chunk && Mix_PlayChannel(0, speech_chunk, 0) < 0) {
			Mix_FreeChunk(speech_chunk);
			speech_chunk = NULL;
		}
	}
	speaking = true;
	speech_at = now;
	dirty = true;
}

/* ---- tasks ---- */

static int below(int n)
{
	return rand() % n;
}

typedef bool (*fits)(int item, int target);

static bool any(int i, int t) { return i != t; }
static bool countable(int i, int t) { (void)t; return items[i].countable; }
static bool same_group(int i, int t) { return i != t && !strcmp(items[i].group, items[t].group); }
static bool has_group(int i, int t) { (void)t; return items[i].group[0] != '-'; }
static bool same_sound(int i, int t) { return i != t && !strcmp(items[i].sound, items[t].sound); }
static bool other_sound(int i, int t) { return strcmp(items[i].sound, items[t].sound) != 0; }
static bool has_rhyme(int i, int t) { (void)t; return items[i].rhyme[0] != '-'; }
static bool same_rhyme(int i, int t) { return i != t && !strcmp(items[i].rhyme, items[t].rhyme); }
static bool other_rhyme(int i, int t) { return strcmp(items[i].rhyme, items[t].rhyme) != 0; }
static bool other_group(int i, int t) { return has_group(i, t) && strcmp(items[i].group, items[t].group) != 0; }

static bool has_partner(int i, int t)
{
	(void)t;
	for (int j = 0; j < nitems; j++)
		if (same_sound(j, i))
			return true;
	return false;
}

/* A random item that fits and is not on a card yet, or -1 */
static int pick(fits fit, int target)
{
	int found = -1, n = 0;

	for (int i = 0; i < nitems; i++) {
		bool taken = false;

		for (int c = 0; c < task.ncards; c++)
			taken |= task.card[c].item == i;
		if (!taken && fit(i, target) && below(++n) == 0)
			found = i;
	}
	return found;
}

/* A new item to ask for, not twice in one mission */
static int pick_target(fits fit)
{
	int found = -1, n = 0;

	for (int i = 0; i < nitems; i++)
		if (!used[i] && fit(i, -1) && below(++n) == 0)
			found = i;
	if (found >= 0)
		used[found] = true;
	return found;
}

static void add_card(int item, int count)
{
	if (task.ncards < MAX_CARDS)
		task.card[task.ncards++] = (struct card){.item = item, .count = count};
}

static void swap_cards(int a, int b)
{
	struct card c = task.card[a];

	task.card[a] = task.card[b];
	task.card[b] = c;
}

/* The first card is the right one until here */
static void shuffle_cards(void)
{
	task.right = 0;
	for (int i = task.ncards - 1; i > 0; i--) {
		int j = below(i + 1);

		swap_cards(i, j);
		if (task.right == j)
			task.right = i;
		else if (task.right == i)
			task.right = j;
	}
}

/* Two or three numbers next to the right one, in order */
static void number_cards(int right, int lowest, int highest, int n)
{
	int first = right - below(n);

	if (first > highest - n + 1)
		first = highest - n + 1;
	if (first < lowest)
		first = lowest;
	for (int i = 0; i < n; i++)
		add_card(-1, first + i);
	task.right = right - first;
}

static void make_path(void)
{
	int shape = task_nr;

	for (int i = 0; i < PATH_POINTS; i++) {
		float t = (float)i / (PATH_POINTS - 1), a, x = t, y = 0.5f;

		switch (shape) {
		case 0:			/* one hill */
			y = 0.9f - 0.8f * sinf(t * (float)M_PI);
			break;
		case 1:			/* waves */
			y = 0.5f - 0.4f * sinf(t * 4 * (float)M_PI);
			break;
		case 2:			/* zigzag */
			a = t * 4;
			y = 0.1f + 0.8f * fabsf(1 - fmodf(a, 2));
			break;
		case 3:			/* arches */
			y = 0.85f - 0.7f * fabsf(sinf(t * 3 * (float)M_PI));
			break;
		default:		/* a snail shell */
			a = (1 - sqrtf(1 - 0.9f * t)) / (1 - sqrtf(0.1f));	/* even steps */
			x = 0.5f + (0.5f - 0.4f * a) * cosf(a * 5 * (float)M_PI) * 0.6f;
			y = 0.5f + (0.5f - 0.4f * a) * sinf(a * 5 * (float)M_PI);
			break;
		}
		task.path[i] = (SDL_FPoint){x, y};
	}
}

static void introduce(void)
{
	be_quiet();
	say("%s", task.prompt);
	/* Without the names the child cannot know that the can is a "Dose" */
	if (task.kind == RHYME || task.kind == SOUND)
		for (int i = 0; i < task.ncards; i++)
			say_card(i, "word-%s", items[task.card[i].item].name);
}

static void new_task(enum kind kind)
{
	int t = -1, a, b, highest;

	task = (struct task){.kind = kind, .target = -1};
	solved = mistake = false;
	hover = hover_said = -1;
	snprintf(task.prompt, sizeof(task.prompt), "%s", kind_name[kind]);

	switch (kind) {
	case COUNT:
		t = pick_target(countable);
		highest = task_nr < 2 ? 5 : 10;
		task.amount = 2 + (task_nr < 2 ? 0 : 2) + below(highest - (task_nr < 2 ? 1 : 3));
		number_cards(task.amount, 1, 10, 3);
		snprintf(task.prompt, sizeof(task.prompt), "count-%s", items[t].name);
		break;
	case MORE:
		t = pick_target(countable);
		/* The difference gets smaller */
		a = 1 + below(4);
		b = a + (task_nr < 2 ? 3 : 1) + below(2);
		if (below(2)) {
			add_card(t, b);
			add_card(t, a);
		} else {
			snprintf(task.prompt, sizeof(task.prompt), "less");
			add_card(t, a);
			add_card(t, b);
		}
		t = -1;
		shuffle_cards();
		break;
	case PATTERN: {
		static const char *const form[] = {"AB", "AB", "AAB", "ABB", "ABC"};
		const char *f = form[task_nr];
		int len = strlen(f), thing[3];

		for (int i = 0; i < 3; i++) {
			thing[i] = pick(any, -1);
			add_card(thing[i], 1);
		}
		task.nrow = 2 * len + below(MAX_ROW - 2 * len);
		for (int i = 0; i < task.nrow; i++)
			task.row[i] = thing[f[i % len] - 'A'];
		swap_cards(0, f[task.nrow % len] - 'A');
		shuffle_cards();
		break;
	}
	case ODD:
		a = pick_target(has_group);
		add_card(pick(other_group, a), 1);
		add_card(a, 1);
		add_card(pick(same_group, a), 1);
		add_card(pick(same_group, a), 1);
		shuffle_cards();
		break;
	case SHADOW:
		t = pick_target(any);
		add_card(t, 1);
		while (task.ncards < (task_nr < 2 ? 3 : 4))
			add_card(pick(any, t), 1);
		shuffle_cards();
		break;
	case RHYME:
		t = pick_target(has_rhyme);
		snprintf(task.prompt, sizeof(task.prompt), "rhyme-%s", items[t].name);
		add_card(pick(same_rhyme, t), 1);
		while (task.ncards < 3)
			add_card(pick(other_rhyme, t), 1);
		shuffle_cards();
		break;
	case SOUND:
		t = pick_target(has_partner);
		snprintf(task.prompt, sizeof(task.prompt), "sound-%s", items[t].name);
		add_card(pick(same_sound, t), 1);
		while (task.ncards < 3)
			add_card(pick(other_sound, t), 1);
		shuffle_cards();
		break;
	case SYLLABLE:
		t = pick_target(any);
		snprintf(task.prompt, sizeof(task.prompt), "syllable-%s", items[t].name);
		number_cards(items[t].syllables, 1, 4, 4);
		break;
	case TRACE:
		make_path();
		break;
	case KINDS:
		break;
	}
	task.target = t;
	introduce();
}

static void go(enum scene next)
{
	scene = next;
	scene_at = now;
	hover = hover_said = -1;
	be_quiet();
}

static void show_menu(void)
{
	go(MENU);
	say("hello");
}

static void start_mission(enum kind kind)
{
	memset(bones, 0, sizeof(bones));
	memset(used, 0, sizeof(used));
	task_nr = 0;
	go(TASK);
	new_task(kind);
}

static void solve(void)
{
	be_quiet();
	effect("fx/right");
	solved = true;
	solved_at = now;
	bones[task_nr] = !mistake;
	if (!mistake) {
		points++;
		save_points();
	}
	if (task.kind == COUNT || task.kind == SYLLABLE)
		say_card(task.right, "num-%d", task.card[task.right].count);
	if (task.kind == RHYME || task.kind == SOUND) {
		say("word-%s", items[task.target].name);
		say_card(task.right, "word-%s", items[task.card[task.right].item].name);
	}
	say("right-%d", 1 + below(5));
}

static void choose(int c)
{
	if (solved || task.card[c].wrong)
		return;
	if (c == task.right) {
		solve();
		return;
	}
	be_quiet();
	effect("fx/wrong");
	task.card[c].wrong = true;
	mistake = true;
	say("wrong-%d", 1 + below(3));
}

static void next_task(void)
{
	int all = 0;

	if (++task_nr < TASKS) {
		new_task(task.kind);
		return;
	}
	go(DONE);
	effect("fx/done");
	for (int i = 0; i < TASKS; i++)
		all += bones[i];
	say(all == TASKS ? "done-all" : "done");
}

/* ---- places on the screen ---- */

static int unit(float percent)
{
	return (int)(percent * height / 100);
}

static SDL_Rect left_button(void)
{
	return (SDL_Rect){unit(2), unit(2), unit(12), unit(12)};
}

static SDL_Rect right_button(void)
{
	return (SDL_Rect){width - unit(14), unit(2), unit(12), unit(12)};
}

/* The flag of the other language */
static SDL_Rect flag_button(void)
{
	return (SDL_Rect){width - unit(28), unit(2), unit(12), unit(12)};
}

static SDL_Rect tile(int k)
{
	int gap = unit(2.5f), w = (width - unit(16) - 2 * gap) / 3, h = unit(25.5f);

	return (SDL_Rect){unit(8) + k % 3 * (w + gap), unit(16) + k / 3 * (h + gap), w, h};
}

/* The question is on top, the cards are below it. The dog has the left side. */
static SDL_Rect question(void)
{
	int x = unit(30);

	return (SDL_Rect){x, unit(17), width - x - unit(4), unit(task.kind == TRACE ? 78 : 36)};
}

static void place_cards(void)
{
	SDL_Rect q = question();
	bool only_cards = task.kind == ODD || task.kind == MORE;
	int columns = task.kind == ODD ? 2 : task.ncards, gap = unit(3), rows, w, h, y;

	if (!task.ncards)
		return;
	rows = (task.ncards + columns - 1) / columns;
	y = only_cards ? q.y : q.y + q.h + gap;
	w = (q.w - (columns - 1) * gap) / columns;
	h = (unit(96) - y - (rows - 1) * gap) / rows;
	for (int i = 0; i < task.ncards; i++)
		task.card[i].at = (SDL_Rect){q.x + i % columns * (w + gap), y + i / columns * (h + gap), w, h};
}

static SDL_Point path_point(int i)
{
	SDL_Rect q = question();
	int edge = unit(9);

	return (SDL_Point){q.x + edge + (int)(task.path[i].x * (q.w - 2 * edge)),
			   q.y + edge + (int)(task.path[i].y * (q.h - 2 * edge))};
}

/* ---- drawing ---- */

static SDL_Texture *texture(const char *name)
{
	static struct { char name[64]; int size; SDL_Texture *t; } cache[MAX_TEXTURES];
	char path[512];
	int i, size = strcmp(name, "art/background.svg") ? 0 : width;
	SDL_Surface *s;

	for (i = 0; i < MAX_TEXTURES && cache[i].name[0]; i++)
		if (!strcmp(cache[i].name, name) && cache[i].size == size)
			return cache[i].t;
	if (i == MAX_TEXTURES)
		return NULL;
	snprintf(path, sizeof(path), "%s/%s", datadir, name);
	if (size) {
		SDL_RWops *rw = SDL_RWFromFile(path, "rb");
		/* Wide enough for the screen, the lower part is cut off */
		s = rw ? IMG_LoadSizedSVG_RW(rw, width, 0) : NULL;
		if (rw)
			SDL_RWclose(rw);
	} else {
		s = IMG_Load(path);
	}
	if (!s)
		fprintf(stderr, "%s: %s\n", path, IMG_GetError());
	snprintf(cache[i].name, sizeof(cache[i].name), "%s", name);
	cache[i].size = size;
	cache[i].t = s ? SDL_CreateTextureFromSurface(ren, s) : NULL;
	SDL_FreeSurface(s);
	return cache[i].t;
}

/* Draws a picture as large as it fits, in the middle */
static void draw(const char *name, SDL_Rect in)
{
	int size = SDL_min(in.w, in.h);
	SDL_Rect to = {in.x + (in.w - size) / 2, in.y + (in.h - size) / 2, size, size};

	SDL_RenderCopy(ren, texture(name), NULL, &to);
}

static void draw_item(int item, SDL_Rect in, bool shadow)
{
	char name[64];
	SDL_Texture *t;

	snprintf(name, sizeof(name), "img/%s.png", items[item].name);
	t = texture(name);
	if (shadow)
		SDL_SetTextureColorMod(t, 30, 34, 60);
	draw(name, in);
	if (shadow)
		SDL_SetTextureColorMod(t, 255, 255, 255);
}

static void disc(int x, int y, int r, SDL_Color c)
{
	SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
	for (int dy = -r; dy <= r; dy++) {
		int dx = (int)sqrtf((float)(r * r - dy * dy));

		SDL_RenderDrawLine(ren, x - dx, y + dy, x + dx, y + dy);
	}
}

static void box(SDL_Rect r, SDL_Color c)
{
	int e = unit(2.5f);
	SDL_Rect wide = {r.x, r.y + e, r.w, r.h - 2 * e}, high = {r.x + e, r.y, r.w - 2 * e, r.h};

	SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, 255);
	SDL_RenderFillRect(ren, &wide);
	SDL_RenderFillRect(ren, &high);
	disc(r.x + e, r.y + e, e, c);
	disc(r.x + r.w - e - 1, r.y + e, e, c);
	disc(r.x + e, r.y + r.h - e - 1, e, c);
	disc(r.x + r.w - e - 1, r.y + r.h - e - 1, e, c);
}

static void framed(SDL_Rect r, SDL_Color frame, SDL_Color inside)
{
	int e = unit(1.2f);

	box(r, frame);
	box((SDL_Rect){r.x + e, r.y + e, r.w - 2 * e, r.h - 2 * e}, inside);
}

static SDL_Rect inner(SDL_Rect r, int edge)
{
	return (SDL_Rect){r.x + edge, r.y + edge, r.w - 2 * edge, r.h - 2 * edge};
}

/* A number, as large as the height of the place. Returns its width. */
static int draw_number(int n, SDL_Rect in, SDL_Color c, bool centre)
{
	char text[16];
	SDL_Surface *s;
	SDL_Texture *t;
	SDL_Rect to;

	snprintf(text, sizeof(text), "%d", n);
	s = TTF_RenderUTF8_Blended(font, text, c);
	if (!s)
		return 0;
	t = SDL_CreateTextureFromSurface(ren, s);
	to = (SDL_Rect){in.x, in.y, s->w * in.h / s->h, in.h};
	if (centre)
		to.x += (in.w - to.w) / 2;
	SDL_FreeSurface(s);
	SDL_RenderCopy(ren, t, NULL, &to);
	SDL_DestroyTexture(t);
	return to.w;
}

/* The same picture several times, in rows with the largest pictures that fit */
static void draw_many(int item, int n, SDL_Rect in)
{
	int columns = 1, size = 0, rows;

	for (int c = 1; c <= n; c++) {
		int s = SDL_min(in.w / c, in.h / ((n + c - 1) / c));

		if (s > size) {
			size = s;
			columns = c;
		}
	}
	rows = (n + columns - 1) / columns;
	size = SDL_min(size, unit(22));
	for (int i = 0; i < n; i++) {
		int row = i / columns, in_row = SDL_min(columns, n - row * columns);
		SDL_Rect r = {in.x + (in.w - in_row * size) / 2 + i % columns * size,
			      in.y + (in.h - rows * size) / 2 + row * size, size, size};

		draw_item(item, inner(r, size / 14), false);
	}
}

/* Dots below a number help who does not know the numbers yet */
static void draw_dots(int n, SDL_Rect in)
{
	int rows = n > 5 ? 2 : 1, step = SDL_min(in.w / 5, in.h / 2);

	for (int i = 0; i < n; i++) {
		int row = i / 5, in_row = SDL_min(5, n - row * 5);

		disc(in.x + in.w / 2 + (2 * (i % 5) - in_row + 1) * step / 2,
		     in.y + in.h / 2 + (2 * row - rows + 1) * step / 2, step * 3 / 8, (SDL_Color){47, 125, 225, 255});
	}
}

static const SDL_Color white = {255, 255, 255, 255}, dark = {40, 50, 80, 255}, green = {54, 190, 82, 255},
		       yellow = {255, 200, 40, 255}, blue = {47, 125, 225, 255}, grey = {200, 206, 216, 255},
		       pale = {232, 236, 242, 255};

static void draw_card(int i)
{
	struct card *c = &task.card[i];
	bool lit = !solved && (hover == i || (speaking && speech[0].card == i));
	SDL_Color frame = solved && i == task.right ? green : c->wrong ? grey : lit ? yellow : blue;
	SDL_Rect in = inner(c->at, unit(3));

	framed(c->at, frame, c->wrong ? pale : white);
	if (c->item < 0) {
		SDL_Rect dots = {in.x, in.y + in.h * 2 / 3, in.w, in.h / 3};

		in.h = in.h * 2 / 3;
		draw_number(c->count, in, c->wrong ? grey : dark, true);
		draw_dots(c->count, dots);
	} else if (c->count > 1 || task.kind == MORE) {
		draw_many(c->item, c->count, in);
	} else {
		draw_item(c->item, in, false);
	}
}

static void draw_path(void)
{
	SDL_Rect q = question();
	SDL_Point p;
	int size = unit(17);

	framed(q, blue, white);
	for (int i = 0; i < PATH_POINTS; i++) {
		p = path_point(i);
		disc(p.x, p.y, unit(2.4f), i <= task.reached ? green : (SDL_Color){205, 220, 240, 255});
	}
	p = path_point(PATH_POINTS - 1);
	draw("art/bone.svg", (SDL_Rect){p.x - size / 3, p.y - size / 3, size * 2 / 3, size * 2 / 3});
	p = path_point(task.reached);
	draw("art/dog-trace.svg", (SDL_Rect){p.x - size / 2, p.y - size / 2, size, size});
}

static void draw_question(void)
{
	SDL_Rect q = question();

	switch (task.kind) {
	case COUNT:
		framed(q, blue, white);
		draw_many(task.target, task.amount, inner(q, unit(3)));
		break;
	case PATTERN: {
		int n = task.nrow + 1, size = SDL_min((q.w - unit(4)) / n, q.h - unit(6));

		framed(q, blue, white);
		for (int i = 0; i < n; i++) {
			SDL_Rect r = {q.x + (q.w - n * size) / 2 + i * size, q.y + (q.h - size) / 2, size, size};

			r = inner(r, size / 16);
			if (i < task.nrow)
				draw_item(task.row[i], r, false);
			else if (solved)
				draw_item(task.card[task.right].item, r, false);
			else
				framed(r, yellow, pale);
		}
		break;
	}
	case SHADOW:
	case RHYME:
	case SOUND:
	case SYLLABLE:
		framed(q, blue, white);
		draw_item(task.target, inner(q, unit(3)), task.kind == SHADOW && !solved);
		break;
	case TRACE:
		draw_path();
		break;
	default:
		break;
	}
}

static void draw_dog(enum kind kind, SDL_Rect in)
{
	char name[64];

	snprintf(name, sizeof(name), "art/dog-%s.svg", kind_name[kind]);
	draw(name, in);
}

static int other_language(void)
{
	return (language + 1) % LANGUAGES;
}

static void draw_menu(void)
{
	static const SDL_Color tint[KINDS] = {
		{255, 221, 214, 255}, {255, 238, 200, 255}, {231, 222, 250, 255},
		{215, 230, 251, 255}, {208, 241, 238, 255}, {252, 222, 237, 255},
		{253, 226, 211, 255}, {214, 240, 220, 255}, {207, 237, 247, 255},
	};
	char flag[64];
	SDL_Rect r;

	draw("art/quit.svg", left_button());
	draw("art/speaker.svg", right_button());
	snprintf(flag, sizeof(flag), "art/flag-%s.svg", languages[other_language()]);
	draw(flag, flag_button());
	r = (SDL_Rect){width / 2 - unit(16), unit(2), unit(12), unit(12)};
	draw("art/bone.svg", r);
	r.x += r.w + unit(1);
	draw_number(points, r, dark, false);
	for (int k = 0; k < KINDS; k++) {
		static const bool own_badge[KINDS] = {[MORE] = true, [PATTERN] = true, [SHADOW] = true};
		char badge[64];
		SDL_Rect in;

		r = tile(k);
		framed(r, hover == k ? yellow : white, tint[k]);
		in = inner(r, unit(2));
		draw_dog(k, (SDL_Rect){in.x, in.y, in.w / 2, in.h});
		snprintf(badge, sizeof(badge), own_badge[k] ? "art/badge-%s.svg" : "img/badge-%s.png", kind_name[k]);
		draw(badge, inner((SDL_Rect){in.x + in.w / 2, in.y, in.w / 2, in.h}, unit(2)));
	}
}

static void draw_bones(int y, int size)
{
	for (int i = 0; i < TASKS; i++)
		draw(bones[i] ? "art/bone.svg" : "art/bone-empty.svg",
		     (SDL_Rect){width / 2 + (2 * i - TASKS) * size / 2, y, size, size});
}

static void draw_done(void)
{
	static const SDL_Color colours[] = {{232, 69, 44, 255}, {255, 200, 40, 255}, {47, 125, 225, 255},
					    {54, 168, 82, 255}, {239, 93, 168, 255}};
	SDL_Rect r = {width / 2 - unit(35), unit(12), unit(70), unit(60)};

	/* Confetti falls for as long as the scene is new, then it lies still */
	for (int i = 0; i < 60; i++) {
		int fall = SDL_min(now - scene_at, 4000) * height / 3000;

		disc((i * 7919) % width, (i * 104729) % height + fall - height, unit(1.2f), colours[i % 5]);
	}
	draw_dog(task.kind, r);
	draw_bones(unit(76), unit(17));
}

static void draw_all(void)
{
	SDL_Texture *t = texture("art/background.svg");
	SDL_Rect all = {0, 0, width, 0};

	SDL_SetRenderDrawColor(ren, 95, 184, 72, 255);
	SDL_RenderClear(ren);
	if (t) {
		SDL_QueryTexture(t, NULL, NULL, &all.w, &all.h);
		all.y = SDL_min(0, height - all.h);
		SDL_RenderCopy(ren, t, NULL, &all);
	}
	if (scene == MENU) {
		draw_menu();
	} else if (scene == DONE) {
		draw_done();
	} else {
		draw("art/home.svg", left_button());
		draw("art/speaker.svg", right_button());
		draw_bones(unit(2), unit(12));
		draw_dog(task.kind, (SDL_Rect){unit(1), unit(62), unit(28), unit(36)});
		place_cards();
		draw_question();
		for (int i = 0; i < task.ncards; i++)
			draw_card(i);
	}
	SDL_RenderPresent(ren);
}

/* ---- mouse ---- */

static bool inside(SDL_Rect r)
{
	return SDL_PointInRect(&(SDL_Point){mouse_x, mouse_y}, &r);
}

static int under_mouse(void)
{
	if (scene == MENU) {
		for (int k = 0; k < KINDS; k++)
			if (inside(tile(k)))
				return k;
	} else if (scene == TASK && !solved) {
		place_cards();
		for (int i = 0; i < task.ncards; i++)
			if (!task.card[i].wrong && inside(task.card[i].at))
				return i;
	}
	return -1;
}

static void moved(void)
{
	int h = under_mouse();

	if (h != hover) {
		hover = h;
		hover_at = now;
		hover_said = -1;
		dirty = true;
	}
	if (scene != TASK || task.kind != TRACE || solved)
		return;
	/* Only a few points ahead count, so that nobody jumps to the end */
	for (int i = SDL_min(task.reached + 4, PATH_POINTS - 1); i > task.reached; i--) {
		SDL_Point p = path_point(i);

		if (hypotf(p.x - mouse_x, p.y - mouse_y) < unit(6)) {
			task.reached = i;
			dirty = true;
			break;
		}
	}
	if (task.reached == PATH_POINTS - 1)
		solve();
}

/* A mouse pointer that rests on something says its name */
static void say_hover(void)
{
	if (hover < 0 || hover == hover_said || nspeech || now - hover_at < HOVER_MS)
		return;
	hover_said = hover;
	if (scene == MENU)
		say_card(hover, "name-%s", kind_name[hover]);
	else if (task.card[hover].item < 0)
		say_card(hover, "num-%d", task.card[hover].count);
	else if (task.kind == RHYME || task.kind == SOUND || task.kind == ODD)
		say_card(hover, "word-%s", items[task.card[hover].item].name);
}

static void clicked(void)
{
	int h;

	dirty = true;
	if (scene == DONE) {
		/* A child that clicks fast shall still see it */
		if (now - scene_at > 1500)
			show_menu();
		return;
	}
	if (inside(left_button())) {
		if (scene == MENU)
			quit = true;
		else
			show_menu();
		return;
	}
	if (inside(right_button())) {
		if (scene == MENU) {
			be_quiet();
			say("hello");
		} else if (!solved) {
			introduce();
		}
		return;
	}
	if (scene == MENU && inside(flag_button())) {
		language = other_language();
		if (read_items() != 0)
			exit(1);
		save("language", languages[language]);
		show_menu();
		return;
	}
	h = under_mouse();
	if (h < 0)
		return;
	if (scene == MENU)
		start_mission(h);
	else
		choose(h);
}

static void step(void)
{
	run_speech();
	if (scene == TASK && solved && !nspeech && now - solved_at > NEXT_MS)
		next_task();
	else
		say_hover();
	if (scene == DONE && now - scene_at < 4100)
		dirty = true;
}

/* ---- tests ---- */

#define CHECK(x) do { if (!(x)) { \
	fprintf(stderr, "%s:%d: %s: %s\n", __FILE__, __LINE__, kind_name[task.kind], #x); exit(1); } } while (0)

static void check_file(const char *format, const char *name)
{
	char file[64], path[512];

	snprintf(file, sizeof(file), format, name);
	snprintf(path, sizeof(path), "%s/%s", datadir, file);
	if (access(path, R_OK) != 0) {
		perror(path);
		exit(1);
	}
}

static void check_clip(const char *format, const char *name)
{
	char all[80];

	snprintf(all, sizeof(all), "%s/audio/%s.ogg", languages[language], format);
	check_file(all, name);
}

static void check_speech(void)
{
	for (int i = 0; i < nspeech; i++)
		check_clip("%s", speech[i].clip);
	CHECK(nspeech < MAX_SPEECH);
}

/* Exactly one card may be right, whatever the random numbers are */
static void check_task(void)
{
	int right = 0, t = task.target;

	check_speech();
	if (task.kind == TRACE)
		return;
	CHECK(task.ncards >= 2 && task.right >= 0 && task.right < task.ncards);
	for (int i = 0; i < task.ncards; i++) {
		struct card *c = &task.card[i], *o = &task.card[(i + 1) % task.ncards];
		int same = 0;
		bool ok = false;

		CHECK(c->item >= -1 && c->item < nitems && c->count > 0 && c->count <= 10);
		for (int j = 0; j < task.ncards; j++)
			CHECK(j == i || task.card[j].item != c->item || task.card[j].count != c->count);
		switch (task.kind) {
		case COUNT: ok = c->count == task.amount; break;
		case MORE: ok = (c->count > o->count) == !strcmp(task.prompt, "more"); break;
		case PATTERN:
			/* The row repeats after 2 or 3 pictures, with this card at the end */
			for (int len = 2; len <= 3; len++) {
				bool fit = task.row[task.nrow - len] == c->item;

				for (int j = len; j < task.nrow; j++)
					fit &= task.row[j] == task.row[j - len];
				ok |= fit;
			}
			break;
		case ODD:
			for (int j = 0; j < task.ncards; j++)
				same += !strcmp(items[c->item].group, items[task.card[j].item].group);
			ok = same == 1;
			break;
		case SHADOW: ok = c->item == t; break;
		case RHYME: ok = same_rhyme(c->item, t); break;
		case SOUND: ok = same_sound(c->item, t); break;
		case SYLLABLE: ok = c->count == items[t].syllables; break;
		default: break;
		}
		CHECK(ok == (i == task.right));
		CHECK(c->item != t || task.kind == SHADOW);
		right += ok;
	}
	CHECK(right == 1);
}

static void click_at(SDL_Rect r)
{
	mouse_x = r.x + r.w / 2;
	mouse_y = r.y + r.h / 2;
	moved();
	clicked();
}

static void wait_ms(int ms)
{
	for (; ms > 0; ms -= 50) {
		now += 50;
		step();
	}
}

static void play_mission(enum kind kind, bool with_mistake, const char *shots)
{
	int before = points;

	CHECK(scene == MENU);
	click_at(tile(kind));
	CHECK(scene == TASK && task.kind == kind);
	for (int n = 0; n < TASKS; n++) {
		int nr = task_nr;

		CHECK(nr == n && !solved);
		check_task();
		draw_all();
		if (shots && n == (kind == TRACE ? 4 : 2)) {
			char file[512];
			SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);

			if (kind == TRACE)
				task.reached = 30;
			draw_all();
			snprintf(file, sizeof(file), "%s/%s.bmp", shots, kind_name[kind]);
			SDL_RenderReadPixels(ren, NULL, s->format->format, s->pixels, s->pitch);
			CHECK(SDL_SaveBMP(s, file) == 0);
			SDL_FreeSurface(s);
		}
		if (kind == TRACE) {
			SDL_Point p = path_point(PATH_POINTS - 1);

			if (task.reached == 0) {	/* a jump to the end does not count */
				mouse_x = p.x;
				mouse_y = p.y;
				moved();
				CHECK(!solved && task.reached < 5);
			}
			for (int i = 0; i < PATH_POINTS; i++) {
				p = path_point(i);
				mouse_x = p.x;
				mouse_y = p.y;
				moved();
			}
		} else {
			if (with_mistake) {
				click_at(task.card[(task.right + 1) % task.ncards].at);
				CHECK(!solved);
				check_speech();
			}
			click_at(task.card[task.right].at);
		}
		CHECK(solved);
		check_speech();
		draw_all();
		wait_ms(6000);
		mouse_x = mouse_y = 0;
	}
	CHECK(scene == DONE);
	check_speech();
	draw_all();
	CHECK(points == before + (with_mistake && kind != TRACE ? 0 : TASKS));
	wait_ms(2000);
	click_at((SDL_Rect){0, 0, width, height});
	CHECK(scene == MENU);
}

static int self_test(const char *shots)
{
	static const char *const fixed[] = {"hello", "done", "done-all"};
	static const char *const art[] = {"background", "bone", "bone-empty", "home", "quit", "speaker", "flag-de", "flag-en"};
	static const char *const effects[] = {"right", "wrong", "done"};

	for (size_t i = 0; i < SDL_arraysize(fixed); i++)
		check_clip("%s", fixed[i]);
	for (size_t i = 0; i < SDL_arraysize(effects); i++)
		check_file("fx/%s.ogg", effects[i]);
	for (size_t i = 0; i < SDL_arraysize(art); i++)
		check_file("art/%s.svg", art[i]);
	for (int i = 0; i < nitems; i++) {
		check_file("img/%s.png", items[i].name);
		check_clip("word-%s", items[i].name);
	}
	for (int k = 0; k < KINDS; k++) {
		check_file("art/dog-%s.svg", kind_name[k]);
		check_clip("name-%s", kind_name[k]);
		for (int i = 0; i < 2000; i++) {
			if (i % TASKS == 0)
				memset(used, 0, sizeof(used));
			task_nr = i % TASKS;
			new_task(k);
			check_task();
		}
	}
	show_menu();
	draw_all();
	if (shots) {
		char file[512];
		SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);

		snprintf(file, sizeof(file), "%s/menu.bmp", shots);
		SDL_RenderReadPixels(ren, NULL, s->format->format, s->pixels, s->pitch);
		CHECK(SDL_SaveBMP(s, file) == 0);
		SDL_FreeSurface(s);
	}
	for (int k = 0; k < KINDS; k++) {
		play_mission(k, false, shots);
		play_mission(k, true, NULL);
	}
	printf("%s: %d things, %d missions: OK\n", languages[language], nitems, KINDS);
	return 0;
}

static void usage(void)
{
	puts("preschool [-w] [-l LANGUAGE] [-d DATA] [-t [PICTURES]]\n"
	     "  -w  in a window\n"
	     "  -l  de or en, until the flag in the menu is clicked. Normally from LANG\n"
	     "  -d  folder with the content, normally " DATADIR "\n"
	     "  -t  test everything without a screen, and save pictures of it in a folder");
}

int main(int argc, char **argv)
{
	SDL_Window *window = NULL;
	SDL_Surface *surface = NULL;
	bool test = false, windowed = false;
	const char *shots = NULL, *size = getenv("PRESCHOOL_SIZE");
	const char *lang = getenv("LC_ALL");
	char word[16];

	if (!lang || !*lang)
		lang = getenv("LANG");
	if (!lang || !find_language(lang))
		find_language("en");

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-w")) {
			windowed = true;
		} else if (!strcmp(argv[i], "-d") && i + 1 < argc) {
			datadir = argv[++i];
		} else if (!strcmp(argv[i], "-l") && i + 1 < argc) {
			if (!find_language(argv[++i])) {
				usage();
				return 2;
			}
		} else if (!strcmp(argv[i], "-t")) {
			test = true;
			if (i + 1 < argc)
				shots = argv[++i];
		} else {
			usage();
			return strcmp(argv[i], "-h") ? 2 : 0;
		}
	}
	if (!test) {
		own_dir = SDL_GetPrefPath("", "preschool");
		if (load("points", word))
			points = SDL_max(0, atoi(word));
		if (load("language", word))
			find_language(word);
	}
	if (read_items() != 0)
		return 1;
	width = 1024;
	height = 768;
	if (size && (sscanf(size, "%dx%d", &width, &height) != 2 || width < 320 || height < 240)) {
		fprintf(stderr, "PRESCHOOL_SIZE is not a size like 1024x768\n");
		return 1;
	}
	srand(test ? 1 : time(NULL));

	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	if (SDL_Init(test ? SDL_INIT_TIMER : SDL_INIT_VIDEO) != 0 || TTF_Init() != 0) {
		fprintf(stderr, "%s\n", SDL_GetError());
		return 1;
	}
	font = TTF_OpenFont(FONT, 160);
	if (!font) {
		fprintf(stderr, "%s: %s\n", FONT, TTF_GetError());
		return 1;
	}
	if (test) {
		surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
		ren = SDL_CreateSoftwareRenderer(surface);
	} else {
		window = SDL_CreateWindow("preschool", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
					  windowed ? SDL_WINDOW_RESIZABLE : SDL_WINDOW_FULLSCREEN_DESKTOP);
		ren = window ? SDL_CreateRenderer(window, -1, 0) : NULL;
	}
	if (!ren) {
		fprintf(stderr, "%s\n", SDL_GetError());
		return 1;
	}
	if (test) {
		for (int i = 0; i < LANGUAGES; i++) {
			int before = language;

			if (self_test(shots) != 0)
				return 1;
			/* The menu is on the screen: the flag goes on to the next language */
			click_at(flag_button());
			CHECK(scene == MENU && language == (before + 1) % LANGUAGES && nitems > 0);
		}
		return 0;
	}

	/* Without a sound card it still works, just silent */
	audio = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0 && Mix_OpenAudio(44100, AUDIO_S16SYS, 2, 2048) == 0;
	if (!audio)
		fprintf(stderr, "No sound: %s\n", SDL_GetError());

	now = SDL_GetTicks();
	show_menu();
	while (!quit) {
		SDL_Event e;

		SDL_GetRendererOutputSize(ren, &width, &height);
		if (dirty) {
			dirty = false;
			draw_all();
		}
		if (SDL_WaitEventTimeout(&e, 40)) {
			do {
				now = SDL_GetTicks();
				if (e.type == SDL_QUIT) {
					quit = true;
				} else if (e.type == SDL_MOUSEMOTION) {
					mouse_x = e.motion.x;
					mouse_y = e.motion.y;
					moved();
				} else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
					mouse_x = e.button.x;
					mouse_y = e.button.y;
					clicked();
				} else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
					quit = true;
				} else if (e.type == SDL_WINDOWEVENT || e.type == SDL_RENDER_TARGETS_RESET) {
					dirty = true;
				}
			} while (SDL_PollEvent(&e));
		}
		now = SDL_GetTicks();
		step();
	}
	if (audio)
		Mix_CloseAudio();
	SDL_Quit();
	return 0;
}

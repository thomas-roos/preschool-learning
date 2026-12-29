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
#include <sys/stat.h>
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
#define MAX_CARDS 16
#define MAX_ROW 13
#define MAX_GRID 5		/* SUDOKU: rows and columns */
#define MAZE_W 16
#define MAZE_H 12
#define MAX_DOTS 20
#define MAX_COLOURS 6
#define MAX_FIELDS 16
#define MAX_PUZZLES 128
#define PAINT_SIZE 512		/* pixels of a picture to paint */
#define LEVELS 7
#define MAX_SPEECH 12
#define MAX_TEXTURES 256
#define TASKS 5			/* per mission, at most */
#define PATH_POINTS 150
#define SHOW_MS 1500		/* PAIRS: two that do not match stay open */
#define SILENT_MS 700		/* length of a text without a sound card */
#define HOVER_MS 300
#define NEXT_MS 900		/* at least this long until the next task */

/* In the order of the menu. New ones go to the end: the file with the levels has this order, too */
enum kind {
	COUNT, MORE, ORDER, DOTS, PATTERN, ODD, SHADOW, PAINT, RHYME, SOUND, SYLLABLE, TRACE, PLUS, PAIRS, MAZE, SUDOKU, KINDS
};
static const char *const kind_name[KINDS] = {
	"count", "more", "order", "dots", "pattern", "odd", "shadow", "paint", "rhyme", "sound", "syllable", "trace",
	"plus", "pairs", "maze", "sudoku",
};

enum scene { MENU, TASK, DONE };

struct item {
	char name[32], sound[8], rhyme[16], group[16];
	int syllables;
	bool countable;
};

/* A picture to join the dots or to paint by numbers */
struct puzzle {
	char name[32], file[40];
	int level, n;			/* n: dots or fields */
	SDL_Point at[MAX_DOTS];		/* dots in 1/1000, numbers of the fields in pixels */
	int colour[MAX_FIELDS];		/* of each field, from 0 */
	SDL_Color colours[MAX_COLOURS];
	int ncolours;
};

/* A card to choose: a picture, a picture several times, or a number */
struct card {
	int item;		/* -1: a number */
	int count;		/* ORDER: its place in the order, from 1 */
	int number;		/* ORDER: the number on it, 0 is a picture */
	bool wrong;		/* was chosen and is not right */
	bool open;		/* PAIRS: the picture can be seen */
	SDL_Rect at;
};

struct task {
	enum kind kind;
	char prompt[64];
	int target;		/* the item in question, or -1 */
	int amount;		/* COUNT, PLUS: how many */
	int other;		/* COUNT: a thing that does not count, or -1 */
	Uint32 others;		/* COUNT: its places, one bit for each */
	int a, b;		/* PLUS: a + b, b is below zero for minus */
	int row[MAX_ROW], nrow;	/* PATTERN: the whole row */
	int gap;		/* PATTERN, SUDOKU: the empty place */
	int grid[MAX_GRID * MAX_GRID], ngrid;	/* SUDOKU: things or -1, and the rows */
	int turn;		/* SHADOW: degrees */
	int first, second;	/* PAIRS: the open cards, or -1 */
	Uint32 opened_at;
	int misses;
	Uint8 ways[MAZE_W * MAZE_H];	/* MAZE: open to the right (1) and down (2) */
	bool visited[MAZE_W * MAZE_H];
	int maze_w, maze_h, cell;
	struct card card[MAX_CARDS];
	int ncards, right;
	SDL_FPoint path[PATH_POINTS];	/* TRACE: from 0 to 1 */
	int reached;		/* TRACE: the point, DOTS and ORDER: how many are done */
	struct puzzle *puzzle;
	int colour;		/* PAINT: the chosen one, or -1 */
	int part[MAX_FIELDS];	/* PAINT: the first number of a small sum, or 0 */
	bool filled[MAX_FIELDS];
};

static struct item items[MAX_ITEMS];
static int nitems;
static struct puzzle dots[MAX_PUZZLES], paints[MAX_PUZZLES];
static int ndots, npaints;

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
static bool used_puzzle[MAX_PUZZLES];
static int points;
static int levels[KINDS];	/* from 0 */
static bool level_up;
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

/* Both files begin with level|picture|, see tools/puzzles.py */
static int read_puzzles(const char *file, struct puzzle *puzzles, bool paint)
{
	char path[512], line[1024];
	int n = 0;
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", datadir, file);
	f = fopen(path, "r");
	if (!f) {
		perror(path);
		exit(1);
	}
	while (n < MAX_PUZZLES && fgets(line, sizeof(line), f)) {
		struct puzzle *p = &puzzles[n++];
		int end = 0, step;
		unsigned int rgb;

		if (sscanf(line, "%d|%31[^|]|%n", &p->level, p->name, &end) < 2 || !end)
			goto bad;
		p->level--;
		if (paint) {
			step = 0;
			if (sscanf(line + end, "%39[^|]|%n", p->file, &step) < 1 || !step)
				goto bad;
			end += step;
			while (p->ncolours < MAX_COLOURS && sscanf(line + end, "%6x%n", &rgb, &step) == 1) {
				p->colours[p->ncolours++] = (SDL_Color){rgb >> 16, rgb >> 8, rgb, 255};
				end += step;
			}
			if (line[end++] != '|')
				goto bad;
		}
		while (p->n < (paint ? MAX_FIELDS : MAX_DOTS)) {
			SDL_Point *at = &p->at[p->n];
			int c = 1;

			if (paint ? sscanf(line + end, "%d,%d,%d%n", &c, &at->x, &at->y, &step) != 3 :
				    sscanf(line + end, "%d,%d%n", &at->x, &at->y, &step) != 2)
				break;
			if (paint && (c < 1 || c > p->ncolours))
				goto bad;
			if (paint)
				p->colour[p->n] = c - 1;
			p->n++;
			end += step;
		}
		if (line[end] != '\n' || p->n < 3 || p->level < 0 || p->level >= LEVELS)
			goto bad;
	}
	fclose(f);
	return n;
bad:
	fprintf(stderr, "%s:%d: bad line\n", path, n);
	exit(1);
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
static bool load(const char *name, char word[32])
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
	ok = fscanf(f, "%31s", word) == 1;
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

/* ---- fields to paint ---- */

static Uint8 field[PAINT_SIZE][PAINT_SIZE];	/* number of the field, 0 is none */
static SDL_Texture *paint_texture;

static void colour_fields(void)
{
	static Uint32 pixel[PAINT_SIZE][PAINT_SIZE];
	const int edge = 2;

	for (int y = 0; y < PAINT_SIZE; y++) {
		for (int x = 0; x < PAINT_SIZE; x++) {
			int f = field[y][x];
			SDL_Color c = {250, 250, 250, 255};
			bool inside = x >= edge && y >= edge && x < PAINT_SIZE - edge && y < PAINT_SIZE - edge;

			if (!f || f > task.puzzle->n) {
				pixel[y][x] = 0;
				continue;
			}
			if (task.filled[f - 1])
				c = task.puzzle->colours[task.puzzle->colour[f - 1]];
			if (!inside || field[y - edge][x] != f || field[y + edge][x] != f ||
			    field[y][x - edge] != f || field[y][x + edge] != f)
				c = (SDL_Color){70, 80, 110, 255};
			pixel[y][x] = 0xff000000u | (Uint32)c.r << 16 | c.g << 8 | c.b;
		}
	}
	if (!paint_texture) {
		paint_texture = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, PAINT_SIZE, PAINT_SIZE);
		SDL_SetTextureBlendMode(paint_texture, SDL_BLENDMODE_BLEND);
	}
	SDL_UpdateTexture(paint_texture, NULL, pixel, sizeof(pixel[0]));
}

static void load_fields(void)
{
	char path[512];
	SDL_Surface *s, *rgb;

	snprintf(path, sizeof(path), "%s/paint/%s.png", datadir, task.puzzle->file);
	s = IMG_Load(path);
	rgb = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ARGB8888, 0) : NULL;
	memset(field, 0, sizeof(field));
	if (!rgb || rgb->w != PAINT_SIZE || rgb->h != PAINT_SIZE)
		fprintf(stderr, "%s: %s\n", path, rgb ? "wrong size" : IMG_GetError());
	else
		for (int y = 0; y < PAINT_SIZE; y++)
			for (int x = 0; x < PAINT_SIZE; x++)
				field[y][x] = ((Uint32 *)((Uint8 *)rgb->pixels + y * rgb->pitch))[x] & 0xff;
	SDL_FreeSurface(rgb);
	SDL_FreeSurface(s);
	colour_fields();
}

/* ---- tasks ---- */

/* Some take longer */
static int tasks(void)
{
	return task.kind == DOTS || task.kind == PAINT || task.kind == PAIRS || task.kind == MAZE ? 3 : TASKS;
}

static void save_levels(void)
{
	char word[KINDS + 1] = "";

	for (int k = 0; k < KINDS; k++)
		word[k] = '1' + levels[k];
	save("levels", word);
}

static int bits(Uint32 n)
{
	return n ? (n & 1) + bits(n >> 1) : 0;
}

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

static bool same_syllables(int i, int t) { return i != t && items[i].syllables == items[t].syllables; }
static bool other_syllables(int i, int t) { return items[i].syllables != items[t].syllables; }

static bool has_syllable_partner(int i, int t)
{
	(void)t;
	for (int j = 0; j < nitems; j++)
		if (same_syllables(j, i))
			return true;
	return false;
}

static bool has_partner(int i, int t)
{
	(void)t;
	for (int j = 0; j < nitems; j++)
		if (same_sound(j, i))
			return true;
	return false;
}

static bool same_name(int i, int t) { (void)t; return !strcmp(items[i].name, task.puzzle->name); }

static int group_size(int item)
{
	int n = 1;

	for (int i = 0; i < nitems; i++)
		n += same_group(i, item);
	return n;
}

static int max_syllables;	/* for fits_syllables */
static int min_syllables;
static bool fits_syllables(int i, int t)
{
	(void)t;
	return items[i].syllables >= min_syllables && items[i].syllables <= max_syllables;
}

static struct puzzle *pick_puzzle(struct puzzle *puzzles, int n, int level)
{
	int found = 0, fit = 0;

	for (int i = 0; i < n; i++)
		if (!used_puzzle[i] && puzzles[i].level == level && below(++fit) == 0)
			found = i;
	used_puzzle[found] = true;
	return &puzzles[found];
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
	int shape = task_nr, more = levels[TRACE];	/* bends */
	bool back = below(2);

	for (int i = 0; i < PATH_POINTS; i++) {
		float t = (float)i / (PATH_POINTS - 1), a, x = t, y = 0.5f;

		switch (shape) {
		case 0:			/* one hill */
			y = 0.9f - 0.8f * sinf(t * (float)M_PI);
			break;
		case 1:			/* waves */
			y = 0.5f - 0.4f * sinf(t * (3 + more) * (float)M_PI);
			break;
		case 2:			/* zigzag */
			a = t * (3 + more);
			y = 0.1f + 0.8f * fabsf(1 - fmodf(a, 2));
			break;
		case 3:			/* arches */
			y = 0.85f - 0.7f * fabsf(sinf(t * (2 + more) * (float)M_PI));
			break;
		default:		/* a snail shell */
			a = (1 - sqrtf(1 - 0.9f * t)) / (1 - sqrtf(0.1f));	/* even steps */
			x = 0.5f + (0.5f - 0.4f * a) * cosf(a * (5 + more / 3) * (float)M_PI) * 0.6f;
			y = 0.5f + (0.5f - 0.4f * a) * sinf(a * (5 + more / 3) * (float)M_PI);
			break;
		}
		task.path[i] = (SDL_FPoint){back ? 1 - x : x, y};
	}
}

/* A way through the maze from every cell to every other one, without circles */
static void make_maze(int w, int h)
{
	static const int dx[] = {1, 0, -1, 0}, dy[] = {0, 1, 0, -1};
	int stack[MAZE_W * MAZE_H], n = 1;
	bool seen[MAZE_W * MAZE_H] = {true};

	task.maze_w = w;
	task.maze_h = h;
	stack[0] = 0;
	while (n) {
		int at = stack[n - 1], x = at % w, y = at / w, found = -1, free = 0;

		for (int d = 0; d < 4; d++) {
			int nx = x + dx[d], ny = y + dy[d];

			if (nx >= 0 && ny >= 0 && nx < w && ny < h && !seen[ny * w + nx] && below(++free) == 0)
				found = d;
		}
		if (found < 0) {
			n--;
			continue;
		}
		stack[n] = (y + dy[found]) * w + x + dx[found];
		task.ways[found < 2 ? at : stack[n]] |= found % 2 ? 2 : 1;
		seen[stack[n++]] = true;
	}
	task.visited[0] = true;
}

/* No wall between two cells in the same row or column */
static bool straight(int a, int b)
{
	int w = task.maze_w, from = SDL_min(a, b), to = SDL_max(a, b);
	int step = a / w == b / w ? 1 : w;

	if (step == w && a % w != b % w)
		return false;
	for (int i = from; i < to; i += step)
		if (!(task.ways[i] & (step == 1 ? 1 : 2)))
			return false;
	return true;
}

static void visit(int a, int b)
{
	int step = a / task.maze_w == b / task.maze_w ? 1 : task.maze_w;

	for (int i = SDL_min(a, b); i <= SDL_max(a, b); i += step)
		task.visited[i] = true;
}

/* The dog follows the mouse pointer. It can be fast: straight on and around one corner. */
static bool walk(int to)
{
	int w = task.maze_w, corner[2] = {task.cell / w * w + to % w, to / w * w + task.cell % w};

	for (int i = 0; i < 2; i++) {
		if (straight(task.cell, corner[i]) && straight(corner[i], to)) {
			visit(task.cell, corner[i]);
			visit(corner[i], to);
			task.cell = to;
			return true;
		}
	}
	return false;
}

/* How many things fit into the gap: each only once in a row and in a column */
static int grid_fits(int thing)
{
	int n = task.ngrid, fit = 0;

	for (int t = 0; t < task.ncards; t++) {
		bool ok = thing < 0 || task.card[t].item == thing;

		for (int i = 0; i < n; i++)
			ok &= task.grid[task.gap / n * n + i] != task.card[t].item &&
			      task.grid[i * n + task.gap % n] != task.card[t].item;
		fit += ok;
	}
	return fit;
}

static void make_grid(int n, int empty)
{
	int row[MAX_GRID], column[MAX_GRID], right;

	for (int i = 0; i < n; i++) {
		int j = below(i + 1), k = below(i + 1);

		row[i] = row[j];
		row[j] = i;
		column[i] = column[k];
		column[k] = i;
		add_card(pick(any, -1), 1);
	}
	task.ngrid = n;
	for (int i = 0; i < n * n; i++)
		task.grid[i] = task.card[(row[i / n] + column[i % n]) % n].item;
	task.gap = below(n * n);
	right = task.grid[task.gap];
	task.grid[task.gap] = -1;
	/* Only as long as there is one answer */
	for (int tries = 0; empty && tries < 200; tries++) {
		int at = below(n * n), old = task.grid[at];

		if (old < 0)
			continue;
		task.grid[at] = -1;
		if (grid_fits(-1) == 1)
			empty--;
		else
			task.grid[at] = old;
	}
	for (int i = 0; i < n; i++)
		if (task.card[i].item == right)
			swap_cards(0, i);
	shuffle_cards();
}

/* The number at a dot */
static int dot_number(int i)
{
	return levels[DOTS] > 4 ? task.puzzle->n - i : i + 1;
}

/* The hardest levels use the pictures of the others, with a harder task */
static int puzzle_level(enum kind kind)
{
	return levels[kind] < 5 ? levels[kind] : levels[kind] - 2;
}

static void introduce(void)
{
	be_quiet();
	say("%s", task.prompt);
	if (task.kind == SYLLABLE && levels[SYLLABLE] > 4)
		say("word-%s", items[task.target].name);
	/* Without the names the child cannot know that the can is a "Dose" */
	/* In the harder levels only the mouse pointer says them */
	if ((task.kind == RHYME || task.kind == SOUND) && levels[task.kind] < 4)
		for (int i = 0; i < task.ncards; i++)
			say_card(i, "word-%s", items[task.card[i].item].name);
}

static void new_task(enum kind kind)
{
	int t = -1, a, b, n, level = levels[kind];

	task = (struct task){.kind = kind, .target = -1, .colour = -1, .other = -1, .first = -1, .second = -1};
	solved = mistake = false;
	hover = hover_said = -1;
	snprintf(task.prompt, sizeof(task.prompt), "%s", kind_name[kind]);

	switch (kind) {
	case COUNT:
		t = pick_target(countable);
		a = (const int[LEVELS]){1, 2, 4, 6, 10, 6, 9}[level];
		b = (const int[LEVELS]){4, 6, 10, 15, 20, 12, 14}[level];
		task.amount = a + below(b - a + 1);
		if (level > 4) {	/* other things are in between */
			task.other = pick(any, t);
			n = level == 5 ? 3 + below(4) : 5 + below(2);
			while (bits(task.others) < n)
				task.others |= 1u << below(task.amount + n);
		}
		number_cards(task.amount, 1, level > 4 ? 20 : b, (const int[LEVELS]){2, 3, 3, 4, 4, 4, 5}[level]);
		snprintf(task.prompt, sizeof(task.prompt), "count-%s", items[t].name);
		break;
	case MORE:
		t = pick_target(countable);
		/* The difference gets smaller */
		n = (const int[LEVELS]){3, 2, 2, 1, 1, 1, 1}[level] + below(level < 4 ? 2 : 1);
		a = (const int[LEVELS]){1, 1, 1, 4, 4, 6, 10}[level] + below((const int[LEVELS]){2, 4, 6, 7, 11, 8, 10}[level]);
		b = a + n;
		if (below(2)) {
			add_card(t, b);
		} else {
			snprintf(task.prompt, sizeof(task.prompt), "less");
			add_card(t, a);
			a = b;
		}
		/* Different things are harder to compare */
		add_card(level > 4 ? pick(countable, -1) : t, a);
		t = -1;
		shuffle_cards();
		break;
	case PATTERN: {
		static const char *const form[LEVELS][4] = {
			{"AB", "AB", "AB", "AB"}, {"AB", "AAB", "ABB", "ABB"}, {"AAB", "ABB", "ABC", "ABC"},
			{"ABC", "AABB", "ABAC", "ABBC"}, {"ABCD", "AABC", "ABCB", "ABCC"},
			{"ABCD", "AABB", "ABAC", "ABBC"}, {"AABCD", "ABBCC", "ABACD", "ABCDD"},
		};
		const char *f = form[level][below(4)];
		int len = strlen(f), thing[4];

		for (int i = 0; i < (strchr(f, 'D') ? 4 : 3); i++) {
			thing[i] = pick(any, -1);
			add_card(thing[i], 1);
		}
		task.nrow = 2 * len + 1 + below(SDL_min(len, 3));
		/* The hardest ones have the empty place in the middle */
		task.gap = level > 4 ? 1 + below(task.nrow - 2) : task.nrow - 1;
		for (int i = 0; i < task.nrow; i++)
			task.row[i] = thing[f[i % len] - 'A'];
		swap_cards(0, f[task.gap % len] - 'A');
		shuffle_cards();
		break;
	}
	case ODD:
		n = (const int[LEVELS]){3, 4, 4, 5, 6, 7, 8}[level];
		do
			a = pick_target(has_group);
		while (group_size(a) < n - 1);
		add_card(pick(other_group, a), 1);
		add_card(a, 1);
		while (task.ncards < n)
			add_card(pick(same_group, a), 1);
		shuffle_cards();
		break;
	case ORDER:
		if (level > 1 && below(2))
			task.amount = 1;
		snprintf(task.prompt, sizeof(task.prompt), "order%s%s", level > 4 ? "-numbers" : "", task.amount ? "-down" : "");
		if (level > 4) {
			n = level == 5 ? 5 : 7;
			/* Each number is taken with the chance that fills all cards */
			for (int i = 1, left = n; left; i++) {
				if (below(21 - i) >= left)
					continue;
				add_card(-1, task.amount ? left : n + 1 - left);
				task.card[task.ncards - 1].number = i;
				left--;
			}
		} else {
			t = pick_target(any);
			for (int i = 0; i < 3 + level; i++)
				add_card(t, i + 1);
		}
		do
			shuffle_cards();
		while (task.card[0].count == 1);	/* not in order already */
		break;
	case DOTS:
	case PAINT:
		n = puzzle_level(kind);
		task.puzzle = kind == DOTS ? pick_puzzle(dots, ndots, n) : pick_puzzle(paints, npaints, n);
		t = pick(same_name, -1);
		if (level > 4)
			snprintf(task.prompt, sizeof(task.prompt), kind == DOTS ? "dots-back" : "paint-sum");
		if (kind == PAINT)
			load_fields();
		for (int i = 0; kind == PAINT && level > 4 && i < task.puzzle->n; i++) {
			n = task.puzzle->colour[i] + 1;
			if (level > 5 && below(2))
				task.part[i] = n + 1 + below(9 - n);	/* minus */
			else if (n > 1)
				task.part[i] = 1 + below(n - 1);
		}
		break;
	case SHADOW:
		t = pick_target(any);
		if (level > 4)
			task.turn = 90 * (1 + below(3));
		add_card(t, 1);
		while (task.ncards < 2 + level) {
			/* Similar ones are harder */
			a = level > 1 ? pick(same_group, t) : -1;
			add_card(a >= 0 ? a : pick(any, t), 1);
		}
		shuffle_cards();
		break;
	case RHYME:
		t = pick_target(has_rhyme);
		snprintf(task.prompt, sizeof(task.prompt), "rhyme-%s", items[t].name);
		add_card(pick(same_rhyme, t), 1);
		while (task.ncards < (const int[LEVELS]){2, 3, 3, 4, 4, 5, 6}[level])
			add_card(pick(other_rhyme, t), 1);
		shuffle_cards();
		break;
	case SOUND:
		t = pick_target(has_partner);
		snprintf(task.prompt, sizeof(task.prompt), "sound-%s", items[t].name);
		add_card(pick(same_sound, t), 1);
		while (task.ncards < (const int[LEVELS]){2, 3, 3, 4, 4, 5, 6}[level])
			add_card(pick(other_sound, t), 1);
		shuffle_cards();
		break;
	case SYLLABLE:
		if (level > 4) {	/* another word with as many */
			t = pick_target(has_syllable_partner);
			snprintf(task.prompt, sizeof(task.prompt), "syllable-same");
			add_card(pick(same_syllables, t), 1);
			while (task.ncards < (level == 5 ? 3 : 5))
				add_card(pick(other_syllables, t), 1);
			shuffle_cards();
			break;
		}
		min_syllables = (const int[LEVELS]){1, 1, 1, 2, 3, 0, 0}[level];
		max_syllables = (const int[LEVELS]){2, 3, 4, 4, 4, 0, 0}[level];
		t = pick_target(fits_syllables);
		snprintf(task.prompt, sizeof(task.prompt), "syllable-%s", items[t].name);
		n = level < 2 ? max_syllables : 4;
		number_cards(items[t].syllables, 1, n, n);
		break;
	case TRACE:
		make_path();
		break;
	case PLUS:
		t = pick_target(countable);
		n = (const int[LEVELS]){4, 6, 10, 10, 10, 10, 20}[level];
		a = level == 6 ? 10 : 1;
		a += 1 + below(n - a);			/* the largest number */
		b = 1 + below(a - 1);
		if (level == 3 || level > 4 ? below(2) : 0) {
			task.a = a;
			task.b = -b;
			snprintf(task.prompt, sizeof(task.prompt), "minus");
		} else {
			task.a = a - b;
			task.b = b;
		}
		task.amount = task.a + task.b;
		number_cards(task.amount, 1, n, (const int[LEVELS]){2, 3, 3, 4, 4, 4, 5}[level]);
		break;
	case PAIRS:
		for (int i = 0; i < 2 + level; i++) {
			/* Only animals, or only food: harder to remember */
			a = level < 5 ? pick(any, -1) : i ? pick(same_group, task.card[0].item) : pick(has_group, -1);
			while (level > 4 && group_size(a) < 2 + level)
				a = pick(has_group, -1);
			add_card(a, 1);
			add_card(a, 1);
		}
		shuffle_cards();
		break;
	case MAZE:
		make_maze((const int[LEVELS]){4, 5, 7, 9, 11, 13, MAZE_W}[level],
			  (const int[LEVELS]){3, 4, 5, 7, 8, 10, MAZE_H}[level]);
		break;
	case SUDOKU:
		make_grid((const int[LEVELS]){3, 3, 4, 4, 4, 5, 5}[level], (const int[LEVELS]){0, 2, 3, 5, 8, 9, 14}[level]);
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
	memset(used_puzzle, 0, sizeof(used_puzzle));
	level_up = false;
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
	if (task.kind == COUNT || task.kind == PLUS || (task.kind == SYLLABLE && task.card[task.right].item < 0))
		say_card(task.right, "num-%d", task.card[task.right].count);
	if (task.kind == RHYME || task.kind == SOUND) {
		say("word-%s", items[task.target].name);
		say_card(task.right, "word-%s", items[task.card[task.right].item].name);
	}
	if (task.kind == DOTS || task.kind == PAINT)
		say("word-%s", task.puzzle->name);
	say("right-%d", 1 + below(5));
}

/* A wrong step on the way. The child just goes on, but there is no bone. */
static void misstep(void)
{
	be_quiet();
	effect("fx/wrong");
	mistake = true;
}

static void choose_next(int nr, int n, int number)
{
	if (nr < task.reached || solved)
		return;
	if (nr != task.reached) {
		misstep();
		return;
	}
	be_quiet();
	effect("fx/pop");
	if (++task.reached == n)
		solve();
	else
		say("num-%d", number);
}

/* PAIRS */
static void close_cards(void)
{
	if (task.second < 0)
		return;
	task.card[task.first].open = task.card[task.second].open = false;
	task.first = task.second = -1;
	dirty = true;
}

static void open_card(int c)
{
	int left = 0;

	if (solved || (task.card[c].open && task.second < 0))
		return;
	close_cards();
	be_quiet();
	task.card[c].open = true;
	if (task.first < 0) {
		task.first = c;
	} else if (task.card[task.first].item == task.card[c].item) {
		task.first = -1;
		for (int i = 0; i < task.ncards; i++)
			left += !task.card[i].open;
		if (!left) {
			solve();
			return;
		}
		effect("fx/pop");
	} else {
		task.second = c;
		task.opened_at = now;
		/* Nobody finds them all at once: one miss for each pair is free */
		if (++task.misses > task.ncards / 2)
			mistake = true;
	}
	say_card(c, "word-%s", items[task.card[c].item].name);
}

static void choose_colour(int c)
{
	be_quiet();
	task.colour = c;
	say("num-%d", c + 1);
}

static void fill(int field)
{
	int left = 0;

	if (task.filled[field] || solved)
		return;
	if (task.colour < 0) {
		introduce();
		return;
	}
	if (task.puzzle->colour[field] != task.colour) {
		misstep();
		return;
	}
	task.filled[field] = true;
	colour_fields();
	for (int i = 0; i < task.puzzle->n; i++)
		left += !task.filled[i];
	if (left) {
		effect("fx/pop");
		return;
	}
	solve();
}

static void choose(int c)
{
	if (task.kind == ORDER) {
		choose_next(task.card[c].count - 1, task.ncards, task.card[c].number ? task.card[c].number : task.card[c].count);
		return;
	}
	if (task.kind == PAIRS) {
		open_card(c);
		return;
	}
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

	if (++task_nr < tasks()) {
		new_task(task.kind);
		return;
	}
	go(DONE);
	effect("fx/done");
	for (int i = 0; i < tasks(); i++)
		all += bones[i];
	say(all == tasks() ? "done-all" : "done");
	/* The level follows the child: one mistake is fine, almost only mistakes are too hard */
	if (all >= tasks() - 1 && levels[task.kind] < LEVELS - 1) {
		levels[task.kind]++;
		level_up = true;
		say("level-up");
	} else if (all <= tasks() / 3 && levels[task.kind] > 0) {
		levels[task.kind]--;
	}
	save_levels();
}

/* ---- places on the screen ---- */

static int unit(float percent)
{
	return (int)(percent * height / 100);
}

static SDL_Rect inner(SDL_Rect r, int edge)
{
	return (SDL_Rect){r.x + edge, r.y + edge, r.w - 2 * edge, r.h - 2 * edge};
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
	int gap = unit(2), w = (width - unit(8) - 3 * gap) / 4, h = unit(19);

	return (SDL_Rect){unit(4) + k % 4 * (w + gap), unit(16) + k / 4 * (h + gap), w, h};
}

/* The stars of the level, a click on them changes it */
static SDL_Rect stars(int k)
{
	SDL_Rect r = tile(k);

	return (SDL_Rect){r.x + (r.w - unit(25)) / 2, r.y + r.h - unit(7), unit(25), unit(6)};
}

/* The question is on top, the cards are below it. The dog has the left side. */
static SDL_Rect question(void)
{
	bool all = task.kind == TRACE || task.kind == DOTS || task.kind == PAINT || task.kind == MAZE;
	int x = unit(30);

	return (SDL_Rect){x, unit(17), width - x - unit(4), unit(all ? 78 : task.kind == SUDOKU ? 54 : 36)};
}

static void place_cards(void)
{
	SDL_Rect q = question();
	bool only_cards = task.kind == ODD || task.kind == MORE || task.kind == ORDER || task.kind == PAIRS;
	int columns = task.kind == ODD || task.kind == ORDER || task.ncards > 5 ? (task.ncards + 1) / 2 : task.ncards;
	int gap = unit(task.kind == PAIRS ? 1.5f : 3), rows, w, h, y;

	if (task.kind == PAIRS)
		columns = task.ncards == 14 ? 5 : task.ncards > 10 ? 4 : task.ncards / 2;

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

/* The picture to join or to paint, a square on the left. The colours are beside it. */
static SDL_Rect puzzle_place(void)
{
	SDL_Rect q = question();
	int size = SDL_min(q.h - unit(4), q.w - unit(22));

	return (SDL_Rect){q.x + (q.w - size - (task.kind == PAINT ? unit(16) : 0)) / 2, q.y + (q.h - size) / 2, size, size};
}

static SDL_Rect colour_place(int c)
{
	SDL_Rect q = question();
	int h = unit(12);

	return (SDL_Rect){q.x + q.w - unit(18), q.y + (q.h - task.puzzle->ncolours * h) / 2 + c * h, unit(16), h - unit(1)};
}

static SDL_Point puzzle_point(int i)
{
	SDL_Rect r = puzzle_place();
	int full = task.kind == DOTS ? 1000 : PAINT_SIZE;

	return (SDL_Point){r.x + task.puzzle->at[i].x * r.w / full, r.y + task.puzzle->at[i].y * r.h / full};
}

static SDL_Rect maze_place(int cell)
{
	SDL_Rect q = inner(question(), unit(3));
	int size = SDL_min(q.w / task.maze_w, q.h / task.maze_h);

	return (SDL_Rect){q.x + (q.w - task.maze_w * size) / 2 + cell % task.maze_w * size,
			  q.y + (q.h - task.maze_h * size) / 2 + cell / task.maze_w * size, size, size};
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
	if (shadow) {
		int size = SDL_min(in.w, in.h);
		SDL_Rect to = {in.x + (in.w - size) / 2, in.y + (in.h - size) / 2, size, size};

		SDL_SetTextureColorMod(t, 30, 34, 60);
		SDL_RenderCopyEx(ren, t, NULL, &to, task.turn, NULL, SDL_FLIP_NONE);
		SDL_SetTextureColorMod(t, 255, 255, 255);
		return;
	}
	draw(name, in);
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

/* As large as the height of the place. Returns its width. */
static int draw_text(const char *text, SDL_Rect in, SDL_Color c, bool centre)
{
	SDL_Surface *s;
	SDL_Texture *t;
	SDL_Rect to;

	s = TTF_RenderUTF8_Blended(font, text, c);
	if (!s)
		return 0;
	t = SDL_CreateTextureFromSurface(ren, s);
	to = (SDL_Rect){in.x, in.y, s->w * in.h / s->h, in.h};
	if (centre && to.w > in.w)	/* two digits on a narrow card */
		to = (SDL_Rect){in.x, in.y + (in.h - s->h * in.w / s->w) / 2, in.w, s->h * in.w / s->w};
	if (centre)
		to.x += (in.w - to.w) / 2;
	SDL_FreeSurface(s);
	SDL_RenderCopy(ren, t, NULL, &to);
	SDL_DestroyTexture(t);
	return to.w;
}

static int draw_number(int n, SDL_Rect in, SDL_Color c, bool centre)
{
	char text[16];

	snprintf(text, sizeof(text), "%d", n);
	return draw_text(text, in, c, centre);
}

static void line(SDL_Point a, SDL_Point b, int r, SDL_Color c);

/*
 * The same picture several times, in rows with the largest pictures that fit. The places in
 * others show another thing, or are crossed out without one.
 */
static void draw_many(int item, int n, int other, Uint32 others, SDL_Rect in)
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

		r = inner(r, size / 14);
		draw_item(others >> i & 1 && other >= 0 ? other : item, r, false);
		if (others >> i & 1 && other < 0) {
			SDL_Color red = {229, 72, 77, 255};

			line((SDL_Point){r.x, r.y}, (SDL_Point){r.x + r.w, r.y + r.h}, unit(0.6f), red);
			line((SDL_Point){r.x + r.w, r.y}, (SDL_Point){r.x, r.y + r.h}, unit(0.6f), red);
		}
	}
}

/* Dots below a number help who does not know the numbers yet */
static void draw_dots(int n, SDL_Rect in)
{
	int rows = (n + 4) / 5, step = SDL_min(in.w / 5, in.h / SDL_max(rows, 2));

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

	if (task.kind == PAIRS) {
		framed(c->at, c->open ? (i == task.first || i == task.second ? yellow : green) : lit ? yellow : blue,
		       c->open ? white : blue);
		if (c->open)
			draw_item(c->item, inner(c->at, unit(2)), false);
		else
			draw("art/bone.svg", inner(c->at, SDL_min(c->at.w, c->at.h) / 4));
		return;
	}
	if (task.kind == ORDER && c->number) {
		framed(c->at, c->count <= task.reached ? green : lit ? yellow : blue, white);
		draw_number(c->number, in, dark, true);
		return;
	}
	if (task.kind == ORDER) {
		bool done = c->count <= task.reached;
		int size = task.amount ? task.ncards + 1 - c->count : c->count;
		/* The smallest is 35 percent, or 50 percent with more pictures */
		int from = levels[ORDER] > 2 ? 50 : 35, percent = from + (100 - from) * (size - 1) / (task.ncards - 1);
		SDL_Rect nr = {in.x, in.y, unit(6), unit(6)};
		int w = SDL_min(in.w, in.h) * percent / 100;

		framed(c->at, done ? green : lit ? yellow : blue, white);
		draw_item(c->item, (SDL_Rect){in.x + (in.w - w) / 2, in.y + (in.h - w) / 2, w, w}, false);
		if (done)
			draw_number(c->count, nr, dark, false);
		return;
	}

	framed(c->at, frame, c->wrong ? pale : white);
	if (c->item < 0) {
		SDL_Rect dots = {in.x, in.y + in.h * 2 / 3, in.w, in.h / 3};

		if (levels[task.kind] > 4) {	/* the number has to be known */
			draw_number(c->count, in, c->wrong ? grey : dark, true);
			return;
		}
		in.h = in.h * 2 / 3;
		draw_number(c->count, in, c->wrong ? grey : dark, true);
		draw_dots(c->count, dots);
	} else if (c->count > 1 || task.kind == MORE) {
		draw_many(c->item, c->count, -1, 0, in);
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

static void line(SDL_Point a, SDL_Point b, int r, SDL_Color c)
{
	int n = SDL_max(1, (int)hypotf(b.x - a.x, b.y - a.y) / SDL_max(1, r / 2));

	for (int i = 0; i <= n; i++)
		disc(a.x + (b.x - a.x) * i / n, a.y + (b.y - a.y) * i / n, r, c);
}

static void draw_dots_puzzle(void)
{
	SDL_Rect r = puzzle_place();
	SDL_Point middle = {r.x + r.w / 2, r.y + r.h / 2};
	int n = task.puzzle->n;

	framed(question(), blue, white);
	if (solved) {
		draw_item(task.target, r, false);
		return;
	}
	for (int i = 1; i < task.reached; i++)
		line(puzzle_point(i - 1), puzzle_point(i), unit(0.6f), green);
	for (int i = 0; i < n; i++) {
		SDL_Point p = puzzle_point(i);
		/* The first level and a mistake show where it goes on */
		bool next = i == task.reached && (!levels[DOTS] || mistake);
		float far = SDL_max(1, hypotf(p.x - middle.x, p.y - middle.y));
		/* The number is inside, away from the lines of the outline */
		SDL_Rect nr = {p.x - (int)((p.x - middle.x) / far * unit(4.4f)) - unit(3),
			       p.y - (int)((p.y - middle.y) / far * unit(4.4f)) - unit(2.4f), unit(6), unit(4.8f)};

		disc(p.x, p.y, unit(next ? 2.4f : 1.6f), i < task.reached ? green : next || hover == i ? yellow : blue);
		draw_number(dot_number(i), nr, i < task.reached ? green : dark, true);
	}
}

static void draw_paint(void)
{
	SDL_Rect r = puzzle_place();
	struct puzzle *p = task.puzzle;

	framed(question(), blue, white);
	SDL_RenderCopy(ren, paint_texture, NULL, &r);
	if (solved)
		return;
	for (int i = 0; i < p->n; i++) {
		SDL_Point at = puzzle_point(i);
		bool hint = levels[PAINT] < 2 && p->colour[i] == task.colour;

		if (task.filled[i])
			continue;
		if (hint)
			disc(at.x, at.y, unit(2.8f), yellow);
		if (task.part[i]) {
			int more = p->colour[i] + 1 - task.part[i];
			char sum[32];

			snprintf(sum, sizeof(sum), "%d%s%d", task.part[i], more < 0 ? "−" : "+", abs(more));
			draw_text(sum, (SDL_Rect){at.x - unit(3.4f), at.y - unit(2), unit(6.8f), unit(4)}, dark, true);
			continue;
		}
		draw_number(p->colour[i] + 1, (SDL_Rect){at.x - unit(3), at.y - unit(2.4f), unit(6), unit(4.8f)}, dark, true);
	}
	for (int c = 0; c < p->ncolours; c++) {
		SDL_Rect at = colour_place(c);

		framed(at, task.colour == c ? yellow : hover == c ? grey : dark, p->colours[c]);
		disc(at.x + at.w / 2, at.y + at.h / 2, unit(3.6f), white);
		draw_number(c + 1, (SDL_Rect){at.x, at.y + at.h / 2 - unit(2.8f), at.w, unit(5.6f)}, dark, true);
	}
}

static void draw_maze(void)
{
	int w = task.maze_w, n = w * task.maze_h, thick = SDL_max(1, SDL_min(maze_place(0).w / 16, unit(1)));

	framed(question(), blue, white);
	for (int i = 0; i < n; i++) {
		SDL_Rect r = maze_place(i);

		if (task.visited[i]) {
			SDL_SetRenderDrawColor(ren, 208, 241, 214, 255);
			SDL_RenderFillRect(ren, &r);
		}
	}
	for (int i = 0; i < n; i++) {
		SDL_Rect r = maze_place(i);
		SDL_Point a = {r.x, r.y}, b = {r.x + r.w, r.y}, c = {r.x, r.y + r.h}, d = {r.x + r.w, r.y + r.h};

		if (i < w)
			line(a, b, thick, dark);
		if (i % w == 0)
			line(a, c, thick, dark);
		if (!(task.ways[i] & 1))
			line(b, d, thick, dark);
		if (!(task.ways[i] & 2))
			line(c, d, thick, dark);
	}
	draw("art/bone.svg", inner(maze_place(n - 1), maze_place(0).w / 8));
	draw("art/dog-maze.svg", inner(maze_place(task.cell), maze_place(0).w / 12));
}

static void draw_plus(void)
{
	SDL_Rect q = question(), in = inner(q, unit(3)), left = in, right = in, sign = in;
	char sum[32];

	framed(q, blue, white);
	if (levels[PLUS] > 3) {
		snprintf(sum, sizeof(sum), "%d %s %d", task.a, task.b < 0 ? "−" : "+", abs(task.b));
		draw_text(sum, inner(in, unit(4)), dark, true);
	} else if (task.b < 0) {
		/* The last ones are gone */
		draw_many(task.target, task.a, -1, ((1u << task.a) - 1) & ~((1u << task.amount) - 1), in);
	} else {
		sign.w = unit(8);
		sign.x += (in.w - sign.w) / 2;
		left.w = right.w = (in.w - sign.w) / 2;
		right.x = sign.x + sign.w;
		draw_many(task.target, task.a, -1, 0, left);
		draw_many(task.target, task.b, -1, 0, right);
		draw_text("+", sign, dark, true);
	}
}

static void draw_grid(void)
{
	SDL_Rect q = question(), in = inner(q, unit(2));
	int n = task.ngrid, size = in.h / n;

	framed(q, blue, white);
	for (int i = 0; i < n * n; i++) {
		SDL_Rect r = {q.x + (q.w - n * size) / 2 + i % n * size, in.y + i / n * size, size, size};
		int thing = i == task.gap && solved ? task.card[task.right].item : task.grid[i];

		r = inner(r, unit(0.3f));
		SDL_SetRenderDrawColor(ren, pale.r, pale.g, pale.b, 255);
		SDL_RenderFillRect(ren, &r);
		if (i == task.gap)
			framed(r, yellow, white);
		if (thing >= 0)
			draw_item(thing, inner(r, unit(0.8f)), false);
	}
}

static void draw_question(void)
{
	SDL_Rect q = question();

	switch (task.kind) {
	case COUNT:
		framed(q, blue, white);
		draw_many(task.target, task.amount + bits(task.others), task.other, task.others, inner(q, unit(3)));
		break;
	case PATTERN: {
		int n = task.nrow, size = SDL_min((q.w - unit(4)) / n, q.h - unit(6));

		framed(q, blue, white);
		for (int i = 0; i < n; i++) {
			SDL_Rect r = {q.x + (q.w - n * size) / 2 + i * size, q.y + (q.h - size) / 2, size, size};

			r = inner(r, size / 16);
			if (i != task.gap)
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
	case PLUS:
		draw_plus();
		break;
	case MAZE:
		draw_maze();
		break;
	case SUDOKU:
		draw_grid();
		break;
	case DOTS:
		draw_dots_puzzle();
		break;
	case PAINT:
		draw_paint();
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

static void draw_stars(int level, SDL_Rect r)
{
	int size = r.w / LEVELS;

	for (int i = 0; i < LEVELS; i++)
		draw(i <= level ? "art/star.svg" : "art/star-empty.svg", (SDL_Rect){r.x + i * size, r.y, size, r.h});
}

static void draw_menu(void)
{
	static const SDL_Color tint[KINDS] = {
		{255, 221, 214, 255}, {255, 238, 200, 255}, {250, 240, 205, 255}, {253, 220, 224, 255},
		{231, 222, 250, 255}, {215, 230, 251, 255}, {208, 241, 238, 255}, {210, 243, 236, 255},
		{252, 222, 237, 255},
		{253, 226, 211, 255}, {214, 240, 220, 255}, {207, 237, 247, 255},
		{255, 230, 205, 255}, {226, 232, 252, 255}, {222, 243, 208, 255}, {244, 222, 250, 255},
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
		static const bool own_badge[KINDS] = {[MORE] = true, [ORDER] = true, [DOTS] = true, [PATTERN] = true, [SHADOW] = true,
						       [PLUS] = true, [PAIRS] = true, [MAZE] = true, [SUDOKU] = true};
		char badge[64];
		SDL_Rect in;

		r = tile(k);
		framed(r, hover == k ? yellow : white, tint[k]);
		in = inner(r, unit(2));
		in.h -= unit(5);
		draw_stars(levels[k], stars(k));
		draw_dog(k, (SDL_Rect){in.x, in.y, in.w / 2, in.h});
		snprintf(badge, sizeof(badge), own_badge[k] ? "art/badge-%s.svg" : "img/badge-%s.png", kind_name[k]);
		draw(badge, inner((SDL_Rect){in.x + in.w / 2, in.y, in.w / 2, in.h}, unit(2)));
	}
}

static void draw_bones(int y, int size)
{
	for (int i = 0; i < tasks(); i++)
		draw(bones[i] ? "art/bone.svg" : "art/bone-empty.svg",
		     (SDL_Rect){width / 2 + (2 * i - tasks()) * size / 2, y, size, size});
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
	draw_bones(unit(74), unit(15));
	draw_stars(level_up && now - scene_at < 1200 ? levels[task.kind] - 1 : levels[task.kind],
		   (SDL_Rect){width / 2 - unit(20), unit(90), unit(40), unit(8)});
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
	} else if (scene == TASK && !solved && task.kind == DOTS) {
		int nearest = -1;
		float far = unit(6);

		for (int i = task.reached; i < task.puzzle->n; i++) {
			SDL_Point p = puzzle_point(i);
			float d = hypotf(p.x - mouse_x, p.y - mouse_y);

			if (d < far) {
				far = d;
				nearest = i;
			}
		}
		return nearest;
	} else if (scene == TASK && !solved && task.kind == PAINT) {
		for (int c = 0; c < task.puzzle->ncolours; c++)
			if (inside(colour_place(c)))
				return c;
	} else if (scene == TASK && !solved) {
		place_cards();
		for (int i = 0; i < task.ncards; i++)
			if (!task.card[i].wrong && inside(task.card[i].at))
				return i;
	}
	return -1;
}

/* The field to paint below the mouse, or -1 */
static int field_under_mouse(void)
{
	SDL_Rect r = puzzle_place();

	if (!inside(r))
		return -1;
	return field[(mouse_y - r.y) * PAINT_SIZE / r.h][(mouse_x - r.x) * PAINT_SIZE / r.w] - 1;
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
	if (scene == TASK && task.kind == MAZE && !solved) {
		SDL_Rect r = maze_place(0);
		int x = mouse_x - r.x, y = mouse_y - r.y;

		if (x < 0 || y < 0 || x >= r.w * task.maze_w || y >= r.h * task.maze_h ||
		    y / r.h * task.maze_w + x / r.w == task.cell || !walk(y / r.h * task.maze_w + x / r.w))
			return;
		dirty = true;
		if (task.cell == task.maze_w * task.maze_h - 1)
			solve();
		return;
	}
	if (scene != TASK || task.kind != TRACE || solved)
		return;
	/* Only a few points ahead count, so that nobody jumps to the end */
	for (int i = SDL_min(task.reached + 6, PATH_POINTS - 1); i > task.reached; i--) {
		SDL_Point p = path_point(i);

		if (hypotf(p.x - mouse_x, p.y - mouse_y) < unit((const float[LEVELS]){8, 7, 6, 5, 5, 4.5f, 4}[levels[TRACE]])) {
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
	else if (task.kind == DOTS || task.kind == PAINT)
		say("num-%d", task.kind == DOTS ? dot_number(hover) : hover + 1);
	else if (task.card[hover].number)
		say_card(hover, "num-%d", task.card[hover].number);
	else if (task.kind != ORDER && task.card[hover].item < 0)
		say_card(hover, "num-%d", task.card[hover].count);
	else if (task.kind == RHYME || task.kind == SOUND || task.kind == ODD || task.kind == SYLLABLE)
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
	if (scene == TASK && task.kind == PAINT && h < 0 && !solved) {
		h = field_under_mouse();
		if (h >= 0)
			fill(h);
		return;
	}
	if (h < 0)
		return;
	if (scene == MENU && inside(stars(h))) {
		levels[h] = (levels[h] + 1) % LEVELS;
		save_levels();
		be_quiet();
		say("level-%d", levels[h] + 1);
	} else if (scene == MENU)
		start_mission(h);
	else if (task.kind == DOTS)
		choose_next(h, task.puzzle->n, dot_number(h));
	else if (task.kind == PAINT)
		choose_colour(h);
	else
		choose(h);
}

static void step(void)
{
	run_speech();
	if (scene == TASK && task.second >= 0 && now - task.opened_at > SHOW_MS)
		close_cards();
	if (scene == TASK && solved && !nspeech && now - solved_at > NEXT_MS)
		next_task();
	else
		say_hover();
	if (scene == DONE && now - scene_at < 4100)
		dirty = true;
}

/* ---- tests ---- */

/* The number of steps to the bone, and the cells on the way */
static int maze_way(int *way)
{
	int n = task.maze_w * task.maze_h, from[MAZE_W * MAZE_H], queue[MAZE_W * MAZE_H], end = 1, steps = 0;

	memset(from, -1, sizeof(from));
	queue[0] = n - 1;	/* backwards, so that the way starts at the dog */
	from[n - 1] = n - 1;
	for (int i = 0; i < end; i++) {
		const int at = queue[i], next[] = {at + 1, at - 1, at + task.maze_w, at - task.maze_w};

		for (int d = 0; d < 4; d++) {
			if (next[d] >= 0 && next[d] < n && from[next[d]] < 0 && straight(at, next[d])) {
				from[next[d]] = at;
				queue[end++] = next[d];
			}
		}
	}
	if (end != n)
		return -1;
	for (int at = 0; at != n - 1; at = from[at], steps++)
		if (way)
			way[steps] = from[at];
	return steps;
}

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
	if (task.kind == MAZE) {
		CHECK(task.cell == 0 && maze_way(NULL) > 0);
		return;
	}
	if (task.kind == PAIRS) {
		CHECK(task.ncards == 4 + 2 * levels[PAIRS]);
		for (int i = 0; i < task.ncards; i++) {
			int same = 0;

			for (int j = 0; j < task.ncards; j++)
				same += task.card[i].item == task.card[j].item;
			CHECK(same == 2 && !task.card[i].open);
		}
		return;
	}
	if (task.puzzle) {
		CHECK(t >= 0 && task.puzzle->level == puzzle_level(task.kind));
		for (int i = 0; i < MAX_FIELDS; i++)
			CHECK(task.part[i] >= 0 && task.part[i] < 10);
		for (int i = 0; task.kind == PAINT && i < task.puzzle->n; i++)
			CHECK(field[task.puzzle->at[i].y][task.puzzle->at[i].x] == i + 1);
		return;
	}
	if (task.kind == ORDER) {
		int seen = 0;

		for (int i = 0; i < task.ncards; i++)
			seen |= 1 << task.card[i].count;
		for (int i = 0; i < task.ncards; i++)
			for (int j = 0; j < task.ncards && task.card[0].number; j++)
				CHECK(task.card[i].number > 0 && task.card[i].number <= 20 &&
				      (i == j || (task.card[i].count < task.card[j].count) ==
				       ((task.card[i].number < task.card[j].number) == !task.amount)));
		CHECK(seen == (2 << task.ncards) - 2);
		return;
	}
	CHECK(task.ncards >= 2 && task.right >= 0 && task.right < task.ncards);
	for (int i = 0; i < task.ncards; i++) {
		struct card *c = &task.card[i], *o = &task.card[(i + 1) % task.ncards];
		int same = 0;
		bool ok = false;

		CHECK(c->item >= -1 && c->item < nitems && c->count > 0 && c->count <= 20);
		for (int j = 0; j < task.ncards; j++)
			CHECK(j == i || task.card[j].item != c->item || task.card[j].count != c->count);
		switch (task.kind) {
		case COUNT:
			CHECK(task.amount + bits(task.others) <= 20 && !(task.others >> (task.amount + bits(task.others))));
			ok = c->count == task.amount;
			break;
		case PLUS: ok = c->count == task.a + task.b; break;
		case SUDOKU: ok = grid_fits(c->item) == 1; break;
		case MORE: ok = (c->count > o->count) == !strcmp(task.prompt, "more"); break;
		case PATTERN:
			/* With this card in the gap the row repeats after 2 to 5 pictures, at least once */
			for (int len = 2; len <= 5 && 2 * len <= task.nrow; len++) {
				bool fit = true;

				for (int j = len; j < task.nrow; j++)
					fit &= (j == task.gap ? c->item : task.row[j]) ==
					       (j - len == task.gap ? c->item : task.row[j - len]);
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
		case SYLLABLE: ok = (c->item < 0 ? c->count : items[c->item].syllables) == items[t].syllables; break;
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

static void click_point(SDL_Point p)
{
	click_at((SDL_Rect){p.x, p.y, 1, 1});
}

/* Wrong steps first, then the whole picture */
static void play_puzzle(bool with_mistake)
{
	struct puzzle *p = task.puzzle;

	if (task.kind == DOTS) {
		if (with_mistake) {
			click_point(puzzle_point(2));
			CHECK(mistake && task.reached == 0);
		}
		for (int i = 0; i < p->n; i++) {
			CHECK(task.reached == i);
			click_point(puzzle_point(i));
			check_speech();
		}
		return;
	}
	click_point(puzzle_point(0));		/* without a colour nothing happens */
	CHECK(!mistake && !task.filled[0]);
	if (with_mistake) {
		click_at(colour_place((p->colour[0] + 1) % p->ncolours));
		click_point(puzzle_point(0));
		CHECK(mistake && !task.filled[0]);
	}
	for (int c = p->ncolours - 1; c >= 0; c--) {
		CHECK(!solved);
		click_at(colour_place(c));
		CHECK(task.colour == c);
		for (int i = 0; i < p->n; i++)
			if (p->colour[i] == c)
				click_point(puzzle_point(i));
	}
}

static void click_card(int c)
{
	click_at(task.card[c].at);
	check_speech();
}

static void play_pairs(bool with_mistake)
{
	int other = 1;

	place_cards();
	while (task.card[other].item == task.card[0].item)
		other++;
	for (int i = 0; with_mistake && i <= task.ncards / 2; i++) {
		CHECK(!mistake);
		click_card(0);
		click_card(other);
		CHECK(task.card[0].open && task.card[other].open);
		if (i % 2) {		/* the next click closes them, too */
			wait_ms(SHOW_MS + 100);
			CHECK(!task.card[0].open && !task.card[other].open);
		}
	}
	CHECK(mistake == with_mistake);
	close_cards();
	for (int i = 0; i < task.ncards; i++) {
		for (int j = i + 1; j < task.ncards; j++) {
			if (task.card[i].item == task.card[j].item) {
				click_card(i);
				click_card(i);	/* the same card twice is no pair */
				CHECK(!solved && task.first == i);
				click_card(j);
			}
		}
	}
}

static void play_maze(void)
{
	int way[MAZE_W * MAZE_H], n = maze_way(way), last = task.maze_w * task.maze_h - 1;

	/* No jump over the walls */
	if (n > 2 && !straight(0, last)) {
		SDL_Rect r = maze_place(last);

		if (!straight(0, task.maze_w - 1) && !straight(0, last - task.maze_w + 1)) {
			click_at(r);
			CHECK(!solved && task.cell == 0);
		}
	}
	for (int i = 0; i < n; i++) {
		SDL_Rect r = maze_place(way[i]);

		CHECK(!solved);
		mouse_x = r.x + r.w / 2;
		mouse_y = r.y + r.h / 2;
		moved();
		CHECK(task.cell == way[i]);
	}
}

/* Missions where nothing can be wrong */
static bool always_right(enum kind kind)
{
	return kind == TRACE || kind == MAZE;
}

static void play_mission(enum kind kind, bool with_mistake, const char *shots)
{
	int before = points, level = levels[kind], want = level;

	CHECK(scene == MENU);
	click_at((SDL_Rect){tile(kind).x, tile(kind).y, tile(kind).w, tile(kind).h / 2});
	CHECK(scene == TASK && task.kind == kind);
	for (int n = 0; n < tasks(); n++) {
		int nr = task_nr;

		CHECK(nr == n && !solved);
		check_task();
		draw_all();
		if (shots && n == (tasks() == 3 ? 1 : kind == TRACE ? 4 : 2)) {
			char file[512];
			SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);

			if (kind == TRACE)
				task.reached = 30;
			for (int i = 0; kind == DOTS && i < 4; i++)
				click_point(puzzle_point(i));
			if (kind == PAINT)
				click_at(colour_place(0));
			for (int i = 0; kind == PAINT && i < task.puzzle->n / 2; i++)
				click_point(puzzle_point(i));
			for (int i = 0; kind == PAIRS && i < 3; i++)
				task.card[i].open = true;
			draw_all();
			for (int i = 0; kind == PAIRS && i < 3; i++)
				task.card[i].open = false;
			snprintf(file, sizeof(file), "%s/%s.bmp", shots, kind_name[kind]);
			SDL_RenderReadPixels(ren, NULL, s->format->format, s->pixels, s->pitch);
			CHECK(SDL_SaveBMP(s, file) == 0);
			SDL_FreeSurface(s);
			if (task.puzzle) {	/* the picture was made in the middle of it */
				be_quiet();
				new_task(kind);
			}
		}
		if (task.puzzle) {
			play_puzzle(with_mistake);
		} else if (kind == PAIRS) {
			play_pairs(with_mistake);
		} else if (kind == MAZE) {
			play_maze();
		} else if (kind == ORDER) {
			for (int i = with_mistake ? 1 : 0, nr = i; i >= 0; i--, nr = 0)
				for (int c = 0; c < task.ncards; c++)
					if (task.card[c].count == nr + 1)
						click_at(task.card[c].at);
			CHECK(task.reached == 1 && mistake == with_mistake);
			for (int nr = 2; nr <= task.ncards; nr++)
				for (int c = 0; c < task.ncards; c++)
					if (task.card[c].count == nr)
						click_at(task.card[c].at);
		} else if (kind == TRACE) {
			SDL_Point p = path_point(PATH_POINTS - 1);

			if (task.reached == 0) {	/* a jump to the end does not count */
				mouse_x = p.x;
				mouse_y = p.y;
				moved();
				CHECK(!solved && task.reached < 7);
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
	CHECK(points == before + (with_mistake && !always_right(kind) ? 0 : tasks()));
	want += with_mistake && !always_right(kind) ? -1 : 1;
	CHECK(levels[kind] == SDL_max(0, SDL_min(LEVELS - 1, want)));
	wait_ms(2000);
	click_at((SDL_Rect){0, 0, width, height});
	CHECK(scene == MENU);
}

static int self_test(const char *shots)
{
	static const char *const fixed[] = {"hello", "done", "done-all", "level-up"};
	static const char *const art[] = {"background", "bone", "bone-empty", "home", "quit", "speaker", "flag-de", "flag-en", "star", "star-empty"};
	static const char *const effects[] = {"right", "wrong", "done", "pop"};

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
		for (levels[k] = 0; levels[k] < LEVELS; levels[k]++) {
			for (int i = 0; i < (k == PAINT ? 60 : 1000); i++) {
				if (i % TASKS == 0) {
					memset(used, 0, sizeof(used));
					memset(used_puzzle, 0, sizeof(used_puzzle));
				}
				task_nr = i % TASKS;
				new_task(k);
				check_task();
			}
		}
		levels[k] = 0;
	}
	for (int n = 1; n <= 20; n++) {
		char name[16];

		snprintf(name, sizeof(name), "%d", n);
		check_clip("num-%s", name);
		if (n <= LEVELS)
			check_clip("level-%s", name);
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
		/* Up through all levels, and with mistakes down again */
		for (int l = 0; l < LEVELS; l++) {
			char dir[512];

			snprintf(dir, sizeof(dir), "%s/%d", shots ? shots : "", l + 1);
			if (shots)
				mkdir(dir, 0755);
			play_mission(k, false, shots ? dir : NULL);
		}
		for (int l = 0; l < LEVELS; l++)
			play_mission(k, true, NULL);
		levels[k] = 0;
		click_at(stars(k));
		CHECK(scene == MENU && levels[k] == 1);
		levels[k] = 0;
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
	char word[32];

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
		if (load("levels", word))
			for (int k = 0; k < KINDS && word[k] >= '1' && word[k] < '1' + LEVELS; k++)
				levels[k] = word[k] - '1';
		if (load("language", word))
			find_language(word);
	}
	ndots = read_puzzles("dots.txt", dots, false);
	npaints = read_puzzles("paint.txt", paints, true);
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
